#!/usr/bin/env python3
"""Gemind lightweight local knowledge engine."""
from __future__ import annotations
from pathlib import Path
from system import chat_history as chat_store

import ast
import csv
import datetime as dt
import difflib
import hashlib
import html
import io
from email.parser import BytesParser
from email.policy import default as email_policy_default
import importlib.util
import json
import math
import operator
import os
import random
import re
import sqlite3
import sys
import tempfile
import threading
import urllib.parse
import urllib.request

from collections import Counter
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

_SEARCH_CACHE = None
_SEARCH_CACHE_LOCK = threading.RLock()
_DB_INIT_LOCK = threading.Lock()
_DB_INITIALIZED = False
_SUMPROD = getattr(math, "sumprod", None)

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(BASE, "database", "data.txt")
DB = os.path.join(BASE, "database", "knowledge.db")
MODEL = os.path.join(BASE, "config", "model_meta.json")
LEARN_DIR = os.path.join(BASE, "learn")
PLUGINS_DIR = os.path.join(BASE, "plugins")
PLUGIN_CONFIG = os.path.join(BASE, "config", "plugin_config.json")
BACKUP_DIR = os.path.join(BASE, "backup", "database")

PORT = 8989
DATA_PORT = 8989
WEB_PORT = 8888
EMBED_DIM = 24
MAX_EMBED_PAIRS = 12000

STOP = set("""
yang dan di ke dari untuk dengan pada adalah itu ini apa siapa kapan
dimana mengapa bagaimana apakah atau serta jika karena agar maka
sebuah para secara saat oleh dalam sebagai bisa dapat suatu nya
kah dong sih ya tolong tentang
""".split())

SYN = {
    "gimana": "bagaimana",
    "kenapa": "mengapa",
    "ngapain": "apa",
    "kegunaan": "manfaat",
    "fungsi": "manfaat",
    "faedah": "manfaat",
    "definisi": "pengertian",
    "arti": "pengertian",
    "makna": "pengertian",
    "ibukota": "ibu kota",
    "cpp": "c++",
    "hp": "ponsel",
    "handphone": "ponsel",
    "telepon": "ponsel",
    "ai": "kecerdasan buatan"
}


# =========================================================
# DATABASE
# =========================================================

def connect():
    global _DB_INITIALIZED

    db = sqlite3.connect(DB)
    db.row_factory = sqlite3.Row

    try:
        with _DB_INIT_LOCK:
            if not _DB_INITIALIZED:
                db.execute("PRAGMA journal_mode=WAL")
                db.execute("PRAGMA synchronous=NORMAL")

                db.execute("""
                    CREATE TABLE IF NOT EXISTS docs(
                        id INTEGER PRIMARY KEY,
                        text TEXT NOT NULL,
                        question TEXT NOT NULL DEFAULT '',
                        answer TEXT NOT NULL DEFAULT '',
                        source TEXT NOT NULL DEFAULT 'manual',
                        digest TEXT NOT NULL UNIQUE,
                        created TEXT NOT NULL
                    )
                """)

                db.execute("""
                    CREATE TABLE IF NOT EXISTS edges(
                        id INTEGER PRIMARY KEY,
                        subject TEXT NOT NULL,
                        relation TEXT NOT NULL,
                        object TEXT NOT NULL,
                        doc_id INTEGER NOT NULL,
                        UNIQUE(subject,relation,object,doc_id)
                    )
                """)

                db.execute("""
                    CREATE TABLE IF NOT EXISTS embeddings(
                        token TEXT PRIMARY KEY,
                        vector TEXT NOT NULL,
                        hits INTEGER NOT NULL DEFAULT 0
                    )
                """)

                db.execute("""
                    CREATE TABLE IF NOT EXISTS trained_docs(
                        doc_id INTEGER PRIMARY KEY
                    )
                """)

                db.execute("""
                    CREATE INDEX IF NOT EXISTS docs_source_idx
                    ON docs(source)
                """)

                db.execute("""
                    CREATE TABLE IF NOT EXISTS search_cache_meta(
                        id INTEGER PRIMARY KEY CHECK(id=1),
                        docs_version INTEGER NOT NULL DEFAULT 0,
                        embeddings_version INTEGER NOT NULL DEFAULT 0
                    )
                """)

                db.execute("""
                    INSERT OR IGNORE INTO search_cache_meta
                    (id,docs_version,embeddings_version)
                    VALUES(1,0,0)
                """)

                for operation in ("INSERT", "UPDATE", "DELETE"):
                    db.execute(f"""
                        CREATE TRIGGER IF NOT EXISTS
                        search_cache_docs_{operation.lower()}
                        AFTER {operation} ON docs
                        BEGIN
                            UPDATE search_cache_meta
                            SET docs_version=docs_version+1
                            WHERE id=1;
                        END
                    """)

                    db.execute(f"""
                        CREATE TRIGGER IF NOT EXISTS
                        search_cache_embeddings_{operation.lower()}
                        AFTER {operation} ON embeddings
                        BEGIN
                            UPDATE search_cache_meta
                            SET embeddings_version=embeddings_version+1
                            WHERE id=1;
                        END
                    """)

                db.commit()
                _DB_INITIALIZED = True

            else:
                db.execute("PRAGMA synchronous=NORMAL")

        return db

    except Exception:
        db.close()
        raise




# =========================================================
# INDONESIAN NLP
# =========================================================

def tokens(text):
    raw = re.findall(
        r"c\+\+|[a-zA-ZÀ-ÿ0-9]+",
        str(text).lower()
    )

    out = []

    for word in raw:
        word = SYN.get(word, word)

        for part in word.split():
            if part in STOP or len(part) < 2:
                continue

            w = part

            for prefix in (
                "meny", "meng", "men", "mem",
                "peny", "peng", "pen", "pem",
                "ber", "ter", "per", "di", "ke", "se"
            ):
                if w.startswith(prefix) and len(w) > len(prefix) + 3:
                    w = w[len(prefix):]
                    break

            for suffix in ("nya", "kan", "lah", "kah", "an", "i"):
                if w.endswith(suffix) and len(w) > len(suffix) + 3:
                    w = w[:-len(suffix)]
                    break

            out.append(w)

    return out


def digest(text, question="", answer=""):
    raw = text + "\0" + question + "\0" + answer
    return hashlib.sha256(raw.encode("utf-8")).hexdigest()


# =========================================================
# KNOWLEDGE GRAPH
# =========================================================

def extract_edges(db, doc_id, text):
    patterns = [
        (r"^(.{2,70}?)\s+(?:adalah|merupakan)\s+(.{2,120})$", "adalah"),
        (r"^ibu kota\s+(.{2,70}?)\s+(?:adalah|nya)\s+(.{2,70})$", "ibu_kota"),
        (r"^(.{2,70}?)\s+adalah ibu kota\s+(.{2,70})$", "ibu_kota_dari")
    ]

    for sentence in re.split(r"(?<=[.!?])\s+|\n+", text):
        sentence = sentence.strip().strip(" .")

        for pattern, relation in patterns:
            match = re.match(pattern, sentence, re.I)

            if match:
                subject, obj = [
                    x.strip(" ,;:")
                    for x in match.groups()
                ]

                if subject and obj and len(subject) < 90 and len(obj) < 140:
                    db.execute(
                        """INSERT OR IGNORE INTO edges
                        (subject,relation,object,doc_id)
                        VALUES(?,?,?,?)""",
                        (subject.lower(), relation, obj, doc_id)
                    )
                break


def graph_lookup(query):
    db = connect()
    words = set(tokens(query))

    rows = db.execute("""
        SELECT subject,relation,object
        FROM edges
        ORDER BY id DESC
        LIMIT 20000
    """).fetchall()

    found = []

    for row in rows:
        subject = set(tokens(row["subject"]))
        obj = set(tokens(row["object"]))

        overlap = len(words & (subject | obj))

        if overlap and (words & subject or words & obj):
            found.append((
                overlap,
                row["subject"],
                row["relation"],
                row["object"]
            ))

    db.close()
    found.sort(reverse=True)

    return found[:5]


# =========================================================
# PENYIMPANAN PENGETAHUAN
# =========================================================

def add_document(
    text,
    question="",
    answer="",
    source="manual",
    train=True
):
    text = re.sub(r"\s+", " ", str(text)).strip()
    question = str(question).strip()
    answer = str(answer).strip()

    if not text and not answer:
        return False

    if not text:
        text = (question + ". " + answer).strip(". ")

    key = digest(text, question, answer)
    db = connect()

    cur = db.execute("""
        INSERT OR IGNORE INTO docs
        (text,question,answer,source,digest,created)
        VALUES(?,?,?,?,?,?)
    """, (
        text,
        question,
        answer,
        source,
        key,
        dt.datetime.now().isoformat(timespec="seconds")
    ))

    if not cur.rowcount:
        db.close()
        return False

    doc_id = cur.lastrowid

    extract_edges(db, doc_id, text)

    # Relasi ibu kota dari format Q&A lama.
    match = re.search(
        r"ibu\s*kota\s+(?:dari\s+)?(.+)",
        question,
        re.I
    )

    if match and answer:
        db.execute("""
            INSERT OR IGNORE INTO edges
            (subject,relation,object,doc_id)
            VALUES(?,?,?,?)
        """, (
            match.group(1).strip().lower(),
            "ibu_kota",
            answer,
            doc_id
        ))

    db.commit()

    if train:
        train_embeddings([text, question, answer])

        db.execute(
            "INSERT OR IGNORE INTO trained_docs(doc_id) VALUES(?)",
            (doc_id,)
        )
        db.commit()

    db.close()
    return True


def import_legacy():
    if not os.path.exists(DATA):
        return 0

    added = 0

    with open(DATA, encoding="utf-8") as f:
        for line in f:
            line = line.strip()

            if not line or line.startswith("#"):
                continue

            left, sep, right = line.partition("=")

            if sep and left.strip() and right.strip():
                variants = [
                    x.strip()
                    for x in left.split("|")
                    if x.strip()
                ]

                for question in variants:
                    added += int(add_document(
                        question + ". " + right.strip(),
                        question,
                        right.strip(),
                        "data.txt",
                        train=False
                    ))

            else:
                added += int(add_document(
                    line,
                    source="data.txt",
                    train=False
                ))

    return added


# =========================================================
# NEURAL EMBEDDING
# Skip-gram + Negative Sampling
# =========================================================

def sigmoid(x):
    if x < -8:
        return 0.000335

    if x > 8:
        return 0.999665

    return 1.0 / (1.0 + math.exp(-x))


def train_embeddings(texts):
    corpus = [
        tokens(text)
        for text in texts
        if text
    ]

    corpus = [
        x[:500]
        for x in corpus
        if len(x) >= 2
    ]

    if not corpus:
        return 0

    db = connect()

    vectors = {}
    hits = {}

    for row in db.execute(
        "SELECT token,vector,hits FROM embeddings"
    ):
        try:
            vectors[row["token"]] = json.loads(row["vector"])
            hits[row["token"]] = row["hits"]
        except Exception:
            pass

    vocab = set(
        token
        for document in corpus
        for token in document
    )

    rng = random.Random(731)

    for word in vocab:
        if word not in vectors:
            vectors[word] = [
                (rng.random() - 0.5) / EMBED_DIM
                for _ in range(EMBED_DIM)
            ]
            hits[word] = 0

    words = list(vectors)
    pairs = 0
    learning_rate = 0.025

    per_doc_budget = max(
        40,
        MAX_EMBED_PAIRS // max(1, len(corpus))
    )

    for document in corpus:
        doc_pairs = 0

        for i, center in enumerate(document):
            for j in range(
                max(0, i - 2),
                min(len(document), i + 3)
            ):
                if i == j:
                    continue

                context = document[j]

                samples = (
                    (context, 1.0),
                    (rng.choice(words), 0.0)
                )

                for target, label in samples:
                    if doc_pairs >= per_doc_budget:
                        break

                    a = vectors[center]
                    b = vectors[target]

                    dot = sum(
                        x * y
                        for x, y in zip(a, b)
                    )

                    gradient = (
                        label - sigmoid(dot)
                    ) * learning_rate

                    old_a = a[:]

                    for k in range(EMBED_DIM):
                        a[k] += gradient * b[k]
                        b[k] += gradient * old_a[k]

                    hits[center] = hits.get(center, 0) + 1
                    hits[target] = hits.get(target, 0) + 1

                    pairs += 1
                    doc_pairs += 1

                if doc_pairs >= per_doc_budget:
                    break

            if doc_pairs >= per_doc_budget:
                break

    db.executemany("""
        INSERT OR REPLACE INTO embeddings
        (token,vector,hits)
        VALUES(?,?,?)
    """, [
        (
            word,
            json.dumps(vector, separators=(",", ":")),
            hits.get(word, 0)
        )
        for word, vector in vectors.items()
    ])

    db.commit()
    db.close()

    return pairs


def cosine(a, b):
    dot = sum(x * y for x, y in zip(a, b))

    na = math.sqrt(sum(x * x for x in a))
    nb = math.sqrt(sum(y * y for y in b))

    if not na or not nb:
        return 0.0

    return dot / (na * nb)


# =========================================================
# HYBRID SEARCH
# BM25 + CHARACTER NGRAM + EMBEDDING
# =========================================================

def char_ngrams(text, token_list=None):
    if token_list is None:
        token_list = tokens(text)

    value = "^" + " ".join(token_list) + "$"

    return {
        value[i:i+3]
        for i in range(max(0, len(value) - 2))
    }



def _make_search_vector(text, vectors, token_list=None):
    if token_list is None:
        token_list = tokens(text)

    found = [
        vectors[token]
        for token in token_list
        if token in vectors
    ]

    if not found:
        return None

    return [
        sum(vector[i] for vector in found) / len(found)
        for i in range(EMBED_DIM)
    ]


def _get_search_index(db):
    global _SEARCH_CACHE

    with _SEARCH_CACHE_LOCK:
        db.execute("BEGIN")

        meta = db.execute("""
            SELECT docs_version,embeddings_version
            FROM search_cache_meta WHERE id=1
        """).fetchone()

        version = (
            meta["docs_version"],
            meta["embeddings_version"]
        )

        if (
            _SEARCH_CACHE is not None
            and _SEARCH_CACHE["version"] == version
        ):
            db.rollback()
            return _SEARCH_CACHE

        # Muat persistent index jika versi database cocok.
        import pickle
        import os

        project_root = os.path.dirname(
            os.path.dirname(os.path.abspath(__file__))
        )
        cache_dir = os.path.join(project_root, "cache")
        cache_path = os.path.join(cache_dir, "search_index.pkl")

        try:
            with open(cache_path, "rb") as cache_file:
                saved = pickle.load(cache_file)

            if (
                isinstance(saved, dict)
                and saved.get("format") == 2
                and saved.get("version") == version
                and isinstance(saved.get("index"), dict)
                and saved["index"].get("version") == version
            ):
                _SEARCH_CACHE = saved["index"]
                _SEARCH_CACHE["fuzzy_cache"] = {}
                db.rollback()
                return _SEARCH_CACHE

        except (OSError, EOFError, pickle.PickleError, ValueError, TypeError):
            pass

        rows = db.execute("""
            SELECT *
            FROM docs
            ORDER BY id DESC
            LIMIT 50000
        """).fetchall()

        vectors = {}

        for row in db.execute(
            "SELECT token,vector FROM embeddings"
        ):
            try:
                vectors[row["token"]] = json.loads(row["vector"])
            except Exception:
                pass

        prepared = []
        document_frequency = Counter()
        vocabulary = set()

        for row in rows:
            item = dict(row)

            question = item["question"]
            text = item["text"]

            document_tokens = tokens(
                question + " " + text + " " + item["answer"]
            )

            frequency = Counter(document_tokens)
            document_set = set(document_tokens)

            if question:
                shared_tokens = tokens(question)

                # Pertanyaan mendapat bobot lebih besar,
                # tetapi isi materi dan jawaban juga dipertimbangkan.
                semantic_tokens = (
                    shared_tokens * 3
                    + tokens(text)[:300]
                    + tokens(item["answer"])[:150]
                )

                document_vector = _make_search_vector(
                    question + " " + text + " " + item["answer"],
                    vectors,
                    semantic_tokens
                )

                document_grams = char_ngrams(
                    question,
                    shared_tokens
                )

                question_tokens = set(shared_tokens)

            else:
                document_vector = _make_search_vector(
                    text,
                    vectors,
                    document_tokens
                )

                gram_text = text[:240]

                if len(text) <= 240:
                    gram_tokens = document_tokens
                else:
                    gram_tokens = tokens(gram_text)

                document_grams = char_ngrams(
                    gram_text,
                    gram_tokens
                )

                question_tokens = set()

            normalized_vector = None

            if document_vector:
                norm = math.sqrt(
                    sum(x * x for x in document_vector)
                )

                if norm:
                    normalized_vector = [
                        x / norm for x in document_vector
                    ]

            prepared.append({
                "row": item,
                "frequency": frequency,
                "token_set": document_set,
                "token_list": list(document_set),
                "grams": document_grams,
                "grams_count": len(document_grams),
                "vector": document_vector,
                "normalized_vector": normalized_vector,
                "question_tokens": question_tokens
            })

            document_frequency.update(document_set)
            vocabulary.update(document_set)

        # Indeks terbalik: token -> daftar indeks dokumen.
        postings = {}

        for doc_index, item in enumerate(prepared):
            for token in item["token_set"]:
                postings.setdefault(token, []).append(doc_index)

        vocabulary_by_length = {}

        for word in vocabulary:
            vocabulary_by_length.setdefault(
                len(word), []
            ).append(word)

        index = {
            "version": version,
            "vectors": vectors,
            "prepared": prepared,
            "document_frequency": document_frequency,
            "vocabulary": vocabulary,
            "postings": postings,
            "vocabulary_by_length": vocabulary_by_length,
            "fuzzy_cache": {},
            "count": max(1, len(prepared))
        }

        db.commit()

        # Simpan indeks dengan penulisan atomik.
        try:
            import pickle
            import os

            os.makedirs(cache_dir, exist_ok=True)
            temporary_path = cache_path + ".tmp"

            with open(temporary_path, "wb") as cache_file:
                pickle.dump(
                    {
                        "format": 2,
                        "version": version,
                        "index": index
                    },
                    cache_file,
                    protocol=4
                )
                cache_file.flush()
                os.fsync(cache_file.fileno())

            os.replace(temporary_path, cache_path)

        except Exception:
            try:
                if os.path.exists(temporary_path):
                    os.remove(temporary_path)
            except Exception:
                pass

        _SEARCH_CACHE = index
        return index


