"""Website scraper untuk Gemind: ekstraksi konten utama halaman."""
from __future__ import annotations

import ipaddress
import json
import re
import socket
from datetime import datetime
from pathlib import Path
from urllib.parse import urlparse

import requests
from bs4 import BeautifulSoup


BASE = Path(__file__).resolve().parent.parent
OUTPUT_DIR = BASE / "database" / "scraped"

MAX_BYTES = 5 * 1024 * 1024
TIMEOUT = (10, 25)

REMOVE_TAGS = {
    "script", "style", "noscript", "iframe", "svg", "canvas",
    "nav", "footer", "header", "aside", "form", "button",
    "input", "select", "textarea", "picture", "source"
}

REMOVE_HINTS = re.compile(
    r"nav|menu|sidebar|footer|header|advert|ads|banner|"
    r"cookie|popup|modal|social|share|related|recommend|"
    r"comment|breadcrumb|pagination|subscribe|newsletter|"
    r"toolbar|widget|seo|author-box",
    re.I
)


def validate_url(url):
    url = str(url).strip()
    parsed = urlparse(url)

    if parsed.scheme not in ("http", "https"):
        raise ValueError("URL harus menggunakan http:// atau https://")

    if not parsed.hostname:
        raise ValueError("Alamat website tidak valid.")

    if parsed.username or parsed.password:
        raise ValueError("URL dengan informasi login tidak diizinkan.")

    try:
        addresses = socket.getaddrinfo(
            parsed.hostname, parsed.port or (443 if parsed.scheme == "https" else 80)
        )
    except OSError as exc:
        raise ValueError("Domain tidak dapat ditemukan: " + str(exc))

    for address in addresses:
        ip = ipaddress.ip_address(address[4][0])
        if not ip.is_global:
            raise ValueError("Alamat lokal atau jaringan privat tidak diizinkan.")

    return url


def fetch_page(url):
    session = requests.Session()
    session.headers.update({
        "User-Agent": (
            "Mozilla/5.0 (Linux; Android 13) "
            "AppleWebKit/537.36 Chrome/120.0 Mobile Safari/537.36"
        ),
        "Accept": "text/html,application/xhtml+xml",
        "Accept-Language": "id-ID,id;q=0.9,en;q=0.7",
    })

    try:
        response = session.get(
            validate_url(url),
            timeout=TIMEOUT,
            stream=True,
            allow_redirects=False,
        )

        # Periksa setiap tujuan redirect agar tidak menuju jaringan privat.
        redirects = 0
        while response.is_redirect or response.is_permanent_redirect:
            if redirects >= 5:
                raise ValueError("Terlalu banyak pengalihan URL.")

            target = response.headers.get("Location")
            if not target:
                raise ValueError("Pengalihan URL tidak valid.")

            from urllib.parse import urljoin
            next_url = validate_url(urljoin(response.url, target))
            response.close()

            response = session.get(
                next_url,
                timeout=TIMEOUT,
                stream=True,
                allow_redirects=False,
            )
            redirects += 1

        response.raise_for_status()

        content_type = response.headers.get("Content-Type", "").lower()
        if "html" not in content_type and "xhtml" not in content_type:
            raise ValueError("Halaman bukan dokumen HTML.")

        length = response.headers.get("Content-Length")
        if length and int(length) > MAX_BYTES:
            raise ValueError("Ukuran halaman melebihi batas 5 MB.")

        chunks = []
        total = 0

        for chunk in response.iter_content(65536):
            if not chunk:
                continue
            total += len(chunk)
            if total > MAX_BYTES:
                raise ValueError("Ukuran halaman melebihi batas 5 MB.")
            chunks.append(chunk)

        response._content = b"".join(chunks)
        response._content_consumed = True
        response.encoding = response.apparent_encoding or "utf-8"

        return response

    finally:
        session.close()


def visible_text(node):
    lines = []

    for element in node.find_all(["p", "h1", "h2", "h3", "h4", "li", "blockquote"]):
        text = " ".join(element.stripped_strings)
        text = re.sub(r"\s+", " ", text).strip()

        if len(text) < 25:
            continue

        if text not in lines:
            lines.append(text)

    return "\n\n".join(lines)


def extract_content(soup):
    for element in soup.find_all(REMOVE_TAGS):
        element.decompose()

    for element in list(soup.find_all(True)):
        attrs = getattr(element, "attrs", None) or {}

        element_id = attrs.get("id") or ""
        element_class = attrs.get("class") or []
        element_role = attrs.get("role") or ""

        if isinstance(element_class, str):
            element_class = [element_class]

        identity = " ".join([
            str(element_id),
            " ".join(str(item) for item in element_class),
            str(element_role),
        ])

        if REMOVE_HINTS.search(identity):
            element.decompose()

    title = ""
    if soup.title:
        title = soup.title.get_text(" ", strip=True)

    h1 = soup.find("h1")
    if h1 and len(h1.get_text(strip=True)) > len(title):
        title = h1.get_text(" ", strip=True)

    candidates = []

    for selector in ("article", "main", '[role="main"]'):
        for element in soup.select(selector):
            text = visible_text(element)
            if len(text) >= 100:
                candidates.append((len(text), text))

    if not candidates:
        for element in soup.find_all(["div", "section"]):
            paragraphs = element.find_all("p")
            if not paragraphs:
                continue

            text = visible_text(element)
            if len(text) < 100:
                continue

            all_text = len(element.get_text(" ", strip=True))
            link_text = sum(
                len(a.get_text(" ", strip=True))
                for a in element.find_all("a")
            )
            penalty = link_text / max(all_text, 1)
            score = len(text) * (1 - min(penalty, 0.8))
            candidates.append((score, text))

    if candidates:
        content = max(candidates, key=lambda item: item[0])[1]
    else:
        body = soup.body or soup
        content = visible_text(body)

    content = re.sub(r"\n{3,}", "\n\n", content).strip()

    if len(content) < 80:
        raise ValueError(
            "Konten utama tidak ditemukan atau halaman terlalu sedikit teks."
        )

    return title.strip() or "Artikel tanpa judul", content


def safe_filename(value):
    value = re.sub(r"[^\w\-]+", "-", value.lower(), flags=re.UNICODE)
    value = re.sub(r"-+", "-", value).strip("-")
    return (value or "artikel")[:65]


def scrape(url):
    response = fetch_page(url)
    soup = BeautifulSoup(response.content, "html.parser")

    title, content = extract_content(soup)

    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    filename = timestamp + "_" + safe_filename(title)

    text_path = OUTPUT_DIR / (filename + ".txt")
    metadata_path = OUTPUT_DIR / (filename + ".json")

    text_path.write_text(
        title + "\n\n" + content + "\n",
        encoding="utf-8",
    )

    metadata = {
        "title": title,
        "url": response.url,
        "scraped_at": datetime.now().astimezone().isoformat(),
        "characters": len(content),
        "file": text_path.name,
    }

    metadata_path.write_text(
        json.dumps(metadata, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )

    return {
        "title": title,
        "url": response.url,
        "characters": len(content),
        "text_path": str(text_path),
        "metadata_path": str(metadata_path),
        "preview": content[:500],
    }
