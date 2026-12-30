"""Pemilihan dan impor hasil scraping ke Knowledge Gemind."""

import json
import re
from pathlib import Path
from datetime import datetime

OUTPUT_DIR = (
    Path(__file__).resolve().parent.parent
    / "database"
    / "scraped"
)


def get_scrapes():
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    results = []

    for path in sorted(
        OUTPUT_DIR.glob("*.json"),
        key=lambda item: item.stat().st_mtime,
        reverse=True
    ):
        try:
            metadata = json.loads(path.read_text(encoding="utf-8"))
            filename = str(metadata.get("file") or "").strip()

            if not filename or Path(filename).name != filename:
                continue

            text_path = OUTPUT_DIR / filename

            if not text_path.is_file():
                continue

            metadata["_metadata_path"] = path
            metadata["_text_path"] = text_path
            results.append(metadata)

        except (OSError, ValueError, TypeError):
            continue

    return results


def import_one(metadata):
    from system import gemind_engine as engine

    title = str(metadata.get("title") or "").strip()
    text_path = metadata["_text_path"]

    raw = text_path.read_text(encoding="utf-8-sig").strip()

    if not raw:
        raise ValueError("File hasil scraping kosong.")

    content = raw

    if title:
        content = re.sub(
            r"^\s*" + re.escape(title) + r"\s*",
            "",
            content,
            count=1
        ).strip()

    if len(content) < 25:
        raise ValueError(
            "Konten terlalu pendek untuk dimasukkan ke Knowledge."
        )

    text = re.sub(
        r"\s+",
        " ",
        (title + ". " + content).strip()
    )

    key = engine.digest(text, "", "")
    source = "scraping:" + text_path.name
    now = datetime.now().isoformat(timespec="seconds")

    db = engine.connect()

    try:
        db.execute("BEGIN IMMEDIATE")

        existing = db.execute("""
            SELECT id,source
            FROM docs
            WHERE digest=?
            LIMIT 1
        """, (key,)).fetchone()

        if existing:
            db.rollback()
            return {
                "status": "duplicate",
                "doc_id": existing["id"],
                "source": existing["source"]
            }

        cur = db.execute("""
            INSERT INTO docs
            (text,question,answer,source,digest,created)
            VALUES(?,?,?,?,?,?)
        """, (
            text,
            "",
            "",
            source,
            key,
            now
        ))

        doc_id = cur.lastrowid

        engine.extract_edges(db, doc_id, text)

        db.commit()

    except Exception:
        db.rollback()
        raise
    finally:
        db.close()

    metadata_path = metadata["_metadata_path"]

    try:
        saved = json.loads(
            metadata_path.read_text(encoding="utf-8")
        )

        saved["imported"] = True
        saved["imported_doc_id"] = doc_id
        saved["imported_at"] = now
        saved["knowledge_source"] = source

        metadata_path.write_text(
            json.dumps(saved, ensure_ascii=False, indent=2),
            encoding="utf-8"
        )
    except (OSError, ValueError):
        pass

    return {
        "status": "added",
        "doc_id": doc_id,
        "source": source
    }


def choose_and_import():
    from system import gemind_engine as engine

    items = get_scrapes()

    print("\n========== HASIL SCRAPING ==========")

    if not items:
        print("Belum ada hasil scraping.")
        print('Jalankan: python ai.py --scrapping "URL"')
        return

    for index, item in enumerate(items, 1):
        status = (
            "SUDAH DIIMPOR"
            if item.get("imported")
            else "BELUM DIIMPOR"
        )

        print(f"\n{index}. {item.get('title', 'Tanpa judul')}")
        print("   URL:", item.get("url", ""))
        print("   Karakter:", item.get("characters", 0))
        print("   Status:", status)

    try:
        choice = input(
            "\nPilih nomor artikel (0 untuk batal): "
        ).strip()

        if not choice.isdigit():
            print("Pilihan tidak valid.")
            return

        number = int(choice)

        if number == 0:
            print("Impor dibatalkan.")
            return

        if number < 1 or number > len(items):
            print("Nomor artikel tidak tersedia.")
            return

        selected = items[number - 1]

        text = selected["_text_path"].read_text(
            encoding="utf-8-sig"
        )

        print("\n========== PRATINJAU ==========")
        print("Judul:", selected.get("title", ""))
        print("URL:", selected.get("url", ""))
        print(text[:1200])

        confirm = input(
            "\nMasukkan artikel ini ke Knowledge? [y/N]: "
        ).strip().lower()

        if confirm not in ("y", "ya"):
            print("Impor dibatalkan.")
            return

        result = import_one(selected)

        if result["status"] == "duplicate":
            print("\nArtikel tidak ditambahkan.")
            print("Konten yang sama sudah ada di Knowledge.")
            print("ID dokumen:", result["doc_id"])
            print("Source:", result["source"])
            return

        print("\nArtikel berhasil dimasukkan ke Knowledge.")
        print("ID dokumen:", result["doc_id"])
        print("Source:", result["source"])

        print("\nMenjalankan training...")
        engine.training()

    except (KeyboardInterrupt, EOFError):
        print("\nImpor dibatalkan.")

    except Exception as exc:
        print("Impor gagal:", exc)