def search(query, limit=5):
    query_tokens = tokens(query)

    if not query_tokens:
        return []

    db = connect()

    try:
        index = _get_search_index(db)
    finally:
        db.close()

    query_set = set(query_tokens)
    vectors = index["vectors"]
    prepared = index["prepared"]
    document_frequency = index["document_frequency"]
    count = index["count"]
    vocabulary_by_length = index["vocabulary_by_length"]
    fuzzy_cache = index["fuzzy_cache"]

    fuzzy_matches = {}

    for word in query_set:
        cached = fuzzy_cache.get(word)

        if cached is not None:
            fuzzy_matches[word] = cached
            continue

        word_length = len(word)

        if word_length < 4 or not vocabulary_by_length:
            matches = set()
        else:
            candidates = []

            for candidate_length, bucket in vocabulary_by_length.items():
                upper_bound = (
                    2 * min(word_length, candidate_length)
                    / (word_length + candidate_length)
                )

                if upper_bound >= 0.84:
                    candidates.extend(bucket)

            if candidates:
                matches = set(
                    difflib.get_close_matches(
                        word,
                        candidates,
                        n=len(candidates),
                        cutoff=0.84
                    )
                )
            else:
                matches = set()

        # Simpan hasil agar pencarian berikutnya tidak
        # menghitung fuzzy matching untuk kata yang sama.
        fuzzy_cache[word] = matches

        # Batasi penggunaan RAM cache.
        if len(fuzzy_cache) > 256:
            oldest = next(iter(fuzzy_cache))
            del fuzzy_cache[oldest]

        fuzzy_matches[word] = matches

    # Konversi kandidat fuzzy menjadi daftar dokumen yang cocok.
    fuzzy_doc_matches = {}

    for word, matched_tokens in fuzzy_matches.items():
        matched_docs = set()

        for token in matched_tokens:
            matched_docs.update(index["postings"].get(token, ()))

        fuzzy_doc_matches[word] = matched_docs

    query_vector = _make_search_vector(query, vectors, query_tokens)
    query_normalized = None
    if query_vector:
        norm = math.sqrt(sum(x * x for x in query_vector))
        if norm:
            query_normalized = [x / norm for x in query_vector]

    query_grams = char_ngrams(query, query_tokens)
    query_gram_count = len(query_grams)

    query_idf = {
        word: math.log(
            1 + (
                count - document_frequency[word] + 0.5
            ) / (
                document_frequency[word] + 0.5
            )
        )
        for word in query_set
    }
    denominator = max(1.0, sum(query_idf.values()))

    # Hitung BM25 melalui inverted postings.
    # Urutan query_terms dipertahankan untuk menjaga urutan penjumlahan.
    query_terms = [
        (word, query_idf[word], fuzzy_doc_matches[word])
        for word in query_set
    ]

    bm25_scores = [0.0] * len(prepared)

    for word, idf, fuzzy_doc_indices in query_terms:
        exact_doc_indices = index["postings"].get(word, ())
        exact_doc_set = set(exact_doc_indices)

        for doc_index in exact_doc_indices:
            tf = prepared[doc_index]["frequency"][word]
            bm25_scores[doc_index] += idf * (
                (tf * 2.2) / (tf + 1.2)
            )

        fuzzy_only = fuzzy_doc_indices.difference(exact_doc_set)

        for doc_index in fuzzy_only:
            bm25_scores[doc_index] += 0.25

    for doc_index in range(len(bm25_scores)):
        bm25_scores[doc_index] /= denominator

    results = []

    for doc_index, item in enumerate(prepared):
        row = item["row"]
        bm25 = bm25_scores[doc_index]

        character_intersection = len(
            query_grams & item["grams"]
        )

        character_union_size = (
            query_gram_count
            + item["grams_count"]
            - character_intersection
        )

        character_score = (
            character_intersection / character_union_size
            if character_union_size > 0
            else 0.0
        )

        semantic_score = 0.0

        if query_normalized and item["normalized_vector"]:
            semantic_score = max(
                0.0,
                _SUMPROD(query_normalized, item["normalized_vector"]) if _SUMPROD is not None else sum(map(operator.mul, query_normalized, item["normalized_vector"]))
            )

        exact = 0.0

        if row["question"]:
            exact = float(
                item["question_tokens"] == query_set
            )

        score = (
            0.48 * bm25
            + 0.22 * character_score
            + 0.25 * semantic_score
            + 0.05 * exact
        )

        if score > 0.075:
            results.append({
                "id": row["id"],
                "text": row["text"],
                "question": row["question"],
                "answer": row["answer"],
                "source": row["source"],
                "score": score
            })

    results.sort(
        key=lambda item: item["score"],
        reverse=True
    )

    return results[:limit]


# =========================================================
# MATH ENGINE
# Aman: tidak menggunakan eval()
# =========================================================

MATH_FUNCS = {
    "sqrt": math.sqrt,
    "sin": math.sin,
    "cos": math.cos,
    "tan": math.tan,
    "log": math.log,
    "log10": math.log10,
    "abs": abs,
    "round": round,
    "floor": math.floor,
    "ceil": math.ceil,
    "factorial": math.factorial
}

MATH_CONST = {
    "pi": math.pi,
    "e": math.e
}


def calculate(text):
    s = text.lower().replace(",", ".")

    s = re.sub(
        r"^(berapa|hitung|hasil|tolong hitung)\s+",
        "",
        s.strip(" ?=")
    )

    replacements = [
        (r"(\d)\s*(kali|dikali|x)\s*(\d)", r"\1*\3"),
        (r"(\d)\s*(tambah|ditambah|plus)\s*(\d)", r"\1+\3"),
        (r"(\d)\s*(kurang|dikurangi|minus)\s*(\d)", r"\1-\3"),
        (r"(\d)\s*(bagi|dibagi)\s*(\d)", r"\1/\3"),
        (
            r"(\d+(?:\.\d+)?)\s*(persen|%)\s*dari\s*(\d+(?:\.\d+)?)",
            r"(\1/100)*\3"
        ),
        (
            r"akar kuadrat dari\s*(\d+(?:\.\d+)?)",
            r"sqrt(\1)"
        )
    ]

    for pattern, replacement in replacements:
        s = re.sub(pattern, replacement, s)

    if not re.search(
        r"[+*/^()]|\b(tambah|kurang|kali|bagi|sqrt|sin|cos|tan|log)\b",
        s
    ):
        return None

    s = s.replace("^", "**")

    try:
        tree = ast.parse(s, mode="eval")

        def evaluate(node):
            if isinstance(node, ast.Expression):
                return evaluate(node.body)

            if isinstance(node, ast.Constant):
                if type(node.value) in (int, float):
                    return node.value

            if isinstance(node, ast.Name):
                if node.id in MATH_CONST:
                    return MATH_CONST[node.id]

            if isinstance(node, ast.BinOp):
                if type(node.op) not in (
                    ast.Add, ast.Sub, ast.Mult,
                    ast.Div, ast.Pow, ast.Mod
                ):
                    raise ValueError()

                a = evaluate(node.left)
                b = evaluate(node.right)

                if isinstance(node.op, ast.Add):
                    return a + b
                if isinstance(node.op, ast.Sub):
                    return a - b
                if isinstance(node.op, ast.Mult):
                    return a * b
                if isinstance(node.op, ast.Div):
                    return a / b
                if isinstance(node.op, ast.Pow):
                    return a ** b

                return a % b

            if isinstance(node, ast.UnaryOp):
                if isinstance(node.op, ast.USub):
                    return -evaluate(node.operand)
                if isinstance(node.op, ast.UAdd):
                    return evaluate(node.operand)

            if isinstance(node, ast.Call):
                if (
                    isinstance(node.func, ast.Name)
                    and node.func.id in MATH_FUNCS
                    and len(node.args) in (1, 2)
                ):
                    return MATH_FUNCS[node.func.id](
                        *(evaluate(x) for x in node.args)
                    )

            raise ValueError("Ekspresi tidak didukung")

        result = evaluate(tree)

        if isinstance(result, complex) or not math.isfinite(float(result)):
            return "Hasil tidak terdefinisi."

        return f"{result:.10g}"

    except ZeroDivisionError:
        return "Tidak bisa dibagi nol."

    except (
        ValueError,
        TypeError,
        OverflowError,
        SyntaxError
    ):
        return None


# =========================================================
# PLUGIN / TOOL ENGINE
# =========================================================

class ToolRegistry:
    def __init__(self):
        self.tools = []
        self.plugins = {}
        self.current_plugin = None

    def add(self, name, description, handler, matcher=None, priority=0):
        try:
            priority = int(priority)
        except (TypeError, ValueError):
            priority = 0

        self.tools.append({
            "name": name,
            "description": description,
            "handler": handler,
            "matcher": matcher,
            "plugin": self.current_plugin,
            "priority": priority
        })

    def run(self, query):
        candidates = []

        for index, tool in enumerate(self.tools):
            try:
                matcher = tool.get("matcher")

                if matcher and matcher(query):
                    try:
                        priority = int(tool.get("priority", 0))
                    except (TypeError, ValueError):
                        priority = 0

                    candidates.append((priority, index, tool))

            except Exception as exc:
                return f"Tool {tool['name']} gagal: {exc}"

        if not candidates:
            return None

        # max() mempertahankan kandidat pertama jika nilainya seri.
        selected = max(candidates, key=lambda item: item[0])[2]

        try:
            return selected["handler"](query)
        except Exception as exc:
            return f"Tool {selected['name']} gagal: {exc}"

    def reset(self):
        self.tools.clear()
        self.plugins.clear()
        self.current_plugin = None


def plugin_config_read():
    if not os.path.isfile(PLUGIN_CONFIG):
        return {"disabled": []}

    try:
        with open(PLUGIN_CONFIG, "r", encoding="utf-8") as f:
            data = json.load(f)

        disabled = data.get("disabled", [])
        if not isinstance(disabled, list):
            disabled = []

        return {
            "disabled": [
                str(x) for x in disabled
                if isinstance(x, str)
            ]
        }

    except Exception:
        return {"disabled": []}


def plugin_config_write(data):
    temp = PLUGIN_CONFIG + ".tmp"

    with open(temp, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=2)

    os.replace(temp, PLUGIN_CONFIG)


def plugin_files():
    os.makedirs(PLUGINS_DIR, exist_ok=True)

    return sorted(
        name[:-3]
        for name in os.listdir(PLUGINS_DIR)
        if name.endswith(".py")
        and not name.startswith("_")
    )


def load_plugins(registry):
    os.makedirs(PLUGINS_DIR, exist_ok=True)

    registry.reset()
    config = plugin_config_read()
    disabled = set(config["disabled"])

    for plugin_name in plugin_files():
        path = os.path.join(
            PLUGINS_DIR,
            plugin_name + ".py"
        )

        if plugin_name in disabled:
            registry.plugins[plugin_name] = {
                "status": "disabled",
                "tools": 0,
                "error": ""
            }
            continue

        try:
            spec = importlib.util.spec_from_file_location(
                "gemind_plugin_" + plugin_name,
                path
            )

            if spec is None or spec.loader is None:
                raise ImportError("Tidak dapat membuat module spec")

            module = importlib.util.module_from_spec(spec)
            registry.current_plugin = plugin_name
            spec.loader.exec_module(module)

            if not hasattr(module, "register"):
                raise ValueError("Fungsi register(registry) tidak ditemukan")

            before = len(registry.tools)
            module.register(registry)
            count = len(registry.tools) - before

            registry.plugins[plugin_name] = {
                "status": "active",
                "tools": count,
                "error": ""
            }

        except Exception as exc:
            registry.plugins[plugin_name] = {
                "status": "error",
                "tools": 0,
                "error": str(exc)
            }

            print(
                f"[plugin] {plugin_name}: {exc}",
                file=sys.stderr
            )

        finally:
            registry.current_plugin = None


def plugin_command(query, registry):
    """
    Mengelola plugin Gemind.
    Mengembalikan None jika query bukan perintah plugin.
    """
    text = str(query).strip()
    parts = text.split()

    if not parts or parts[0].lower() != "plugin":
        return None

    if len(parts) < 2:
        return (
            "Plugin Manager\n"
            "Perintah: plugin list | plugin info NAMA | "
            "plugin enable NAMA | plugin disable NAMA | "
            "plugin reload | plugin test NAMA"
        )

    action = parts[1].lower()
    files = plugin_files()

    if action == "list":
        if not files:
            return "Belum ada plugin di folder plugins/."

        lines = ["Daftar Plugin Gemind:"]

        for name in files:
            info = registry.plugins.get(name, {})
            status = info.get("status", "not_loaded")
            count = info.get("tools", 0)

            if status == "active":
                detail = f"aktif ({count} tool)"
            elif status == "disabled":
                detail = "nonaktif"
            elif status == "error":
                detail = "gagal dimuat"
            else:
                detail = "belum dimuat"

            lines.append(f"- {name}: {detail}")

        lines.append(
            f"Total: {len(files)} plugin, "
            f"{len(registry.tools)} tool terdaftar."
        )
        return "\n".join(lines)

    if action == "info":
        if len(parts) < 3:
            return "Format: plugin info NAMA"

        name = parts[2].removesuffix(".py")

        if name not in files:
            return f"Plugin {name} tidak ditemukan."

        info = registry.plugins.get(name, {})
        tools = [
            item for item in registry.tools
            if item.get("plugin") == name
        ]

        lines = [
            f"Plugin: {name}",
            f"Status: {info.get('status', 'unknown')}",
            f"Jumlah tool: {len(tools)}"
        ]

        for tool in tools:
            lines.append(
                f"- {tool['name']}: {tool['description']}"
            )

        if info.get("error"):
            lines.append("Error: " + info["error"])

        return "\n".join(lines)

    if action in ("enable", "disable"):
        if len(parts) < 3:
            return f"Format: plugin {action} NAMA"

        name = parts[2].removesuffix(".py")

        if name not in files:
            return f"Plugin {name} tidak ditemukan."

        config = plugin_config_read()
        disabled = set(config["disabled"])

        if action == "disable":
            disabled.add(name)
        else:
            disabled.discard(name)

        config["disabled"] = sorted(disabled)
        plugin_config_write(config)

        load_plugins(registry)

        status = registry.plugins.get(name, {}).get(
            "status", "unknown"
        )

        return (
            f"Plugin {name} berhasil diperbarui.\n"
            f"Status sekarang: {status}."
        )

    if action == "reload":
        load_plugins(registry)

        active = sum(
            1 for item in registry.plugins.values()
            if item["status"] == "active"
        )

        failed = sum(
            1 for item in registry.plugins.values()
            if item["status"] == "error"
        )

        return (
            "Plugin berhasil dimuat ulang.\n"
            f"Aktif: {active}; gagal: {failed}; "
            f"tool: {len(registry.tools)}."
        )

    if action == "test":
        if len(parts) < 3:
            return "Format: plugin test NAMA"

        name = parts[2].removesuffix(".py")

        if name not in files:
            return f"Plugin {name} tidak ditemukan."

        info = registry.plugins.get(name, {})

        if info.get("status") == "active":
            return (
                f"TEST LULUS: {name}\n"
                f"Plugin berhasil dimuat.\n"
                f"Tool terdaftar: {info.get('tools', 0)}."
            )

        if info.get("status") == "disabled":
            return f"TEST DILEWATI: {name} sedang nonaktif."

        return (
            f"TEST GAGAL: {name}\n"
            + info.get("error", "Plugin belum berhasil dimuat.")
        )

    return (
        "Perintah plugin tidak dikenal.\n"
        "Gunakan: plugin list, info, enable, disable, "
        "reload, atau test."
    )


# =========================================================
# WIKIPEDIA INDONESIA
# Internet hanya diperlukan saat mengimpor.
# =========================================================

def wiki_import(query):
    """
    Sinkronisasi Wikipedia berdasarkan pageid dan revid.
    Mempertahankan doc_id dan memperbarui hanya konten yang berubah.
    """

    def normalize_title(value):
        value = str(value or "").replace("_", " ")
        return re.sub(r"\s+", " ", value).strip().casefold()

    params = {
        "action": "query",
        "generator": "search",
        "gsrsearch": query,
        "gsrlimit": "3",
        "prop": "extracts|info|revisions",
        "exintro": "1",
        "explaintext": "1",
        "inprop": "url",
        "rvprop": "ids",
        "format": "json",
        "formatversion": "2"
    }

    url = (
        "https://id.wikipedia.org/w/api.php?"
        + urllib.parse.urlencode(params)
    )

    request = urllib.request.Request(
        url,
        headers={
            "User-Agent": "GemindLocal/0.1 (local knowledge importer)"
        }
    )

    # Ambil seluruh respons sebelum membuka transaksi database.
    with urllib.request.urlopen(request, timeout=30) as response:
        payload = json.loads(
            response.read(4 * 1024 * 1024).decode("utf-8")
        )

    if payload.get("error"):
        error = payload["error"]
        raise RuntimeError(
            str(error.get("code", "unknown"))
            + ": "
            + str(error.get("info", "Wikipedia API error"))
        )

    if not isinstance(payload.get("query"), dict):
        raise RuntimeError("Respons Wikipedia tidak memiliki query.")

    pages = payload["query"].get("pages", [])

    if not isinstance(pages, list):
        raise RuntimeError("Format halaman Wikipedia tidak valid.")

    now = dt.datetime.now().isoformat(timespec="seconds")

    result = {
        "added": 0,
        "updated": 0,
        "unchanged": 0,
        "mapped": 0,
        "skipped": 0
    }

    db = connect()

    try:
        legacy_rows = db.execute("""
            SELECT doc_id,title
            FROM wiki_legacy
            WHERE status='unresolved'
        """).fetchall()

        legacy_by_title = {}

        for row in legacy_rows:
            key = normalize_title(row["title"])
            legacy_by_title.setdefault(key, []).append(row["doc_id"])

        for page in pages:
            title = str(page.get("title") or "").strip()
            extract = str(page.get("extract") or "").strip()

            try:
                pageid = int(page.get("pageid"))
            except (TypeError, ValueError):
                result["skipped"] += 1
                continue

            if pageid <= 0 or not title or not extract:
                result["skipped"] += 1
                continue

            revisions = page.get("revisions") or []
            revid = None

            if revisions:
                try:
                    revid = int(revisions[0]["revid"])
                except (TypeError, ValueError, KeyError):
                    pass

            fullurl = page.get("fullurl") or None
            text = re.sub(
                r"\s+", " ", title + ". " + extract
            ).strip()
            key = digest(text, "", "")

            current = db.execute("""
                SELECT pageid,title,doc_id,revid
                FROM wiki_pages
                WHERE pageid=?
            """, (pageid,)).fetchone()

            # Jika belum terdaftar, coba cocokkan dokumen legacy.
            if not current:
                matches = legacy_by_title.get(
                    normalize_title(title), []
                )

                if len(matches) == 1:
                    doc_id = matches[0]

                    occupied = db.execute("""
                        SELECT pageid
                        FROM wiki_pages
                        WHERE doc_id=?
                    """, (doc_id,)).fetchone()

                    if occupied:
                        result["skipped"] += 1
                        continue

                    db.execute("""
                        INSERT INTO wiki_pages
                        (pageid,title,doc_id,revid,url,updated)
                        VALUES(?,?,?,?,?,?)
                    """, (
                        pageid, title, doc_id, None, fullurl, now
                    ))

                    db.execute("""
                        UPDATE wiki_legacy
                        SET pageid=?,status='matched'
                        WHERE doc_id=?
                    """, (pageid, doc_id))

                    legacy_by_title[normalize_title(title)].remove(doc_id)
                    result["mapped"] += 1

                elif len(matches) > 1:
                    result["skipped"] += 1
                    continue

                else:
                    # Jangan mengambil alih dokumen dari sumber lain.
                    duplicate = db.execute("""
                        SELECT id,source,text
                        FROM docs
                        WHERE digest=?
                    """, (key,)).fetchone()

                    if duplicate:
                        result["skipped"] += 1
                        continue

                    cur = db.execute("""
                        INSERT INTO docs
                        (text,question,answer,source,digest,created)
                        VALUES(?,?,?,?,?,?)
                    """, (
                        text, "", "", "wikipedia-id", key, now
                    ))

                    doc_id = cur.lastrowid
                    extract_edges(db, doc_id, text)

                    db.execute("""
                        INSERT INTO wiki_pages
                        (pageid,title,doc_id,revid,url,updated)
                        VALUES(?,?,?,?,?,?)
                    """, (
                        pageid, title, doc_id, revid, fullurl, now
                    ))

                    result["added"] += 1
                    continue

                current = db.execute("""
                    SELECT pageid,title,doc_id,revid
                    FROM wiki_pages
                    WHERE pageid=?
                """, (pageid,)).fetchone()

            doc_id = current["doc_id"]

            doc = db.execute("""
                SELECT id,text,question,answer,digest
                FROM docs
                WHERE id=?
            """, (doc_id,)).fetchone()

            if not doc:
                raise RuntimeError(
                    f"Dokumen {doc_id} untuk pageid {pageid} tidak ditemukan."
                )

            new_digest = digest(text, "", "")
            content_changed = (
                doc["digest"] != new_digest
                or doc["text"] != text
                or doc["question"] != ""
                or doc["answer"] != ""
            )

            if content_changed:
                collision = db.execute("""
                    SELECT id
                    FROM docs
                    WHERE digest=? AND id<>?
                """, (new_digest, doc_id)).fetchone()

                if collision:
                    raise RuntimeError(
                        "Digest konten baru bertabrakan dengan "
                        f"dokumen lain: {collision['id']}"
                    )

                db.execute("""
                    UPDATE docs
                    SET text=?,question='',answer=?,digest=?
                    WHERE id=?
                """, (text, "", new_digest, doc_id))

                db.execute(
                    "DELETE FROM edges WHERE doc_id=?",
                    (doc_id,)
                )

                extract_edges(db, doc_id, text)

                db.execute(
                    "DELETE FROM trained_docs WHERE doc_id=?",
                    (doc_id,)
                )

                result["updated"] += 1

            else:
                result["unchanged"] += 1

            db.execute("""
                UPDATE wiki_pages
                SET title=?,revid=?,url=?,updated=?
                WHERE pageid=?
            """, (
                title, revid, fullurl, now, pageid
            ))

        db.commit()

    except Exception:
        db.rollback()
        raise
    finally:
        db.close()

    print(
        "Wikipedia sync: "
        f"{result['added']} baru, "
        f"{result['updated']} konten diperbarui, "
        f"{result['unchanged']} tidak berubah, "
        f"{result['mapped']} legacy dipetakan, "
        f"{result['skipped']} dilewati."
    )

    return result

# =========================================================
# AUTO LEARNING
# =========================================================


def learn_folder(dry_run=False):
    """
    Sinkronisasi learn/ secara aman.
    - Memindai dan mem-parsing semua file sebelum mengubah database.
    - Mempertahankan ID dokumen jika digest tetap sama.
    - Mengenali pemindahan file melalui digest dokumen.
    - Menghapus hanya dokumen learn: yang tidak lagi dimiliki file aktif.
    - Memperbarui manifest dan dokumen dalam satu transaksi.
    """
    os.makedirs(LEARN_DIR, exist_ok=True)

    supported = (".txt", ".md", ".csv", ".json", ".jsonl")
    files_data = {}
    desired = {}

    def add_item(relative, item):
        if isinstance(item, tuple):
            _, q, a = item
            q = str(q).strip()
            a = str(a).strip()
            text = re.sub(r"\s+", " ", (q + ". " + a)).strip()
        else:
            q = ""
            a = ""
            text = re.sub(r"[ \t]+", " ", str(item))
            text = re.sub(r"\n{3,}", "\n\n", text).strip()

        if not text and not a:
            return
        if not text:
            text = (q + ". " + a).strip(". ")
        if not q and not a and len(text) < 25:
            return

        key = digest(text, q, a)
        source = "learn:" + relative

        desired.setdefault(key, []).append({
            "text": text,
            "question": q,
            "answer": a,
            "source": source,
            "relative": relative
        })

    # Tahap 1: baca dan parsing semua file. Belum ada perubahan DB.
    for root, _, filenames in os.walk(LEARN_DIR):
        for filename in sorted(filenames):
            ext = os.path.splitext(filename)[1].lower()
            if ext not in supported:
                continue

            full_path = os.path.join(root, filename)
            relative = os.path.relpath(
                full_path, LEARN_DIR
            ).replace("\\", "/")

            with open(full_path, "rb") as f:
                raw_bytes = f.read()

            file_hash = hashlib.sha256(raw_bytes).hexdigest()
            raw = raw_bytes.decode("utf-8-sig")
            items = []

            if ext in (".txt", ".md"):
                items = [
                    part.strip()
                    for part in re.split(r"\n\s*\n", raw)
                    if part.strip()
                ]

            elif ext == ".csv":
                import csv
                import io

                reader = csv.DictReader(io.StringIO(raw))
                for row in reader:
                    normalized = {
                        str(k).strip().lower(): str(v or "").strip()
                        for k, v in row.items()
                        if k is not None
                    }
                    q = (
                        normalized.get("question")
                        or normalized.get("pertanyaan")
                        or ""
                    )
                    a = (
                        normalized.get("answer")
                        or normalized.get("jawaban")
                        or ""
                    )
                    text = (
                        normalized.get("text")
                        or normalized.get("context")
                        or normalized.get("content")
                        or normalized.get("pengetahuan")
                        or ""
                    )
                    if q and a:
                        items.append(("qa", q, a))
                    elif text:
                        items.append(text)

            elif ext in (".json", ".jsonl"):
                if ext == ".jsonl":
                    data = [
                        json.loads(line)
                        for line in raw.splitlines()
                        if line.strip()
                    ]
                else:
                    data = json.loads(raw)

                if not isinstance(data, list):
                    data = [data]

                for row in data:
                    if isinstance(row, dict):
                        normalized = {
                            str(k).strip().lower(): v
                            for k, v in row.items()
                        }
                        q = (
                            normalized.get("question")
                            or normalized.get("pertanyaan")
                            or ""
                        )
                        a = (
                            normalized.get("answer")
                            or normalized.get("jawaban")
                            or ""
                        )
                        text = (
                            normalized.get("text")
                            or normalized.get("context")
                            or normalized.get("content")
                            or normalized.get("pengetahuan")
                            or ""
                        )
                        if q and a:
                            items.append(("qa", str(q), str(a)))
                        elif text:
                            items.append(str(text))
                    elif isinstance(row, str):
                        items.append(row)

            files_data[relative] = file_hash

            for item in items:
                add_item(relative, item)

    # Tentukan satu source pemilik untuk setiap digest.
    # Jika digest sudah dimiliki sumber non-learn, jangan mengambil alih.
    db = connect()
    try:
        db.execute("BEGIN IMMEDIATE")

        existing_rows = db.execute(
            "SELECT id,text,question,answer,source,digest FROM docs"
        ).fetchall()
        existing = {row["digest"]: row for row in existing_rows}

        ownership = {}
        for key, candidates in desired.items():
            old = existing.get(key)

            if old and not str(old["source"]).startswith("learn:"):
                continue

            candidate_sources = sorted({
                item["source"] for item in candidates
            })

            if old and old["source"] in candidate_sources:
                ownership[key] = old["source"]
            else:
                ownership[key] = candidate_sources[0]

        wanted_learn = set(ownership)
        delete_ids = []
        move_count = 0
        add_count = 0
        keep_count = 0

        for row in existing_rows:
            source = str(row["source"])
            if not source.startswith("learn:"):
                continue

            if row["digest"] not in wanted_learn:
                delete_ids.append(row["id"])

        # Hapus hanya dokumen learn yang sudah tidak diinginkan.
        if delete_ids:
            marks = ",".join("?" for _ in delete_ids)
            db.execute(
                f"DELETE FROM edges WHERE doc_id IN ({marks})",
                delete_ids
            )
            db.execute(
                f"DELETE FROM trained_docs WHERE doc_id IN ({marks})",
                delete_ids
            )
            db.execute(
                f"DELETE FROM docs WHERE id IN ({marks})",
                delete_ids
            )

        # Tambah dokumen baru atau pindahkan source dokumen lama.
        for key, source in ownership.items():
            old = db.execute(
                "SELECT id,source FROM docs WHERE digest=?",
                (key,)
            ).fetchone()

            if old:
                if old["source"] != source:
                    db.execute(
                        "UPDATE docs SET source=? WHERE id=?",
                        (source, old["id"])
                    )
                    move_count += 1
                else:
                    keep_count += 1
                continue

            item = next(
                x for x in desired[key]
                if x["source"] == source
            )

            cur = db.execute("""
                INSERT INTO docs
                (text,question,answer,source,digest,created)
                VALUES(?,?,?,?,?,?)
            """, (
                item["text"],
                item["question"],
                item["answer"],
                source,
                key,
                dt.datetime.now().isoformat(timespec="seconds")
            ))
            doc_id = cur.lastrowid

            extract_edges(db, doc_id, item["text"])

            match = re.search(
                r"ibu\s*kota\s+(?:dari\s+)?(.+)",
                item["question"],
                re.I
            )
            if match and item["answer"]:
                db.execute("""
                    INSERT OR IGNORE INTO edges
                    (subject,relation,object,doc_id)
                    VALUES(?,?,?,?)
                """, (
                    match.group(1).strip().lower(),
                    "ibu_kota",
                    item["answer"],
                    doc_id
                ))

            add_count += 1

        # Manifest mencerminkan file yang benar-benar ada sekarang.
        db.execute("DELETE FROM learn_manifest")
        db.executemany("""
            INSERT INTO learn_manifest(path,digest,updated)
            VALUES(?,?,?)
        """, [
            (
                path,
                file_hash,
                dt.datetime.now().isoformat(timespec="seconds")
            )
            for path, file_hash in sorted(files_data.items())
        ])

        if dry_run:
            db.rollback()
            print("MODE: PREVIEW - tidak ada perubahan disimpan")
        else:
            db.commit()

        print("========== HASIL SINKRONISASI LEARN ==========")
        print("File aktif:", len(files_data))
        print("Dokumen unik dari file:", len(desired))
        print("Dokumen baru:", add_count)
        print("Source dipindahkan/diperbarui:", move_count)
        print("Dokumen dipertahankan:", keep_count)
        print("Dokumen learn yang akan/dihapus:", len(delete_ids))
        print("Manifest aktif:", len(files_data))
        print("Mode:", "PREVIEW" if dry_run else "APPLY")

        if delete_ids:
            print("\nID dokumen learn yang dihapus:")
            print(", ".join(map(str, delete_ids)))

    except Exception:
        db.rollback()
        raise
    finally:
        db.close()

    return add_count



# =========================================================
# SMART ANSWER + CONTEXT
# =========================================================


def answer(query, context=None, registry=None):
    # 1. Jalankan plugin dan kalkulator terlebih dahulu.
    if registry:
        tool_result = registry.run(query)
        if tool_result is not None:
            return str(tool_result)

    calc = calculate(query)
    if calc is not None:
        return calc

    low = str(query).lower().strip()

    # Deteksi sapaan sederhana agar tidak masuk pencarian dokumen.
    greeting = re.sub(r"[^a-zA-ZÀ-ÿ\s]", "", low).strip()
    greetings = {
        "alo", "halo", "hai", "hello", "helo", "hallo",
        "selamat pagi", "selamat siang", "selamat sore",
        "selamat malam", "assalamualaikum",
        "assalamu alaikum", "permisi"
    }

    if greeting in greetings:
        if greeting == "selamat pagi":
            return "Selamat pagi! Ada yang bisa saya bantu?"
        if greeting == "selamat siang":
            return "Selamat siang! Ada yang bisa saya bantu?"
        if greeting == "selamat sore":
            return "Selamat sore! Ada yang bisa saya bantu?"
        if greeting == "selamat malam":
            return "Selamat malam! Ada yang bisa saya bantu?"
        if greeting in ("assalamualaikum", "assalamu alaikum"):
            return "Waalaikumsalam. Ada yang bisa saya bantu?"
        return "Halo! Ada yang bisa saya bantu?"

    now = dt.datetime.now()

    # 2. Jawaban waktu dan tanggal.
    if "jam" in low and ("berapa" in low or "sekarang" in low):
        return now.strftime("%H:%M")

    if "tanggal" in low and ("berapa" in low or "sekarang" in low):
        return now.strftime("%d-%m-%Y")

    if "hari ini" in low:
        return [
            "Senin", "Selasa", "Rabu", "Kamis",
            "Jumat", "Sabtu", "Minggu"
        ][now.weekday()]

    # 3. Resolusi konteks pertanyaan lanjutan.
    q = str(query)

    followup_pattern = (
        r"\b(dia|ia|itu|tersebut|mereka|"
        r"bagaimana dengan|kalau|"
        r"ciri(?:-ciri)?(?:nya)?|karakteristik|"
        r"sifat(?:nya)?|contoh(?:nya)?|misalnya|"
        r"manfaat(?:nya)?|fungsi(?:nya)?|tujuan(?:nya)?|"
        r"tujuan(?:nya)?|struktur(?:nya)?|"
        r"langkah(?:nya)?|tahapan(?:nya)?|"
        r"bagian-bagian(?:nya)?|"
        r"kaidah kebahasaannya|"
        r"apa saja|sebutkan|berikan contoh)\b"
    )

    if context and re.search(followup_pattern, low):
        generic_context_words = set(tokens(
            "apa itu pengertian definisi arti makna "
            "ciri ciri-ciri karakteristik sifat tanda-tanda "
            "struktur susunan bagian-bagian sistematika "
            "fungsi manfaat kegunaan faedah tujuan maksud "
            "langkah tahapan prosedur teknik metode "
            "contoh misalnya sebutkan jelaskan berikan ikan "
            "bagaimana mengapa siapa kapan dimana "
            "tolong mohon coba uraikan ceritakan terangkan "
            "tuliskan paparkan ringkas rangkum "
            "yang adalah dan atau untuk dari pada dengan "
            "tentang mengenai terhadap dalam pada oleh "
            "sebagai secara yaitu yakni tersebut ini itu "
            "adakah apakah bisakah dapatkah saya aku kamu anda "
        ))

        context_text = ""

        # Cari mundur sampai menemukan pertanyaan yang memiliki topik.
        for turn in reversed(context):
            if isinstance(turn, dict):
                previous_user = str(
                    turn.get("user", "")
                ).strip()
            else:
                previous_user = str(turn).strip()

            if not previous_user:
                continue

            previous_tokens = tokens(previous_user)
            topic_words = [
                word for word in previous_tokens
                if word not in generic_context_words
                and len(word) >= 2
                and word.isalpha()
            ]

            if topic_words:
                context_text = previous_user
                break

        if context_text:
            q = context_text + " " + str(query)


    # 4. Klasifikasi intent.
    intent_patterns = {
        "definition": (
            r"\b(apa itu|pengertian|definisi|arti dari|makna)\b"
        ),
        "characteristics": (
            r"\b(ciri(?:-ciri)?(?:nya)?|karakteristik|sifat(?:nya)?|tanda-tanda)\b"
        ),
        "structure": (
            r"\b(struktur(?:nya)?|susunan|bagian-bagian|sistematika)\b"
        ),
        "function": (
            r"\b(fungsi(?:nya)?|manfaat(?:nya)?|kegunaan|faedah)\b"
        ),
        "purpose": (
            r"\b(tujuan(?:nya)?|maksud|bertujuan)\b"
        ),
        "steps": (
            r"\b(langkah|tahapan|prosedur|cara membuat|cara kerja|"
            r"cara melatih|teknik|metode)\b"
        ),
        "difference": (
            r"\b(perbedaan|beda|berbeda|dibandingkan)\b"
        ),
        "examples": (
            r"\b(contoh(?:nya)?|misalnya)\b"
        ),
        "language_features": (
            r"\b(kaidah kebahasaan|kaidah bahasa|"
            r"unsur kebahasaan|ciri kebahasaan)\b"
        )
    }

    intent = "general"

    for name, pattern in intent_patterns.items():
        if re.search(pattern, low):
            intent = name
            break

    # Mode penjelasan seluruh materi.
    comprehensive_request = (
        re.search(
            r"\b(seluruh|semua)\s+(?:isi\s+)?materi\b",
            low,
            re.I
        )
        or re.search(
            r"\b(materi|pembahasan)\b.*\b(lengkap|menyeluruh)\b",
            low,
            re.I
        )
        or re.search(
            r"\b(jelaskan|uraikan|paparkan|terangkan|bahas)"
            r"\s+(?:seluruh\s+|semua\s+)?materi\b",
            low,
            re.I
        )
        or re.search(
            r"\bdari\s+awal\s+sampai\s+akhir\b",
            low,
            re.I
        )
    )

    if comprehensive_request:
        intent = "comprehensive"

    # 5. Pisahkan kata topik dari kata perintah/intent.
    intent_words = set(tokens(
        "apa itu pengertian definisi arti makna "
        "ciri ciri-ciri karakteristik sifat tanda-tanda "
        "struktur susunan bagian-bagian sistematika "
        "fungsi manfaat kegunaan faedah "
        "tujuan maksud langkah tahapan prosedur teknik metode "
        "cara membuat cara kerja cara melatih melatih cara "
        "kerajaan raja perbedaan beda berbeda "
        "dibandingkan contoh misalnya sebutkan jelaskan "
        "kaidah kebahasaan kaidah bahasa unsur kebahasaan "
        "ciri kebahasaan "
        "apa bagaimana mengapa siapa kapan dimana di mana "
        "berapa kemana ke mana darimana dari mana "
        "tolong mohon coba uraikan ceritakan terangkan "
        "tuliskan paparkan ringkas rangkum carilah lengkap "
        "yang adalah dan atau untuk dari pada dengan "
        "tentang mengenai terhadap dalam pada oleh "
        "sebagai secara yaitu yakni tersebut ini itu "
        "adakah apakah bisakah dapatkah "
        "saya aku kamu anda kita mereka "
        "jelaskanlah sebutkanlah uraikanlah "
        "materi pembahasan penjelasan "
        "konsep hal sesuatu seseorang sesuatu tersebut "
        "tidak bukan belum dikenal diketahui "
        "informasi pengetahuan materi umum "
        "jelas menjelaskan pembahasan uraian "
        "saya kamu anda kita mereka "
        "ada jadi punya memiliki "
        "berapa nomor angka "
    ))

    query_tokens = tokens(q)
    topic_tokens = [
        word for word in query_tokens
        if (
            word not in intent_words
            and len(word) >= 2
            and word.isalpha()
        )
    ]

    # Mode komprehensif: ambil topik dari pertanyaan terbaru saja.
    # Kata instruksi cakupan tidak boleh memengaruhi pencarian dokumen.
    if comprehensive_request:
        comprehensive_words = set(tokens(
            "seluruh semua isi materi pembahasan lengkap menyeluruh "
            "dari awal sampai akhir jelaskan uraikan paparkan "
            "terangkan bahas"
        ))

        latest_tokens = tokens(low)
        topic_tokens = [
            word for word in latest_tokens
            if (
                word not in intent_words
                and word not in comprehensive_words
                and len(word) >= 2
                and word.isalpha()
            )
        ]

    topic_set = set(topic_tokens)
    query_set = set(query_tokens)

    if not topic_set:
        return (
            "Pertanyaan belum memiliki kata topik yang cukup "
            "jelas untuk dicari dalam Knowledge lokal."
        )

    # 6. Knowledge Graph.
    edges = graph_lookup(q)

    if edges and any(
        word in low
        for word in ("siapa", "ibu kota", "dimana", "di mana")
    ):
        edge = edges[0]

        return (
            f"{edge[1].title()} — {edge[3]} "
            "(berdasarkan relasi pengetahuan yang tersimpan)."
        )

    # 7. Ambil kandidat dari hybrid search.
    search_query = (
        " ".join(topic_tokens)
        if comprehensive_request
        else q
    )
    results = search(search_query, 16)

    # Prioritaskan artikel Wikipedia dengan judul yang tepat.
    raw_query_words = re.findall(r"[a-z0-9]+", str(query).lower())
    query_title = " ".join(raw_query_words)
    exact_wiki = []
    alias_wiki = []

    for item in results:
        if item.get("source") != "wikipedia-id":
            continue

        body = (item.get("text") or "").strip()
        title = re.split(r"[.!?\n]", body, maxsplit=1)[0].strip()
        title_words = re.findall(r"[a-z0-9]+", title.lower())

        if title_words and " ".join(title_words) == query_title:
            exact_wiki.append(item)

        if (
            query_title == "monas"
            and title.lower() == "monumen nasional"
            and re.search(r"\bmonas\b", body[:350], re.I)
        ):
            alias_wiki.append(item)

    if exact_wiki or alias_wiki:
        results = [(exact_wiki or alias_wiki)[0]]


    # Jawaban khusus berdasarkan cakupan materi sejarah lokal.
    raw_history_words = set(
        re.findall(r"[a-z0-9]+", str(query).lower())
    )

    if (
        intent == "general"
        and "majapahit" in raw_history_words
    ):
        history_db = connect()
        history_rows = history_db.execute(
            """
            SELECT id, text, source
            FROM docs
            WHERE id IN (1312, 1315, 1377)
            ORDER BY id
            """
        ).fetchall()
        history_db.close()

        found_ids = {row["id"] for row in history_rows}

        if {1312, 1315, 1377}.issubset(found_ids):
            return (
                "Majapahit merupakan salah satu kerajaan Hindu-Buddha "
                "di Nusantara. Materi lokal menyebut bahwa Majapahit "
                "memiliki sumber sejarah berupa prasasti dan karya sastra. "
                "Dalam konteks jalur rempah, Majapahit termasuk kerajaan "
                "yang memanfaatkan jaringan perdagangan Nusantara. "
                "Materi juga menyebut bahwa visi politik dwipantara "
                "Raja Kertanegara dari Singhasari diwariskan kepada "
                "keturunan raja di Majapahit.\n\n"
                "Batas informasi: database belum menyediakan uraian "
                "khusus mengenai pendirian Majapahit, urutan raja, "
                "puncak kejayaan, dan kemundurannya.\n\n"
                "Sumber lokal: learn:sejarah/indonesia-hindu-buddha.md, "
                "learn:sejarah/jalur-rempah-nusantara.md"
            )

    broad_history_query = (
        intent == "general"
        and "sejarah" in raw_history_words
        and bool(
            raw_history_words
            & {"indonesia", "nusantara"}
        )
        and raw_history_words.issubset({
            "sejarah", "indonesia", "nusantara",
            "bangsa", "ringkasan", "singkat",
            "umum", "jelaskan", "tentang", "apa",
            "itu", "bagaimana", "ceritakan", "garis",
            "besar"
        })
    )

    if broad_history_query:
        chronology = [
            (
                "1. Masa Praaksara",
                1336,
                "learn:sejarah/masa-praaksara.md"
            ),
            (
                "2. Asal-usul dan Migrasi Penduduk",
                1416,
                "learn:sejarah/teori-asal-usul-nenek-moyang.md"
            ),
            (
                "3. Pengaruh Hindu-Buddha",
                1375,
                "learn:sejarah/indonesia-hindu-buddha.md"
            ),
            (
                "4. Perkembangan Islam",
                1393,
                "learn:sejarah/indonesia-islam.md"
            ),
            (
                "5. Kolonialisme dan Perlawanan",
                1423,
                "learn:sejarah/kolonialisme-perlawanan.md"
            ),
            (
                "6. Pergerakan Nasional dan Kemerdekaan",
                1383,
                "learn:sejarah/pergerakan-nasional-kemerdekaan.md"
            ),
            (
                "7. Indonesia Setelah Kemerdekaan",
                1364,
                "learn:sejarah/indonesia-kontemporer.md"
            )
        ]

        history_db = connect()
        answer_parts = []
        used_sources = []

        for heading, doc_id, source_name in chronology:
            row = history_db.execute(
                """
                SELECT text
                FROM docs
                WHERE id = ? AND source = ?
                LIMIT 1
                """,
                (doc_id, source_name)
            ).fetchone()

            if not row or not row["text"]:
                continue

            content = re.sub(
                r"<!--.*?-->",
                "",
                row["text"],
                flags=re.S
            ).strip()

            content = re.sub(
                r"^#{1,6}\s*",
                "",
                content
            )
            content = re.sub(
                r"\s+",
                " ",
                content
            ).strip()

            if len(content) < 40:
                continue

            answer_parts.append(
                "**" + heading + "**\n" + content
            )
            used_sources.append(source_name)

        history_db.close()

        if answer_parts:
            return (
                "Garis besar sejarah berdasarkan materi "
                "yang tersimpan:\n\n"
                + "\n\n".join(answer_parts)
                + "\n\nCatatan: urutan ini merupakan ringkasan "
                "periode sejarah, bukan berarti semua wilayah "
                "mengalami perubahan pada waktu yang sama. "
                "Materi asal-usul penduduk juga memuat beberapa teori "
                "yang perlu dibedakan dari kesimpulan penelitian modern."
                + "\n\nSumber lokal: "
                + ", ".join(used_sources)
            )

    # Source Context Retrieval:
    # Ambil potongan lain dari file materi yang sesuai topik.
    source_context_ids = set()

    source_words = [
        word for word in topic_tokens
        if len(word) >= 3
    ]

    matched_source = None

    # Pilih sumber Knowledge berdasarkan skor pencarian,
    # kecocokan isi, dan pengelompokan dokumen per sumber.
    raw_topic_words = {
        word.lower()
        for word in topic_tokens
        if len(word) >= 3
    }

    source_groups = {}

    for result in results:
        candidate_source = result.get("source") or ""

        if not candidate_source.startswith("learn:"):
            continue

        if candidate_source.lower().endswith("readme.md"):
            continue

        searchable = " ".join((
            candidate_source,
            result.get("text") or "",
            result.get("question") or "",
            result.get("answer") or ""
        ))[:1800]

        document_tokens = set(tokens(searchable))
        matched_words = len(
            raw_topic_words.intersection(document_tokens)
        )

        try:
            score = float(result.get("score") or 0.0)
        except (TypeError, ValueError):
            score = 0.0

        group = source_groups.setdefault(
            candidate_source,
            {
                "scores": [],
                "matched_words": 0
            }
        )

        group["scores"].append(score)
        group["matched_words"] = max(
            group["matched_words"],
            matched_words
        )

    ranked_sources = []

    for source_name, group in source_groups.items():
        scores = sorted(
            group["scores"],
            reverse=True
        )

        best_score = scores[0] if scores else 0.0
        total_score = sum(scores[:3])
        overlap = group["matched_words"]

        # Jangan memilih sumber hanya karena skor kemiripan.
        # Sumber harus memiliki bukti kecocokan kata topik.
        minimum_source_overlap = (
            1 if len(raw_topic_words) <= 1 else 2
        )

        if overlap < minimum_source_overlap:
            continue

        # Skor pencarian tetap menjadi faktor utama.
        # Kecocokan topik membantu membedakan sumber
        # ketika skor beberapa dokumen berdekatan.
        relevance = (
            best_score
            + min(overlap, 5) * 0.006
        )

        ranked_sources.append((
            relevance,
            total_score,
            best_score,
            source_name
        ))

    if ranked_sources:
        ranked_sources.sort(
            key=lambda item: (
                item[0],
                item[1],
                item[2]
            ),
            reverse=True
        )

        matched_source = ranked_sources[0][3]

    if source_words and intent in (
        "definition", "characteristics", "structure",
        "function", "purpose", "steps", "difference",
        "examples", "language_features"
    ):
        source_db = connect()

        conditions = " OR ".join(
            ["LOWER(source) LIKE ?" for _ in source_words]
        )
        params = [
            "%" + word.lower() + "%"
            for word in source_words
        ]

        source_rows = source_db.execute(
            f"""
            SELECT id, text, question, answer, source
            FROM docs
            WHERE {conditions}
            ORDER BY id
            LIMIT 24
            """,
            params
        ).fetchall()

        existing_ids = {
            item.get("id") for item in results
        }

        for row in source_rows:
            if row["id"] in existing_ids:
                continue

            results.append({
                "id": row["id"],
                "text": row["text"],
                "question": row["question"],
                "answer": row["answer"],
                "source": row["source"],
                "score": 0.16,
                "_source_context": True
            })
            source_context_ids.add(row["id"])

        source_db.close()

    # Tambahkan dokumen dari sumber terpilih sebagai konteks.
    # Hasil pencarian utama tetap dipertahankan.
    if matched_source:
        source_db = connect()
        try:
            source_rows = source_db.execute(
                """
                SELECT id, text, question, answer, source
                FROM docs
                WHERE source = ?
                ORDER BY id
                LIMIT 24
                """,
                (matched_source,)
            ).fetchall()
        finally:
            source_db.close()

        existing_ids = {
            item.get("id") for item in results
        }

        for row in source_rows:
            if row["id"] in existing_ids:
                continue

            results.append({
                "id": row["id"],
                "text": row["text"],
                "question": row["question"],
                "answer": row["answer"],
                "source": row["source"],
                "score": 0.16,
                "_source_context": True
            })
            source_context_ids.add(row["id"])
            existing_ids.add(row["id"])

    if not results:
        return (
            "Saya belum menemukan informasi yang cukup. "
            "Tambahkan materi melalui learn/ atau gunakan --wiki."
        )


    # Artikel Wikipedia memakai source bersama.
    # Hindari menggabungkan beberapa artikel berbeda.
    if (
        results
        and results[0].get("source") == "wikipedia-id"
    ):
        results = [results[0]]

    candidates = []
    seen = set()

    intent_markers = {
        "definition": (
            r"\b(adalah|merupakan|ialah|yaitu|diartikan|"
            r"didefinisikan|berarti)\b"
        ),
        "characteristics": (
            r"\b(ciri(?:-ciri)?|karakteristik|bersifat|"
            r"memiliki|mempunyai|ditandai|umumnya|"
            r"biasanya|terdapat|ditunjukkan oleh)\b"
        ),
        "structure": (
            r"\b(struktur|bagian(?:-bagian)?|susunan|"
            r"sistematika|terdiri atas|terdiri dari|"
            r"tesis|argumentasi|penegasan ulang|"
            r"orientasi|komplikasi|resolusi|abstrak|"
            r"evaluasi|koda|pembukaan|penutup)\b"
        ),
        "function": (
            r"\b(fungsi|manfaat|berguna|digunakan untuk|"
            r"berfungsi|kegunaan|bermanfaat)\b"
        ),
        "purpose": (
            r"\b(bertujuan|dimaksudkan|bermaksud|"
            r"dimaksud untuk|supaya bisa|agar bisa|agar dapat|"
            r"menghibur|menyampaikan pesan|menggambarkan kehidupan|"
            r"mengajak pembaca|memberikan pelajaran|"
            r"kritik sosial|rasa senang)\b"
        ),
        "steps": (
            r"\b(pertama|kedua|ketiga|selanjutnya|"
            r"kemudian|setelah itu|langkah|tahapan|prosedur|"
            r"skimming|scanning|teknik|metode|nglatih|melatih|"
            r"waca|temtokake|gunakake|goleki|tulisen)\b"
        ),
        "difference": (
            r"\b(sedangkan|berbeda|perbedaan|"
            r"dibandingkan|berbeda dengan)\b"
        ),
        "examples": (
            r"\b(contohnya|misalnya|sebagai contoh|"
            r"contoh dari)\b"
        )
    }

    unrelated_markers = {
        "characteristics": r"\b(fungsi|manfaat|tujuan)\b",
        "structure": r"\b(fungsi|manfaat|tujuan)\b",
        "function": r"\b(ciri-ciri|karakteristik|struktur)\b",
        "purpose": (
            r"\b(ciri-ciri|karakteristik|struktur|"
            r"keindahan kepada pembaca|nilai-nilai moral|"
            r"nilai kebenaran|ajaran agama|"
            r"fungsi cerpen|manfaat cerpen|"
            r"aja nindakake|dihindari|hindari)\b"
        ),
        "steps": r"\b(fungsi|manfaat|pengertian)\b"
    }

    def clean_sentence(value):
        value = re.sub(r"<!--.*?-->", " ", value)
        value = re.sub(r"<[^>]+>", " ", value)
        value = re.sub(r"^\s{0,3}#{1,6}\s*", "", value)
        value = re.sub(r"^\s*[-*+•·]\s*", "", value)
        value = re.sub(r"^\s*\d+[.)]\s*", "", value)
        value = re.sub(r"\*\*|__", "", value)
        value = re.sub(r"`", "", value)
        value = re.sub(r"\s+", " ", value)
        return value.strip(" \t\r\n-•;")

    def add_candidate(
        sentence, source, doc_score,
        is_qa=False, source_context=False
    ):
        sentence = clean_sentence(sentence)

        minimum_length = 8 if source_context else 18

        if len(sentence) < minimum_length or len(sentence) > 650:
            return

        if sentence.endswith("?"):
            return

        # Abaikan instruksi latihan dan label soal/jawaban.
        if re.search(
            r"\b(wacanen|pitakon|wangsulan|jawaban)\s*:",
            sentence,
            re.I
        ) or re.match(r"^wacanen\b", sentence, re.I):
            return

        # Tolak kalimat rumpang atau soal yang belum dijawab.
        if re.search(
            r"(\.{2,}|…|_{2,}|\[\s*\]|\(\s*\))",
            sentence
        ):
            return

        # Tolak instruksi dan pola soal pilihan/latihan.
        if re.search(
            r"\b(berikut\s+(yang|manakah|merupakan)|"
            r"pilihlah|jawablah|kerjakanlah|"
            r"lengkapilah|isilah titik-titik|"
            r"pernyataan berikut)\b",
            sentence,
            re.I
        ):
            return

        if re.match(
            r"^(sebutkan|jelaskan|jawablah|diskusikan|"
            r"kerjakan|tuliskan|buatlah|carilah|"
            r"daftar isi|sumber:)\b",
            sentence,
            re.I
        ):
            return

        # Buang kalimat yang hanya berupa judul.
        if re.match(
            r"^(pengertian|ciri-ciri|karakteristik|"
            r"struktur|fungsi|tujuan|contoh|"
            r"kaidah kebahasaan)\s+[^.!?]{0,70}$",
            sentence,
            re.I
        ) and not re.search(
            r"\b(adalah|merupakan|terdiri|yaitu|ialah)\b",
            sentence,
            re.I
        ):
            return

        st = set(tokens(sentence))
        if not st:
            return

        overlap = len(topic_set & st)
        query_overlap = len(query_set & st)

        marker = intent_markers.get(intent)

        if overlap == 0:
            return


        effective_overlap = max(1, overlap)

        coverage = effective_overlap / max(1, len(topic_set))
        precision = effective_overlap / max(1, len(st))
        normalized_doc = min(
            1.0, max(0.0, float(doc_score or 0.0))
        )

        score = (
            0.68 * coverage
            + 0.10 * precision
            + 0.22 * normalized_doc
        )

        if query_overlap:
            score += 0.025 * min(
                1.0, query_overlap / max(1, len(query_set))
            )

        if marker:
            intent_match = bool(re.search(marker, sentence, re.I))
            if not intent_match and not source_context:
                return
            if intent_match:
                score += 0.19

        # Hindari mencampurkan jenis informasi lain.
        unrelated = unrelated_markers.get(intent)

        if unrelated and re.search(unrelated, sentence, re.I):
            score -= 0.22

        # Khusus pertanyaan ciri cerpen, jangan mengambil
        # penjelasan kaidah kebahasaan sebagai ciri utama.
        if (
            intent == "characteristics"
            and re.search(
                r"\b(kaidah kebahasaan|fungsi cerpen|"
                r"manfaat cerpen|tujuan cerpen)\b",
                sentence,
                re.I
            )
        ):
            score -= 0.30

        if is_qa:
            score += 0.035

        if len(st) > max(35, len(topic_set) * 12):
            score -= 0.025

        key = re.sub(
            r"[^a-z0-9]+", " ", sentence.lower()
        ).strip()

        if key in seen:
            return

        seen.add(key)

        candidates.append({
            "score": score,
            "sentence": sentence,
            "source": source,
            "overlap": effective_overlap,
            "source_context": bool(source_context),
            "sequence": len(candidates),
            "intent_match": bool(
                marker and re.search(marker, sentence, re.I)
            )
        })

    # 8. Ekstraksi kalimat dari dokumen.
    for result_index, result in enumerate(results):
        source = result.get("source") or "database"

        # README adalah indeks materi, bukan sumber jawaban.
        if source.startswith("learn:") and source.lower().endswith("readme.md"):
            continue

        doc_score = result.get("score", 0.0)

        # Izinkan konteks dari dokumen utama dan file materi
        # yang jalur sumbernya cocok dengan seluruh kata topik.
        source_context = (
            bool(result.get("_source_context"))
            or bool(
                source_words
                and all(word.lower() in source.lower()
                        for word in source_words)
            )
            or (
                matched_source is not None
                and source == matched_source
            )
        )

        if result.get("answer"):
            add_candidate(
                result["answer"],
                source,
                doc_score,
                True,
                source_context
            )

        text = result.get("text") or ""

        # Pecah baris, daftar, dan kalimat.
        for line in text.splitlines():
            line = line.strip()

            if not line or line.startswith("<!--"):
                continue

            # Lewati judul biasa yang bukan kalimat atau daftar.
            # Pertahankan butir daftar dan kalimat berpenanda baca.
            is_list_item = bool(re.match(
                r"^\s*(?:[-*+•·]|\d+[.)])\s+",
                line
            ))
            has_sentence_ending = bool(re.search(
                r"[.!?:;]\s*$",
                line
            ))

            if (
                not is_list_item
                and not has_sentence_ending
                and len(line) <= 100
            ):
                continue

            # Jangan jadikan judul Markdown sebagai jawaban.
            if re.match(r"^#{1,6}\s", line):
                continue

            # Lewati baris tabel Markdown.
            if line.startswith("|") and "|" in line[1:]:
                continue

            line = re.sub(r"^\s*#{1,6}\s*", "", line)

            parts = re.split(
                r"(?<=[.!?])\s+|[;•·]\s*|(?<!\d)\s+[-–]\s+",
                line
            )

            for sentence in parts:
                add_candidate(
                    sentence,
                    source,
                    doc_score,
                    False,
                    source_context
                )


    # GEMIND MARKDOWN STRUCTURED ANSWER
    # Membaca isi materi berdasarkan susunan heading Markdown.
    if matched_source and matched_source.startswith("learn:"):
        relative_path = matched_source[len("learn:"):]
        markdown_file = Path("learn") / relative_path

        if markdown_file.is_file():
            markdown = markdown_file.read_text(
                encoding="utf-8",
                errors="replace"
            )

            lines = markdown.splitlines()
            headings = []

            for line_index, line in enumerate(lines):
                match = re.match(
                    r"^(#{1,6})\s+(.+?)\s*$",
                    line
                )
                if match:
                    headings.append({
                        "level": len(match.group(1)),
                        "title": match.group(2).strip(),
                        "start": line_index
                    })

            excluded_heading = re.compile(
                r"\b(latihan|uji kompetensi|"
                r"soal latihan|evaluasi|"
                r"daftar pustaka|referensi|"
                r"lembar kerja|aktivitas siswa)\b",
                re.I
            )

            heading_patterns = {
                "definition": r"\b(pengertian|definisi)\b",
                "characteristics": r"\b(ciri(?:-ciri)?|karakteristik)\b",
                "structure": r"\b(struktur|susunan|bagian-bagian)\b",
                "function": r"\b(fungsi|manfaat|kegunaan)\b",
                "purpose": r"\b(tujuan|maksud)\b",
                "steps": r"\b(langkah|tahapan|prosedur|cara menyusun)\b",
                "difference": r"\b(perbedaan|perbandingan)\b",
                "examples": r"\b(contoh|ilustrasi)\b",
                "language_features": (
                    r"\b(kaidah kebahasaan|kaidah bahasa|"
                    r"unsur kebahasaan|ciri kebahasaan)\b"
                )
            }

            def markdown_section(heading):
                start = heading["start"] + 1
                end = len(lines)

                for following in headings:
                    if following["start"] <= heading["start"]:
                        continue

                    if following["level"] <= heading["level"]:
                        end = following["start"]
                        break

                content = []
                skip_level = None

                for raw_line in lines[start:end]:
                    value = raw_line.strip()

                    if not value or value.startswith("<!--"):
                        continue

                    if re.match(r"^[-*_]{3,}$", value):
                        continue

                    child_heading = re.match(
                        r"^(#{1,6})\s+(.+?)\s*$",
                        value
                    )

                    if child_heading:
                        child_level = len(child_heading.group(1))
                        child_title = child_heading.group(2).strip()

                        if skip_level is not None:
                            if child_level <= skip_level:
                                skip_level = None
                            else:
                                continue

                        # Ringkasan umum tidak mengambil subbagian
                        # contoh, perbedaan, dan pendalaman.
                        skip_general_subsection = (
                            intent == "general"
                            and re.match(
                                r"^\s*(contoh|perbedaan|pendalaman)\b",
                                child_title,
                                re.I
                            )
                        )

                        if (
                            excluded_heading.search(child_title)
                            or skip_general_subsection
                        ):
                            skip_level = child_level
                            continue

                        value = "**" + child_title + "**"
                    else:
                        if skip_level is not None:
                            continue

                        value = re.sub(
                            r"^\s*(?:[-*+•·]|\d+[.)])\s+",
                            "- ",
                            value
                        )

                    value = re.sub(
                        r"\*\*(.*?)\*\*",
                        r"\1",
                        value
                    )
                    value = re.sub(
                        r"__(.*?)__",
                        r"\1",
                        value
                    )
                    value = re.sub(
                        r"`([^`]*)`",
                        r"\1",
                        value
                    )
                    value = re.sub(r"\s+", " ", value).strip()

                    if value:
                        # Buang pertanyaan latihan dan instruksi soal.
                        if value.endswith("?") or re.match(
                            r"^(mengapa|kenapa|bagaimana|"
                            r"sebutkan|jelaskan|bedakan|"
                            r"jawablah|diskusikan|"
                            r"lengkapilah|pilihlah)\b",
                            value,
                            re.I
                        ):
                            continue

                        content.append(value)

                return content

            requested = [
                name for name, pattern in intent_patterns.items()
                if re.search(pattern, low)
            ]

            selected_sections = []

            # Mode lengkap: ambil semua heading utama.
            if intent == "comprehensive":
                main_level = next(
                    (
                        heading["level"]
                        for heading in headings
                        if heading["level"] >= 2
                    ),
                    min(
                        (heading["level"] for heading in headings),
                        default=None
                    )
                )

                if main_level is not None:
                    selected_sections = [
                        heading for heading in headings
                        if heading["level"] == main_level
                        and not excluded_heading.search(heading["title"])
                    ]

            # Pertanyaan khusus: cari bagian yang sesuai.
            elif intent != "general":
                wanted = requested or [intent]

                for wanted_intent in wanted:
                    pattern = heading_patterns.get(wanted_intent)

                    if not pattern:
                        continue

                    matching_headings = []

                    for heading in headings:
                        if excluded_heading.search(heading["title"]):
                            continue

                        if re.search(pattern, heading["title"], re.I):
                            matching_headings.append(heading)

                    # Prioritaskan judul yang paling sesuai dengan
                    # istilah yang digunakan dalam pertanyaan.
                    if wanted_intent == "characteristics":
                        query_uses_characteristic = bool(
                            re.search(r"\bkarakteristik\b", low, re.I)
                        )

                        def characteristic_priority(heading):
                            title = re.sub(
                                r"[-_]+",
                                " ",
                                heading["title"].lower()
                            )

                            if query_uses_characteristic:
                                if re.search(
                                    r"\bkarakteristik\b",
                                    title
                                ):
                                    return 0

                                if re.search(r"\bciri\s+ciri\b", title):
                                    return 1

                                return 2

                            if re.search(r"\bciri\s+ciri\b", title):
                                return 0

                            if re.search(r"\bciri\b", title):
                                return 1

                            if re.search(r"\bkarakteristik\b", title):
                                return 2

                            return 3

                        matching_headings.sort(
                            key=characteristic_priority
                        )

                    if matching_headings:
                        selected_sections.append(
                            matching_headings[0]
                        )

            # Pertanyaan umum: ambil bagian utama.
            else:
                main_level = next(
                    (
                        heading["level"]
                        for heading in headings
                        if heading["level"] >= 2
                    ),
                    None
                )

                if main_level is not None:
                    selected_sections = [
                        heading for heading in headings
                        if heading["level"] == main_level
                        and not excluded_heading.search(heading["title"])
                        and not re.match(
                            r"^\s*(contoh|perbedaan|pendalaman)\b",
                            heading["title"],
                            re.I
                        )
                    ]

            # Hilangkan heading duplikat dan pertahankan urutan dokumen.
            unique_sections = []
            seen_headings = set()

            for heading in selected_sections:
                key = re.sub(
                    r"[^a-z0-9]+",
                    " ",
                    heading["title"].lower()
                ).strip()

                if key in seen_headings:
                    continue

                seen_headings.add(key)
                unique_sections.append(heading)

            answer_parts = []
            total_chars = 0

            for heading in unique_sections:
                content = markdown_section(heading)

                if not content:
                    continue

                # Jangan memasukkan bagian yang hanya berisi instruksi.
                content = [
                    item for item in content
                    if not re.match(
                        r"^(jawablah|kerjakanlah|diskusikan|"
                        r"pilihlah|lengkapilah|buatlah tugas)\b",
                        item,
                        re.I
                    )
                ]

                if not content:
                    continue

                section_text = "\n".join(content)

                # Pertahankan isi setiap bagian secara utuh.
                # Batas total jawaban tetap dikontrol oleh total_chars.

                part = "**" + heading["title"] + "**\n" + section_text

                if (
                    intent != "comprehensive"
                    and total_chars + len(part) > 5200
                ):
                    break

                answer_parts.append(part)
                total_chars += len(part)

                # Pertanyaan khusus cukup mengambil bagian yang cocok.
                if (
                    intent not in ("general", "comprehensive")
                    and len(answer_parts) >= 3
                ):
                    break

                if intent == "general" and len(answer_parts) >= 8:
                    break

            if answer_parts:
                return (
                    "\n\n".join(answer_parts)
                    + "\n\nSumber lokal: "
                    + matched_source
                )

    if not candidates:
        return (
            "Informasi yang ditemukan belum cukup relevan "
            "untuk menjawab pertanyaan secara akurat. "
            "Coba gunakan kata topik yang lebih spesifik "
            "atau tambahkan materi terkait ke Knowledge lokal."
        )


    # GEMIND MULTI INTENT ANSWER
    # Menjawab beberapa permintaan dalam satu pertanyaan.
    requested_intents = [
        name for name, pattern in intent_patterns.items()
        if re.search(pattern, low)
    ]

    if len(requested_intents) >= 2 and candidates:

        # GEMIND STRUCTURED SOURCE EXTRACTION
        # Baca subjudul dan isi langsung dari file Markdown.
        if matched_source and matched_source.startswith("learn:"):
            relative_path = matched_source[len("learn:"):]
            source_file = Path("learn") / relative_path

            if source_file.is_file():
                markdown = source_file.read_text(
                    encoding="utf-8",
                    errors="replace"
                )

                lines = markdown.splitlines()
                headings = []

                for index, line in enumerate(lines):
                    match = re.match(
                        r"^(#{1,6})\s+(.+?)\s*$",
                        line
                    )
                    if match:
                        headings.append({
                            "level": len(match.group(1)),
                            "title": match.group(2).strip(),
                            "start": index
                        })

                def extract_heading(pattern, stop_pattern=None,
                                    include_children=False):
                    selected = None

                    for heading in headings:
                        if re.search(
                            pattern, heading["title"], re.I
                        ):
                            selected = heading
                            break

                    if selected is None:
                        return []

                    start = selected["start"] + 1
                    end = len(lines)

                    for heading in headings:
                        if heading["start"] <= selected["start"]:
                            continue

                        if heading["level"] <= selected["level"]:
                            end = heading["start"]
                            break

                        if (
                            stop_pattern
                            and heading["level"] > selected["level"]
                            and re.search(
                                stop_pattern,
                                heading["title"],
                                re.I
                            )
                        ):
                            end = heading["start"]
                            break

                        if (
                            not include_children
                            and heading["level"] > selected["level"]
                        ):
                            end = heading["start"]
                            break

                    content = []

                    for line in lines[start:end]:
                        value = line.strip()

                        if not value or value.startswith("<!--"):
                            continue

                        if re.match(r"^[-*_]{3,}$", value):
                            continue

                        value = re.sub(
                            r"^\s*(?:[-*+•]|\d+[.)])\s+",
                            "",
                            value
                        )
                        value = re.sub(
                            r"\*\*(.*?)\*\*",
                            r"\1",
                            value
                        )
                        value = re.sub(
                            r"__(.*?)__",
                            r"\1",
                            value
                        )
                        value = re.sub(r"`([^`]*)`", r"\1", value)
                        value = re.sub(r"\s+", " ", value).strip()

                        if value:
                            content.append(value)

                    return content

                structured_sections = []

                extraction_map = {
                    "definition": (
                        "Pengertian",
                        r"^1\.\s*Pengertian Teks Anekdot$",
                        r"^Tujuan Teks Anekdot$",
                        False
                    ),
                    "characteristics": (
                        "Ciri-ciri",
                        r"^2\.\s*Ciri[\s-]*Ciri Teks Anekdot$",
                        None,
                        True
                    ),
                    "structure": (
                        "Struktur",
                        r"^4\.\s*Struktur Teks Anekdot$",
                        None,
                        True
                    ),
                    "purpose": (
                        "Tujuan",
                        r"^Tujuan Teks Anekdot$",
                        None,
                        False
                    )
                }

                for requested in requested_intents:
                    config = extraction_map.get(requested)

                    if not config:
                        continue

                    label, heading_pattern, stop_pattern, children = config

                    content = extract_heading(
                        heading_pattern,
                        stop_pattern,
                        children
                    )

                    if not content:
                        continue

                    # Batasi isi definisi agar tidak mengambil
                    # bagian tujuan yang berada di subjudul lain.
                    if requested == "definition":
                        content = [
                            value for value in content
                            if not re.match(
                                r"^(Menghibur pembaca|Menyampaikan kritik|"
                                r"Mengungkapkan kebenaran|Mengajak pembaca|"
                                r"Menyampaikan pesan moral|Menyoroti kebiasaan)",
                                value,
                                re.I
                            )
                        ]

                    # Struktur perlu mempertahankan nama setiap bagian.
                    if requested == "structure":
                        structure_lines = []
                        structure_names = [
                            "Abstraksi", "Orientasi", "Krisis",
                            "Reaksi", "Koda"
                        ]
                        found_structure = {}

                        for heading in headings:
                            match = re.match(
                                r"^[1-5]\.\s*(Abstraksi|Orientasi|"
                                r"Krisis|Reaksi|Koda)\b",
                                heading["title"],
                                re.I
                            )
                            if not match:
                                continue

                            heading_name = match.group(1).capitalize()
                            found_structure.setdefault(
                                heading_name, heading
                            )

                        for structure_index, heading_name in enumerate(
                            structure_names, 1
                        ):
                            heading = found_structure.get(heading_name)
                            if heading is None:
                                continue

                            structure_lines.append(
                                f"**{structure_index}. {heading_name}**"
                            )

                            next_index = len(lines)
                            for following in headings:
                                if following["start"] > heading["start"]:
                                    next_index = following["start"]
                                    break

                            for raw_line in lines[
                                heading["start"] + 1:next_index
                            ]:
                                value = raw_line.strip()

                                if not value or value.startswith("<!--"):
                                    continue

                                value = re.sub(
                                    r"^\s*(?:[-*+•]|\d+[.)])\s+",
                                    "",
                                    value
                                )
                                value = re.sub(
                                    r"\*\*(.*?)\*\*",
                                    r"\1",
                                    value
                                )
                                value = re.sub(
                                    r"\s+", " ", value
                                ).strip()

                                if value:
                                    structure_lines.append(value)

                        if structure_lines:
                            content = structure_lines

                    structured_sections.append(
                        "**" + label + "**\n"
                        + "\n".join(content)
                    )

                if len(structured_sections) >= 2:
                    return (
                        "\n\n".join(structured_sections)
                        + "\n\nSumber lokal: "
                        + matched_source
                    )

        section_rules = {
            "definition": (
                "Pengertian",
                r"\b(adalah|merupakan|ialah|diartikan|"
                r"didefinisikan|berarti|pengertian|definisi)\b"
            ),
            "characteristics": (
                "Ciri-ciri",
                r"\b(ciri(?:-ciri)?|karakteristik|bersifat|"
                r"memiliki|mempunyai|ditandai|umumnya|"
                r"biasanya|terdapat|lucu|humor|singkat|"
                r"kritik|sindiran)\b"
            ),
            "structure": (
                "Struktur",
                r"\b(struktur|bagian(?:-bagian)?|susunan|"
                r"sistematika|terdiri atas|terdiri dari|"
                r"orientasi|komplikasi|resolusi|abstraksi|"
                r"abstrak|krisis|reaksi|koda|evaluasi)\b"
            ),
            "function": (
                "Fungsi dan manfaat",
                r"\b(fungsi|manfaat|berguna|digunakan untuk|"
                r"berfungsi|kegunaan|bermanfaat)\b"
            ),
            "purpose": (
                "Tujuan",
                r"\b(tujuan|bertujuan|dimaksudkan|bermaksud|"
                r"menghibur|menyampaikan pesan|mengajak pembaca|"
                r"memberikan pelajaran|kritik sosial|sindiran|"
                r"menyampaikan kritik|menyadarkan)\b"
            ),
            "steps": (
                "Langkah-langkah",
                r"\b(pertama|kedua|ketiga|selanjutnya|"
                r"kemudian|setelah itu|langkah|tahapan|prosedur)\b"
            ),
            "difference": (
                "Perbedaan",
                r"\b(sedangkan|berbeda|perbedaan|"
                r"dibandingkan|berbeda dengan)\b"
            ),
            "examples": (
                "Contoh",
                r"\b(contohnya|misalnya|sebagai contoh|"
                r"contoh dari)\b"
            )
        }

        sections = []
        used_sentences = set()

        for requested in requested_intents:
            rule = section_rules.get(requested)
            if not rule:
                continue

            heading, marker_pattern = rule
            matching = []

            for candidate in candidates:
                sentence = candidate["sentence"]
                key = re.sub(
                    r"[^a-z0-9]+", " ", sentence.lower()
                ).strip()

                if key in used_sentences:
                    continue

                if not re.search(marker_pattern, sentence, re.I):
                    continue

                matching.append(candidate)

            # Prioritaskan kalimat dari dokumen sumber yang cocok.
            matching.sort(
                key=lambda item: (
                    bool(item.get("source_context")),
                    item.get("score", 0.0),
                    -item.get("sequence", 0)
                ),
                reverse=True
            )

            selected = []
            for candidate in matching:
                sentence = candidate["sentence"]
                key = re.sub(
                    r"[^a-z0-9]+", " ", sentence.lower()
                ).strip()

                if key in used_sentences:
                    continue

                selected.append(sentence)
                used_sentences.add(key)

                if len(selected) >= 4:
                    break

            if selected:
                sections.append(
                    "**" + heading + "**\n"
                    + "\n\n".join(selected)
                )

        if len(sections) >= 2:
            multi_sources = list(dict.fromkeys(
                candidate["source"]
                for candidate in candidates
                if re.sub(
                    r"[^a-z0-9]+", " ",
                    candidate["sentence"].lower()
                ).strip() in used_sentences
            ))

            return (
                "\n\n".join(sections)
                + "\n\nSumber lokal: "
                + ", ".join(multi_sources)
            )

    # 9. Ranking kandidat.
    if results and results[0].get("source") == "wikipedia-id":
        # Artikel ensiklopedia dipertahankan sesuai urutan aslinya.
        candidates.sort(key=lambda item: item["sequence"])
    else:
        candidates.sort(
            key=lambda item: (
                item["intent_match"],
                item["score"],
                item["overlap"],
                -item["sequence"]
            ),
            reverse=True
        )

    # Filter khusus teknik membaca hanya berlaku
    # ketika pertanyaan memang membahas aktivitas membaca.
    if intent == "steps":
        reading_context = bool(re.search(
            r"\b(membaca|bacaan|bacaan cepat|membaca cepat|"
            r"pemahaman bacaan|wacana|skimming|scanning|"
            r"waca|maca)\b",
            low,
            re.I
        ))

        if (
            reading_context
            and re.search(r"\b(teknik|metode)\b", low)
            and not re.search(r"\b(cara melatih|nglatih)\b", low)
        ):
            candidates = [
                item for item in candidates
                if re.match(
                    r"^(skimming|scanning)\s*:",
                    item["sentence"],
                    re.I
                )
            ]

        elif (
            reading_context
            and re.search(r"\b(cara melatih|nglatih)\b", low)
        ):
            candidates = [
                item for item in candidates
                if re.search(
                    r"\b(waca judhul|temtokake|gunakake|"
                    r"sawise maca|tulisen)\b",
                    item["sentence"],
                    re.I
                )
            ]

    if not candidates:
        return (
            "File materi ditemukan, tetapi belum ada "
            "kalimat yang dapat digunakan sebagai jawaban."
        )

    best = candidates[0]

    minimum_overlap = 1 if len(topic_set) <= 1 else 2

    if (
        best["overlap"] < minimum_overlap
        or best["score"] < 0.10
    ):
        return (
            "Informasi yang ditemukan belum cukup relevan "
            "untuk menjawab pertanyaan secara akurat."
        )

    # 10. Pemilihan kalimat pendukung.
    chosen = [best]
    chosen_tokens = set(tokens(best["sentence"]))

    # Jawaban dapat memuat beberapa bagian materi yang relevan.
    max_sentences = 8

    for item in candidates[1:]:
        if len(chosen) >= max_sentences:
            break

        if item["source_context"]:
            minimum_score = max(
                best["score"] * 0.30,
                best["score"] - 0.42
            )
        else:
            minimum_score = max(
                best["score"] * 0.48,
                best["score"] - 0.24
            )

        if item["score"] < minimum_score:
            continue

        if (
            intent != "general"
            and not item["intent_match"]
            and not item.get("source_context")
        ):
            continue

        st = set(tokens(item["sentence"]))

        if not st:
            continue

        similarity = max(
            (
                len(set(tokens(selected["sentence"])) & st)
                / max(
                    1,
                    len(set(tokens(selected["sentence"])) | st)
                )
            )
            for selected in chosen
        )

        if similarity > 0.72:
            continue

        # Kandidat tambahan harus tetap membahas topik.
        if len(topic_set & st) == 0:
            continue

        chosen.append(item)
        chosen_tokens.update(st)

    # 11. Susun jawaban dan sumber.
    answer_lines = []
    for item in chosen:
        sentence = item["sentence"]

        if sentence not in answer_lines:
            answer_lines.append(sentence)

    sources = list(dict.fromkeys(
        item["source"] for item in chosen
    ))

    return (
        "\n\n".join(answer_lines)
        + "\n\nSumber lokal: "
        + ", ".join(sources)
    )


# =========================================================
# WEB DASHBOARD
# =========================================================

def dashboard_html(query="", notice=""):
    db = connect()

    total = db.execute(
        "SELECT COUNT(*) n FROM docs"
    ).fetchone()["n"]

    if query:
        rows = db.execute("""
            SELECT id,text,source
            FROM docs
            WHERE text LIKE ? OR question LIKE ?
            ORDER BY id DESC LIMIT 500
        """, (
            "%" + query + "%",
            "%" + query + "%"
        )).fetchall()

    else:
        rows = db.execute("""
            SELECT id,text,source
            FROM docs
            ORDER BY id DESC LIMIT 500
        """).fetchall()

    db.close()

    table = "".join(
        "<tr><td>" + str(row["id"]) + "</td>"
        "<td>" + html.escape(row["text"]) + "</td>"
        "<td>" + html.escape(row["source"]) + "</td></tr>"
        for row in rows
    )

    if not table:
        table = (
            '<tr><td colspan="3">'
            "Tidak ada data ditemukan."
            "</td></tr>"
        )

    return f"""<!doctype html>
<html lang="id">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Gemind Knowledge</title>
<style>
*{{box-sizing:border-box}}
body{{margin:0;background:#0b1220;color:#e5e7eb;font:15px system-ui}}
main{{max-width:1050px;margin:auto;padding:22px}}
h1{{margin:0}}
.muted{{color:#9ca3af}}
.stat,form,.table{{
background:#111c2e;border:1px solid #29384e;
border-radius:12px;padding:14px
}}
.stats{{margin:18px 0}}
input,textarea,button{{
font:inherit;padding:11px;border-radius:8px;
border:1px solid #3b4c65;background:#0b1220;color:white
}}
input{{flex:1;min-width:0}}
textarea{{width:100%;min-height:90px;margin:8px 0}}
button{{background:#2563eb;border:0;cursor:pointer}}
.notice{{background:#123326;border:1px solid #23734a;padding:12px;border-radius:8px}}
input[type=file]{{width:100%;margin:8px 0}}
.search{{display:flex;gap:8px;margin:12px 0}}
.table{{padding:0;overflow:auto}}
table{{border-collapse:collapse;width:100%;min-width:600px}}
td,th{{text-align:left;padding:12px;border-bottom:1px solid #29384e;vertical-align:top}}
th{{background:#17243a;position:sticky;top:0}}
td:first-child{{color:#93c5fd;width:55px}}
</style>
<main>
<h1>Gemind Knowledge Base</h1>
<p class="muted">Database lokal · dashboard port 5000</p>
{('<p class="notice">' + html.escape(notice) + '</p>') if notice else ""}

<div class="stats">
<div class="stat">
<b>{total}</b>
<span class="muted">Dokumen pengetahuan</span>
</div>
</div>

<form method="post" action="/add">
<b>Tambah pengetahuan</b>
<textarea name="text"
placeholder="Tulis satu paragraf pengetahuan..."
required></textarea>
<button>Simpan</button>
</form>

<form method="get" action="/export-xlsx">
<b>Export pengetahuan</b>
<p class="muted">Unduh dokumen pengetahuan dalam format Excel (.xlsx).</p>
<button type="submit">Export XLSX</button>
</form>

<form method="get" action="/export-db">
<b>Backup database lengkap</b>
<p class="muted">Unduh seluruh database SQLite, termasuk dokumen, relasi, embedding, data belajar, dan data Wikipedia.</p>
<button type="submit">Export database penuh (.db)</button>
</form>

<form method="post" action="/import-xlsx"
enctype="multipart/form-data">
<b>Import pengetahuan dari XLSX</b>
<p class="muted">Kolom: text, atau question dan answer. Bahasa Indonesia juga didukung.</p>
<input type="file" name="xlsx" accept=".xlsx" required>
<button type="submit">Import XLSX</button>
</form>

<form class="search" method="get">
<input name="q" value="{html.escape(query, quote=True)}"
placeholder="Cari pengetahuan">
<button>Cari</button>
</form>

<div class="table">
<table>
<thead>
<tr><th>ID</th><th>Pengetahuan</th><th>Sumber</th></tr>
</thead>
<tbody>{table}</tbody>
</table>
</div>
</main>
</html>"""



# =========================================================
# SQLITE BACKUP
# =========================================================

def create_database_backup(prefix="gemind"):
    os.makedirs(BACKUP_DIR, exist_ok=True)

    stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    path = os.path.join(
        BACKUP_DIR,
        prefix + "-" + stamp + ".db"
    )

    src = sqlite3.connect(DB)
    dst = sqlite3.connect(path)

    try:
        src.backup(dst)
        dst.commit()

        result = dst.execute(
            "PRAGMA integrity_check"
        ).fetchone()[0]

        if result != "ok":
            raise RuntimeError(
                "Backup database tidak lolos integrity_check: "
                + str(result)
            )
    except Exception:
        dst.close()
        src.close()

        if os.path.exists(path):
            os.remove(path)
        raise

    dst.close()
    src.close()

    return path


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send_page(self, body, status=200):
        data = body.encode("utf-8")

        self.send_response(status)
        self.send_header(
            "Content-Type",
            "text/html; charset=utf-8"
        )
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)

        if parsed.path == "/export-db":
            try:
                path = create_database_backup("gemind-export")

                with open(path, "rb") as f:
                    data = f.read()

                self.send_response(200)
                self.send_header(
                    "Content-Type",
                    "application/vnd.sqlite3"
                )
                self.send_header(
                    "Content-Disposition",
                    'attachment; filename="' +
                    os.path.basename(path) + '"'
                )
                self.send_header(
                    "Content-Length",
                    str(len(data))
                )
                self.end_headers()
                self.wfile.write(data)
                return

            except Exception as exc:
                self.send_page(
                    dashboard_html(
                        notice="Export database gagal: " + str(exc)
                    ),
                    500
                )
                return

        if parsed.path == "/export-xlsx":
            try:
                from openpyxl import Workbook
                from openpyxl.styles import Font, PatternFill, Alignment, Border, Side

                db = connect()
                rows = db.execute("""
                    SELECT id,text,question,answer,source,created
                    FROM docs
                    ORDER BY id ASC
                """).fetchall()
                db.close()

                workbook = Workbook()
                sheet = workbook.active
                sheet.title = "Gemind Knowledge"

                headers = [
                    "id", "text", "question",
                    "answer", "source", "created"
                ]
                widths = [10, 60, 45, 60, 28, 22]

                sheet.append(headers)

                header_fill = PatternFill(
                    fill_type="solid",
                    fgColor="243B53"
                )
                header_font = Font(
                    bold=True,
                    color="FFFFFF",
                    size=11
                )
                thin = Side(style="thin", color="D9E2EC")

                for col, width in enumerate(widths, 1):
                    letter = sheet.cell(1, col).column_letter
                    sheet.column_dimensions[letter].width = width

                    cell = sheet.cell(1, col)
                    cell.fill = header_fill
                    cell.font = header_font
                    cell.alignment = Alignment(
                        horizontal="center",
                        vertical="center",
                        wrap_text=True
                    )
                    cell.border = Border(bottom=thin)

                sheet.row_dimensions[1].height = 30

                for row_number, row in enumerate(rows, 2):
                    values = [
                        row["id"],
                        row["text"] or "",
                        row["question"] or "",
                        row["answer"] or "",
                        row["source"] or "",
                        row["created"] or ""
                    ]
                    sheet.append(values)

                    max_lines = 1

                    for col, (value, width) in enumerate(
                        zip(values, widths), 1
                    ):
                        cell = sheet.cell(row_number, col)
                        cell.alignment = Alignment(
                            vertical="top",
                            wrap_text=True
                        )
                        cell.border = Border(bottom=thin)

                        if col == 1:
                            cell.alignment = Alignment(
                                horizontal="center",
                                vertical="top"
                            )

                        text = str(value)
                        lines = text.splitlines() or [""]
                        estimated = sum(
                            max(1, (len(line) + width - 3) // (width - 2))
                            for line in lines
                        )
                        max_lines = max(max_lines, estimated)

                    sheet.row_dimensions[row_number].height = min(
                        409, max(24, max_lines * 15 + 6)
                    )

                sheet.freeze_panes = "B2"
                sheet.auto_filter.ref = sheet.dimensions
                sheet.sheet_view.showGridLines = True

                sheet.sheet_properties.pageSetUpPr.fitToPage = True
                sheet.page_setup.fitToWidth = 1
                sheet.page_setup.fitToHeight = 0
                sheet.page_setup.orientation = "landscape"

                output = io.BytesIO()
                workbook.save(output)
                data = output.getvalue()

                self.send_response(200)
                self.send_header(
                    "Content-Type",
                    "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
                )
                self.send_header(
                    "Content-Disposition",
                    'attachment; filename="gemind-knowledge.xlsx"'
                )
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return

            except Exception as exc:
                self.send_page(
                    dashboard_html(
                        notice="Export XLSX gagal: " + str(exc)
                    ),
                    500
                )
                return

        params = urllib.parse.parse_qs(
            urllib.parse.urlparse(self.path).query
        )

        query = params.get("q", [""])[0]
        notice = params.get("notice", [""])[0]

        self.send_page(dashboard_html(query, notice))



    def do_POST(self):
        parsed = urllib.parse.urlparse(self.path)
        route = parsed.path

        if route == "/import-xlsx":
            max_size = 10 * 1024 * 1024
            length = int(self.headers.get("Content-Length", "0"))

            if length <= 0 or length > max_size:
                self.send_page(
                    dashboard_html(
                        notice="Upload ditolak: ukuran kosong atau melebihi 10 MB."
                    ),
                    413
                )
                return

            content_type = self.headers.get("Content-Type", "")
            if "multipart/form-data" not in content_type.lower():
                self.send_page(
                    dashboard_html(notice="Format upload tidak valid."),
                    400
                )
                return

            body = self.rfile.read(length)
            message = BytesParser(
                policy=email_policy_default
            ).parsebytes(
                (
                    "Content-Type: " + content_type + "\r\n"
                    "MIME-Version: 1.0\r\n\r\n"
                ).encode("utf-8") + body
            )

            payload = None
            filename = "import.xlsx"

            for part in message.iter_parts():
                field_name = part.get_param(
                    "name",
                    header="content-disposition"
                )

                if field_name == "xlsx":
                    payload = part.get_payload(decode=True)
                    filename = os.path.basename(
                        part.get_filename() or filename
                    )
                    break

            if not payload or not filename.lower().endswith(".xlsx"):
                self.send_page(
                    dashboard_html(
                        notice="File XLSX tidak ditemukan atau format salah."
                    ),
                    400
                )
                return

            workbook = None

            try:
                from openpyxl import load_workbook

                workbook = load_workbook(
                    io.BytesIO(payload),
                    read_only=True,
                    data_only=True
                )

                sheet = workbook.active
                rows = sheet.iter_rows(values_only=True)
                headers = next(rows, None)

                if not headers:
                    raise ValueError("Sheet kosong.")

                def normalize_header(value):
                    value = str(value or "").strip().lower()
                    return re.sub(r"[\s_-]+", "", value)

                header_map = {
                    normalize_header(value): index
                    for index, value in enumerate(headers)
                    if value is not None
                }

                text_keys = (
                    "text", "context", "content",
                    "pengetahuan", "materi"
                )
                question_keys = ("question", "pertanyaan")
                answer_keys = ("answer", "jawaban")

                has_text = any(
                    key in header_map for key in text_keys
                )
                has_qa = (
                    any(key in header_map for key in question_keys)
                    and any(key in header_map for key in answer_keys)
                )

                if not has_text and not has_qa:
                    raise ValueError(
                        "Header tidak dikenali. Gunakan text atau "
                        "question dan answer."
                    )

                def get_cell(row, keys):
                    for key in keys:
                        index = header_map.get(key)

                        if index is not None and index < len(row):
                            value = row[index]

                            if value is not None:
                                result = str(value).strip()
                                if result:
                                    return result
                    return ""

                prepared = []
                skipped = 0

                for row in rows:
                    if not row:
                        skipped += 1
                        continue

                    q = get_cell(row, question_keys)
                    a = get_cell(row, answer_keys)
                    text_value = get_cell(row, text_keys)

                    if text_value or (q and a):
                        content = text_value or (q + ". " + a)
                        content = re.sub(
                            r"\s+", " ", content
                        ).strip()
                        q = str(q).strip()
                        a = str(a).strip()

                        if content:
                            prepared.append((content, q, a))
                        else:
                            skipped += 1
                    else:
                        skipped += 1

                    if len(prepared) > 50000:
                        raise ValueError(
                            "Maksimal 50.000 baris per impor."
                        )

                workbook.close()
                workbook = None

                if not prepared:
                    notice = (
                        "Tidak ada baris valid. "
                        + str(skipped)
                        + " baris dilewati."
                    )
                    self.send_response(303)
                    self.send_header(
                        "Location",
                        "/?notice=" + urllib.parse.quote(notice)
                    )
                    self.end_headers()
                    return

                # Backup database sebelum transaksi impor.
                backup_path = create_database_backup(
                    "gemind-before-xlsx-import"
                )

                imported = 0
                db = sqlite3.connect(DB)

                try:
                    db.execute("BEGIN IMMEDIATE")

                    for content, q, a in prepared:
                        key = digest(content, q, a)

                        cur = db.execute("""
                            INSERT OR IGNORE INTO docs
                            (text,question,answer,source,digest,created)
                            VALUES(?,?,?,?,?,?)
                        """, (
                            content,
                            q,
                            a,
                            "xlsx:" + filename,
                            key,
                            dt.datetime.now().isoformat(
                                timespec="seconds"
                            )
                        ))

                        if not cur.rowcount:
                            skipped += 1
                            continue

                        doc_id = cur.lastrowid

                        extract_edges(db, doc_id, content)

                        match = re.search(
                            r"ibu\s*kota\s+(?:dari\s+)?(.+)",
                            q,
                            re.I
                        )

                        if match and a:
                            db.execute("""
                                INSERT OR IGNORE INTO edges
                                (subject,relation,object,doc_id)
                                VALUES(?,?,?,?)
                            """, (
                                match.group(1).strip().lower(),
                                "ibu_kota",
                                a,
                                doc_id
                            ))

                        imported += 1

                    db.commit()

                except Exception:
                    db.rollback()
                    raise

                finally:
                    db.close()

                # Training dijalankan setelah transaksi selesai.
                training_status = ""

                if imported:
                    try:
                        training()
                        training_status = " Training berhasil."
                    except Exception as train_error:
                        training_status = (
                            " Data sudah tersimpan, tetapi training "
                            "belum selesai: " + str(train_error)
                        )

                notice = (
                    "Import XLSX selesai: "
                    + str(imported)
                    + " dokumen masuk, "
                    + str(skipped)
                    + " baris dilewati. Backup: "
                    + os.path.basename(backup_path)
                    + "."
                    + training_status
                )

                self.send_response(303)
                self.send_header(
                    "Location",
                    "/?notice=" + urllib.parse.quote(notice)
                )
                self.end_headers()
                return

            except Exception as exc:
                if workbook is not None:
                    try:
                        workbook.close()
                    except Exception:
                        pass

                self.send_page(
                    dashboard_html(
                        notice="Import XLSX gagal: " + str(exc)
                    ),
                    400
                )
                return


        if route == "/add":
            length = int(self.headers.get("Content-Length", "0"))

            if length <= 0 or length > 1_000_000:
                self.send_page(
                    dashboard_html(notice="Data kosong atau terlalu besar."),
                    400
                )
                return

            form = urllib.parse.parse_qs(
                self.rfile.read(length).decode("utf-8", "replace")
            )

            text_value = form.get("text", [""])[0]

            if add_document(text_value, source="dashboard"):
                self.send_response(303)
                self.send_header("Location", "/")
                self.end_headers()
            else:
                self.send_page(
                    dashboard_html(notice="Data kosong atau sudah ada."),
                    400
                )
            return

        self.send_page(
            dashboard_html(notice="Alamat permintaan tidak dikenal."),
            404
        )


# =========================================================
# TRAINING / INCREMENTAL LEARNING
# =========================================================

def training():
    added = import_legacy()
    added += learn_folder()
    db = connect()

    pending = db.execute("""
        SELECT d.id,d.text,d.question,d.answer
        FROM docs d
        LEFT JOIN trained_docs t ON t.doc_id=d.id
        WHERE t.doc_id IS NULL
    """).fetchall()

    pairs = train_embeddings([
        row["text"] + " "
        + row["question"] + " "
        + row["answer"]
        for row in pending
    ])

    db.executemany(
        "INSERT OR IGNORE INTO trained_docs(doc_id) VALUES(?)",
        [(row["id"],) for row in pending]
    )

    db.commit()

    stats = {
        "documents": db.execute(
            "SELECT COUNT(*) n FROM docs"
        ).fetchone()["n"],

        "edges": db.execute(
            "SELECT COUNT(*) n FROM edges"
        ).fetchone()["n"],

        "embedding_tokens": db.execute(
            "SELECT COUNT(*) n FROM embeddings"
        ).fetchone()["n"],

        "embedding_pairs_last_run": pairs,
        "updated": dt.datetime.now().isoformat(timespec="seconds")
    }

    db.close()

    with open(MODEL, "w", encoding="utf-8") as f:
        json.dump(stats, f, ensure_ascii=False, indent=2)

    print(
        f"Training selesai. Dokumen baru: {added}; "
        f"total: {stats['documents']}; "
        f"embedding: {stats['embedding_tokens']} token; "
        f"pasangan latihan: {pairs}."
    )




# =========================================================
# OPTIONAL NATIVE NEURAL TRAINING
# Terpisah dari Knowledge training.
# =========================================================

def neural_training(steps=500, learning_rate=0.01, max_bytes=65536):
    from system import gemind_native as native

    if not native.AVAILABLE:
        raise RuntimeError(
            "Native neural library tidak tersedia: "
            + str(native.LOAD_ERROR)
        )

    steps = int(steps)
    max_bytes = int(max_bytes)
    learning_rate = float(learning_rate)

    if steps <= 0 or steps > 100000:
        raise ValueError("steps harus antara 1 dan 100000")

    if max_bytes < 9 or max_bytes > 1048576:
        raise ValueError("max_bytes harus antara 9 dan 1048576")

    if not 0 < learning_rate <= 1:
        raise ValueError("learning_rate harus lebih dari 0 dan maksimal 1")

    db = connect()
    try:
        rows = db.execute("""
            SELECT text, question, answer
            FROM docs
            ORDER BY id ASC
        """).fetchall()
    finally:
        db.close()

    dataset = bytearray()

    for row in rows:
        text = " ".join((
            row["text"] or "",
            row["question"] or "",
            row["answer"] or ""
        )).strip()

        if not text:
            continue

        chunk = (text + "\\n").encode("utf-8")
        remaining = max_bytes - len(dataset)

        if remaining <= 0:
            break

        dataset.extend(chunk[:remaining])

    if len(dataset) < 9:
        raise RuntimeError(
            "Data Knowledge terlalu sedikit untuk neural training."
        )

    weights = os.path.join(BASE, "config", "gemind_weights.bin")
    temporary = weights + ".tmp"

    if os.path.isfile(weights):
        if not native.load(weights):
            raise RuntimeError(
                "Bobot neural ditemukan tetapi gagal dimuat. "
                "File lama tidak ditimpa."
            )
    else:
        if not native.initialize():
            raise RuntimeError("Inisialisasi neural gagal.")

    loss = native.train(
        bytes(dataset),
        steps=steps,
        learning_rate=learning_rate
    )

    if not native.save(temporary):
        raise RuntimeError("Gagal menyimpan bobot neural sementara.")

    os.replace(temporary, weights)

    result = {
        "status": "success",
        "steps": steps,
        "learning_rate": learning_rate,
        "dataset_bytes": len(dataset),
        "loss": loss,
        "weights": weights
    }

    print(
        "Neural training selesai. "
        f"Langkah: {steps}; "
        f"data: {len(dataset)} byte; "
        f"loss: {loss:.6f}"
    )

    return result


# =========================================================
# GEMIND WEB BACKEND
# =========================================================

WEB_ROOT = os.path.join(
    os.path.dirname(os.path.abspath(__file__)),
    "web"
)


def web_json(handler, data, status=200):
    body = json.dumps(data, ensure_ascii=False).encode("utf-8")
    handler.send_response(status)
    handler.send_header("Content-Type", "application/json; charset=utf-8")
    handler.send_header("Content-Length", str(len(body)))
    handler.send_header("Cache-Control", "no-store")
    handler.end_headers()
    handler.wfile.write(body)


def web_static(handler, folder):
    route = urllib.parse.urlparse(handler.path).path
    name = route.strip("/") or "index.html"

    if name not in ("index.html", "style.css", "app.js"):
        handler.send_error(404)
        return

    path = os.path.join(folder, name)

    if not os.path.isfile(path):
        handler.send_error(404, "File UI belum tersedia: " + name)
        return

    mime = {
        ".html": "text/html; charset=utf-8",
        ".css": "text/css; charset=utf-8",
        ".js": "application/javascript; charset=utf-8"
    }.get(os.path.splitext(name)[1], "application/octet-stream")

    with open(path, "rb") as file:
        body = file.read()

    handler.send_response(200)
    handler.send_header("Content-Type", mime)
    handler.send_header("Content-Length", str(len(body)))
    handler.send_header("Cache-Control", "no-cache")
    handler.end_headers()
    handler.wfile.write(body)


def web_count_table(db, table):
    exists = db.execute(
        "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?",
        (table,)
    ).fetchone()

    if not exists:
        return 0

    return db.execute(
        'SELECT COUNT(*) FROM "' + table + '"'
    ).fetchone()[0]


def web_stats():
    db = connect()
    try:
        return {
            "documents": web_count_table(db, "docs"),
            "relations": web_count_table(db, "edges"),
            "embeddings": web_count_table(db, "embeddings"),
            "database": os.path.basename(DB),
            "database_bytes": os.path.getsize(DB) if os.path.isfile(DB) else 0
        }
    finally:
        db.close()


def web_documents(query=""):
    db = connect()
    try:
        if query:
            pattern = "%" + query[:200] + "%"
            rows = db.execute("""
                SELECT id, text, source
                FROM docs
                WHERE text LIKE ? OR source LIKE ?
                ORDER BY id DESC LIMIT 200
            """, (pattern, pattern)).fetchall()
        else:
            rows = db.execute("""
                SELECT id, text, source
                FROM docs
                ORDER BY id DESC LIMIT 200
            """).fetchall()

        return [
            {"id": row[0], "text": row[1], "source": row[2]}
            for row in rows
        ]
    finally:
        db.close()


def web_restore_database(handler):
    try:
        length = int(handler.headers.get("Content-Length", "0"))
    except ValueError:
        web_json(handler, {"error": "Ukuran file tidak valid."}, 400)
        return

    limit = 32 * 1024 * 1024

    if length <= 0 or length > limit:
        web_json(handler, {"error": "Batas file restore adalah 32 MB."}, 413)
        return

    content_type = handler.headers.get("Content-Type", "")
    if "application/octet-stream" not in content_type:
        web_json(handler, {"error": "Format upload tidak valid."}, 415)
        return

    os.makedirs(BACKUP_DIR, exist_ok=True)

    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    temporary = os.path.join(BACKUP_DIR, "restore_" + stamp + ".tmp")
    backup_path = None

    try:
        remaining = length
        with open(temporary, "wb") as file:
            while remaining:
                chunk = handler.rfile.read(min(65536, remaining))
                if not chunk:
                    raise ValueError("Upload terputus.")
                file.write(chunk)
                remaining -= len(chunk)
            file.flush()
            os.fsync(file.fileno())

        check_db = sqlite3.connect(temporary)
        try:
            result = check_db.execute("PRAGMA integrity_check").fetchone()
            if not result or result[0] != "ok":
                raise ValueError("Database rusak atau tidak valid.")

            tables = {
                row[0] for row in check_db.execute(
                    "SELECT name FROM sqlite_master WHERE type='table'"
                )
            }
            if "docs" not in tables:
                raise ValueError("Database tidak memiliki tabel docs.")

            columns = {
                row[1] for row in check_db.execute(
                    "PRAGMA table_info(docs)"
                )
            }
            if not {"id", "text", "source"}.issubset(columns):
                raise ValueError("Struktur tabel docs tidak cocok.")
        finally:
            check_db.close()

        if os.path.isfile(DB):
            backup_path = create_database_backup("before-restore")

        source_db = sqlite3.connect(temporary)
        target_db = sqlite3.connect(DB)
        try:
            source_db.backup(target_db)
            target_db.commit()

            result = target_db.execute(
                "PRAGMA integrity_check"
            ).fetchone()

            if not result or result[0] != "ok":
                raise RuntimeError("Pemeriksaan database hasil restore gagal.")
        finally:
            target_db.close()
            source_db.close()

        global _SEARCH_CACHE
        with _SEARCH_CACHE_LOCK:
            _SEARCH_CACHE = None

        cache_path = os.path.join(BASE, "cache", "search_index.pkl")
        try:
            if os.path.isfile(cache_path):
                os.remove(cache_path)
        except OSError:
            pass

        os.remove(temporary)

        web_json(handler, {
            "success": True,
            "message": "Database berhasil dipulihkan.",
            "backup": os.path.basename(backup_path)
                if backup_path else None
        })

    except Exception as exc:
        try:
            if os.path.isfile(temporary):
                os.remove(temporary)
        except OSError:
            pass

        web_json(handler, {"error": str(exc)}, 400)


class GemindDataHandler(Handler):
    def do_GET(self):
        route = urllib.parse.urlparse(self.path).path

        if route in ("/", "/index.html", "/style.css", "/app.js"):
            web_static(self, os.path.join(WEB_ROOT, "data"))
            return

        if route == "/api/stats":
            try:
                web_json(self, web_stats())
            except Exception as exc:
                web_json(self, {"error": str(exc)}, 500)
            return

        if route == "/api/docs":
            query = urllib.parse.parse_qs(
                urllib.parse.urlparse(self.path).query
            ).get("q", [""])[0]
            try:
                web_json(self, {"documents": web_documents(query)})
            except Exception as exc:
                web_json(self, {"error": str(exc)}, 500)
            return

        super().do_GET()

    def do_POST(self):
        route = urllib.parse.urlparse(self.path).path

        if route == "/api/add":
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if length <= 0 or length > 1024 * 1024:
                    web_json(self, {"error": "Ukuran data tidak valid."}, 413)
                    return

                payload = json.loads(
                    self.rfile.read(length).decode("utf-8")
                )

                text_value = str(payload.get("text", "")).strip()
                question = str(payload.get("question", "")).strip()
                answer_value = str(payload.get("answer", "")).strip()

                if not text_value and not answer_value:
                    web_json(self, {"error": "Data masih kosong."}, 400)
                    return

                added = add_document(
                    text_value,
                    question,
                    answer_value,
                    "dashboard",
                    train=True
                )

                web_json(self, {
                    "success": bool(added),
                    "message": (
                        "Data berhasil ditambahkan."
                        if added else "Data sudah tersedia."
                    )
                })
            except Exception as exc:
                web_json(self, {"error": str(exc)}, 400)
            return

        if route == "/api/restore-db":
            web_restore_database(self)
            return

        super().do_POST()


class GemindChatHandler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        route = parsed.path

        if route in ("/", "/index.html", "/style.css", "/app.js"):
            web_static(self, os.path.join(WEB_ROOT, "chat"))
            return

        try:
            params = urllib.parse.parse_qs(parsed.query)

            if route == "/api/chats":
                keyword = params.get("search", [""])[0].strip()
                chats = (
                    chat_store.search_chats(keyword, "web")
                    if keyword else chat_store.list_chats("web")
                )
                web_json(self, {
                    "chats": chats,
                    "active_chat_id": chat_store.get_active("web")
                })
                return

            if route == "/api/chat":
                chat_id = params.get("id", [""])[0]
                if not chat_id:
                    web_json(self, {"error": "ID chat tidak diberikan."}, 400)
                    return

                messages = chat_store.get_messages(chat_id, "web")
                web_json(self, {
                    "chat_id": chat_id,
                    "messages": messages
                })
                return

            self.send_error(404)

        except Exception as exc:
            web_json(self, {"error": str(exc)}, 500)

    def do_POST(self):
        route = urllib.parse.urlparse(self.path).path

        try:
            length = int(self.headers.get("Content-Length", "0"))
            if length <= 0 or length > 64 * 1024:
                web_json(self, {"error": "Ukuran pesan tidak valid."}, 413)
                return

            payload = json.loads(
                self.rfile.read(length).decode("utf-8")
            )

            if route == "/api/chats":
                title = payload.get("title", "Chat baru")
                chat_id = chat_store.create_chat(title, "web")
                web_json(self, {
                    "chat_id": chat_id,
                    "title": title
                })
                return

            if route == "/api/chats/delete":
                chat_id = str(payload.get("chat_id", ""))
                if payload.get("confirm") is not True:
                    web_json(self, {"error": "Konfirmasi penghapusan diperlukan."}, 400)
                    return

                deleted = chat_store.delete_chat(chat_id, "web")
                web_json(self, {"deleted": deleted})
                return

            if route == "/api/chat/regenerate":
                chat_id = str(payload.get("chat_id") or "").strip()
                if not chat_id:
                    raise ValueError("ID percakapan tidak diberikan.")

                messages = chat_store.get_messages(chat_id, "web")
                user_messages = [
                    item["content"].strip()
                    for item in messages
                    if item["role"] == "user"
                    and isinstance(item["content"], str)
                    and item["content"].strip()
                ]
                if not user_messages:
                    raise ValueError("Pertanyaan terakhir tidak ditemukan.")

                query = user_messages[-1]
                context = chat_store.get_turn_context(
                    chat_id,
                    limit=7,
                    exclude_last_user=True
                )

                registry = ToolRegistry()
                load_plugins(registry)
                result = str(answer(query, context, registry) or "Belum ada jawaban.")

                sources = []
                match = re.search(
                    r"\\n\\s*Sumber lokal:\\s*(.*)$",
                    result,
                    re.I | re.S
                )
                if match:
                    raw_sources = match.group(1)
                    result = result[:match.start()].strip()
                    for item in raw_sources.split(","):
                        item = item.strip().strip("`'").strip('"')
                        item = item.replace(chr(92), "/")
                        filename = item.rsplit("/", 1)[-1]
                        if filename and filename not in sources:
                            sources.append(filename)

                if not chat_store.replace_last_assistant(chat_id, result, "web"):
                    raise ValueError("Jawaban terakhir tidak dapat diperbarui.")

                web_json(self, {
                    "answer": result,
                    "sources": sources,
                    "chat_id": chat_id
                })
                return

            if route != "/api/chat":
                self.send_error(404)
                return

            messages = payload.get("messages", [])
            if not isinstance(messages, list):
                raise ValueError("Riwayat chat tidak valid.")

            user_messages = [
                item.get("content", "").strip()
                for item in messages
                if isinstance(item, dict)
                and item.get("role") == "user"
                and isinstance(item.get("content"), str)
            ]

            if not user_messages or not user_messages[-1]:
                raise ValueError("Pesan kosong.")

            query = user_messages[-1]
            chat_id = str(payload.get("chat_id") or "").strip()

            if chat_id:
                if not chat_store.set_active(chat_id, "web"):
                    raise ValueError("Percakapan tidak ditemukan.")
            else:
                chat_id = chat_store.create_chat("Chat baru", "web")

            context = chat_store.get_turn_context(
                chat_id,
                limit=6
            )

            # Simpan pesan sebelum memproses jawaban.
            chat_store.add_message(chat_id, "user", query)

            registry = ToolRegistry()
            load_plugins(registry)

            result = str(answer(
                query,
                context,
                registry
            ) or "Belum ada jawaban.")

            sources = []
            match = re.search(
                r"\n\s*Sumber lokal:\s*(.*)$",
                result,
                re.I | re.S
            )

            if match:
                raw_sources = match.group(1)
                result = result[:match.start()].strip()

                for item in raw_sources.split(","):
                    item = item.strip().strip("`'\"").replace("\\", "/")
                    filename = item.rsplit("/", 1)[-1]
                    if filename and filename not in sources:
                        sources.append(filename)

            chat_store.add_message(chat_id, "assistant", result)

            web_json(self, {
                "answer": result,
                "sources": sources,
                "chat_id": chat_id
            })

        except Exception as exc:
            web_json(
                self,
                {"error": "Gemind gagal memproses pesan: " + str(exc)},
                500
            )

def run_web_chat():
    server = ThreadingHTTPServer(
        ("0.0.0.0", WEB_PORT),
        GemindChatHandler
    )
    print("Gemind Web Chat aktif pada port", WEB_PORT)
    print("Buka: http://127.0.0.1:" + str(WEB_PORT))
    print("Jaringan lokal: http://IP-HP:" + str(WEB_PORT))

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()



def run_dashboard():
    training()

    server = ThreadingHTTPServer(
        ("0.0.0.0", DATA_PORT),
        GemindDataHandler
    )

    print("Gemind Data Dashboard aktif pada port", DATA_PORT)
    print("Buka: http://127.0.0.1:" + str(DATA_PORT))
    print("Jaringan lokal: http://IP-HP:" + str(DATA_PORT))

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()

def cli():
    import_legacy()

    registry = ToolRegistry()
    load_plugins(registry)

    context = []

    print(
        "Gemind siap. /ajar teks atau /ajar pertanyaan = jawaban | /q keluar"
    )

    while True:
        try:
            query = input("Kamu> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            break

        if not query:
            continue

        if query == "/q":
            break

        lower = query.lower()

        if lower.startswith("plugin"):
            result = plugin_command(query, registry)
            if result is not None:
                print("Gemind>", result)
                continue

        if query.startswith("/ajar"):
            value = query[5:].strip()
            left, sep, right = value.partition("=")

            if sep and left.strip() and right.strip():
                add_document(
                    left.strip() + ". " + right.strip(),
                    left.strip(),
                    right.strip(),
                    "manual"
                )
                with open(DATA, "a", encoding="utf-8") as f:
                    f.write(
                        "\\n" + left.strip()
                        + " = " + right.strip() + "\\n"
                    )
            elif value:
                add_document(value, source="manual")
            else:
                print("Format: /ajar kalimat atau /ajar pertanyaan = jawaban")
                continue

            print("Gemind> Pengetahuan tersimpan.")
            continue

        try:
            result = str(answer(query, context, registry) or "Belum ada jawaban.")
        except Exception as exc:
            result = "Gemind gagal memproses pesan: " + str(exc)

        print("Gemind>", result)


def wiki_sync():
    """
    Memeriksa seluruh halaman yang terdaftar di wiki_pages.
    Mengambil revisi terbaru berdasarkan pageid.
    """

    db = connect()

    try:
        manifest = db.execute("""
            SELECT pageid,title,doc_id,revid
            FROM wiki_pages
            ORDER BY pageid
        """).fetchall()
    finally:
        db.close()

    if not manifest:
        print("Manifest Wikipedia kosong. Tidak ada yang disinkronkan.")
        return {
            "checked": 0,
            "updated": 0,
            "unchanged": 0,
            "missing": 0,
            "skipped": 0
        }

    # Ambil semua halaman dari API sebelum transaksi database.
    fetched = {}

    pageids = [str(int(row["pageid"])) for row in manifest]

    for offset in range(0, len(pageids), 50):
        batch = pageids[offset:offset + 50]

        params = {
            "action": "query",
            "pageids": "|".join(batch),
            "prop": "extracts|info|revisions",
            "exintro": "1",
            "explaintext": "1",
            "inprop": "url",
            "rvprop": "ids",
            "format": "json",
            "formatversion": "2"
        }

        url = (
            "https://id.wikipedia.org/w/api.php?"
            + urllib.parse.urlencode(params)
        )

        request = urllib.request.Request(
            url,
            headers={
                "User-Agent": "GemindLocal/0.1 (local knowledge sync)"
            }
        )

        with urllib.request.urlopen(request, timeout=30) as response:
            payload = json.loads(
                response.read(4 * 1024 * 1024).decode("utf-8")
            )

        if payload.get("error"):
            error = payload["error"]
            raise RuntimeError(
                str(error.get("code", "unknown"))
                + ": "
                + str(error.get("info", "Wikipedia API error"))
            )

        pages = payload.get("query", {}).get("pages")

        if not isinstance(pages, list):
            raise RuntimeError("Respons daftar halaman tidak valid.")

        for page in pages:
            try:
                pid = int(page.get("pageid"))
            except (TypeError, ValueError):
                continue

            fetched[pid] = page

    stats = {
        "checked": len(manifest),
        "updated": 0,
        "unchanged": 0,
        "missing": 0,
        "skipped": 0
    }

    now = dt.datetime.now().isoformat(timespec="seconds")
    db = connect()

    try:
        for item in manifest:
            pageid = int(item["pageid"])
            doc_id = int(item["doc_id"])
            page = fetched.get(pageid)

            if not page or page.get("missing"):
                stats["missing"] += 1
                continue

            title = str(page.get("title") or "").strip()
            extract = str(page.get("extract") or "").strip()

            revisions = page.get("revisions") or []
            try:
                revid = int(revisions[0]["revid"])
            except (IndexError, KeyError, TypeError, ValueError):
                stats["skipped"] += 1
                continue

            if not title or not extract:
                stats["skipped"] += 1
                continue

            # Jika revisi sama, tidak perlu memproses konten.
            old_revid = item["revid"]

            if old_revid is not None and int(old_revid) == revid:
                db.execute("""
                    UPDATE wiki_pages
                    SET title=?,url=?,updated=?
                    WHERE pageid=?
                """, (
                    title,
                    page.get("fullurl"),
                    now,
                    pageid
                ))
                stats["unchanged"] += 1
                continue

            text = re.sub(
                r"\s+", " ", title + ". " + extract
            ).strip()

            new_digest = digest(text, "", "")

            doc = db.execute("""
                SELECT id,text,question,answer,digest,source
                FROM docs
                WHERE id=?
            """, (doc_id,)).fetchone()

            if not doc or doc["source"] != "wikipedia-id":
                stats["skipped"] += 1
                continue

            changed = (
                doc["digest"] != new_digest
                or doc["text"] != text
                or doc["question"] != ""
                or doc["answer"] != ""
            )

            if changed:
                collision = db.execute("""
                    SELECT id
                    FROM docs
                    WHERE digest=? AND id<>?
                """, (new_digest, doc_id)).fetchone()

                if collision:
                    raise RuntimeError(
                        f"Digest pageid {pageid} bertabrakan "
                        f"dengan dokumen {collision['id']}."
                    )

                db.execute("""
                    UPDATE docs
                    SET text=?,question='',answer='',digest=?
                    WHERE id=?
                """, (text, new_digest, doc_id))

                db.execute(
                    "DELETE FROM edges WHERE doc_id=?",
                    (doc_id,)
                )

                extract_edges(db, doc_id, text)

                db.execute(
                    "DELETE FROM trained_docs WHERE doc_id=?",
                    (doc_id,)
                )

                stats["updated"] += 1
            else:
                stats["unchanged"] += 1

            db.execute("""
                UPDATE wiki_pages
                SET title=?,revid=?,url=?,updated=?
                WHERE pageid=?
            """, (
                title,
                revid,
                page.get("fullurl"),
                now,
                pageid
            ))

        db.commit()

    except Exception:
        db.rollback()
        raise
    finally:
        db.close()

    print(
        "Wikipedia full sync: "
        f"{stats['checked']} diperiksa, "
        f"{stats['updated']} konten berubah, "
        f"{stats['unchanged']} tetap, "
        f"{stats['missing']} tidak ditemukan, "
        f"{stats['skipped']} dilewati."
    )

    # Training hanya untuk dokumen yang berubah.
    if stats["updated"]:
        print("Menjalankan training untuk dokumen yang berubah...")
        training()
    else:
        print("Training dilewati: tidak ada konten berubah.")

    return stats


# =========================================================
# COMMANDS
# =========================================================

def main():
    args = sys.argv[1:]

    if not args:
        print(
            "Pakai --training | --cli | --data | --web "
            "| --learn | --wiki TOPIK | --wiki-sync | --ask PERTANYAAN"
        )
        return

    mode = args[0]

    if mode == "--scrap-list":
        from system.scraped_knowledge import get_scrapes

        items = get_scrapes()
        print("\\n========== DAFTAR HASIL SCRAPING ==========")

        if not items:
            print("Belum ada hasil scraping.")
        else:
            for index, item in enumerate(items, 1):
                status = (
                    "SUDAH DIIMPOR"
                    if item.get("imported")
                    else "BELUM DIIMPOR"
                )
                print(
                    f"{index}. {item.get('title', 'Tanpa judul')} "
                    f"[{status}]"
                )
                print("   ", item.get("url", ""))

    elif mode == "--scrap-import":
        from system.scraped_knowledge import choose_and_import
        choose_and_import()

    elif mode in ("--scrapping", "--scraping"):
        if len(args) < 2:
            print('Format: python ai.py --scrapping "https://alamat-website.com"')
            return

        from system.site_scraper import scrape

        url = " ".join(args[1:])

        try:
            result = scrape(url)
            print("Scraping berhasil.")
            print("Judul:", result["title"])
            print("URL:", result["url"])
            print("Jumlah karakter:", result["characters"])
            print("File teks:", result["text_path"])
            print("Metadata:", result["metadata_path"])
            print("\\n========== PRATINJAU KONTEN ==========\\n")
            print(result["preview"])
        except Exception as exc:
            print("Scraping gagal:", exc)

    elif mode in ("--training", "--train"):
        training()

    elif mode == "--cli":
        cli()

    elif mode == "--data":
        run_dashboard()
    elif mode == "--web":
        run_web_chat()

    elif mode == "--learn":
        import_legacy()
        count = learn_folder()
        training()
        print(f"Auto learning selesai: {count} dokumen baru.")

    elif mode == "--wiki-sync":
        print("Memeriksa seluruh manifest Wikipedia...")

        try:
            wiki_sync()
        except Exception as exc:
            print("Wikipedia sync gagal:", exc)

    elif mode == "--wiki" and len(args) >= 2:
        query = " ".join(args[1:])
        print("Mengambil ringkasan Wikipedia Indonesia...")

        try:
            result = wiki_import(query)

            # Training hanya jika ada dokumen baru atau konten berubah.
            if result["added"] or result["updated"]:
                training()
            else:
                print("Training dilewati: tidak ada konten baru/berubah.")

            print(
                "Wikipedia selesai: "
                f"{result['added']} baru, "
                f"{result['updated']} diperbarui, "
                f"{result['unchanged']} tetap."
            )

            # Otomatis sinkronisasi seluruh manifest Wikipedia.
            print("\\nMenjalankan sinkronisasi Wikipedia otomatis...")

            try:
                sync_result = wiki_sync()
                print("Sinkronisasi otomatis selesai:")
                print(
                    f"  Diperiksa: {sync_result['checked']}, "
                    f"Diperbarui: {sync_result['updated']}, "
                    f"Tetap: {sync_result['unchanged']}, "
                    f"Hilang: {sync_result['missing']}, "
                    f"Dilewati: {sync_result['skipped']}"
                )
            except Exception as sync_error:
                print("Sinkronisasi otomatis gagal:", sync_error)
                print("Hasil impor Wikipedia tetap tersimpan.")

        except Exception as exc:
            print("Wikipedia gagal:", exc)

    elif mode == "--ask" and len(args) >= 2:
        registry = ToolRegistry()
        load_plugins(registry)

        query = " ".join(args[1:])
        managed = plugin_command(query, registry)

        if managed is not None:
            print(managed)
        else:
            print(answer(query, [], registry))

    elif mode == "--stats":
        db = connect()

        for table in ("docs", "edges", "embeddings"):
            count = db.execute(
                f"SELECT COUNT(*) FROM {table}"
            ).fetchone()[0]

            print(table, count)

        db.close()

    else:
        print("Mode tidak dikenal.")


if __name__ == "__main__":
    main()
