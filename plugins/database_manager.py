"""Database Manager untuk Gemind.

Knowledge DB: akses baca, backup, dan ekspor.
Manager DB: penyimpanan catatan pengguna yang terpisah.
"""

import csv
import json
import re
import sqlite3
from datetime import datetime
from pathlib import Path


def register(registry):
    root = Path(__file__).resolve().parent.parent
    knowledge_db = root / "database" / "knowledge.db"
    manager_db = root / "database" / "manager.db"
    backup_dir = root / "backup"
    export_dir = root / "database" / "exports"

    INTERNAL_TABLES = {
        "docs", "edges", "embeddings", "trained_docs",
        "learn_manifest", "search_cache_meta",
        "wiki_legacy", "wiki_pages"
    }

    def connect_readonly():
        if not knowledge_db.is_file():
            raise FileNotFoundError("Database Knowledge tidak ditemukan.")
        uri = knowledge_db.resolve().as_uri() + "?mode=ro"
        db = sqlite3.connect(uri, uri=True, timeout=10)
        db.row_factory = sqlite3.Row
        db.execute("PRAGMA query_only=ON")
        return db

    def connect_manager():
        manager_db.parent.mkdir(parents=True, exist_ok=True)
        db = sqlite3.connect(manager_db, timeout=10)
        db.row_factory = sqlite3.Row
        db.execute("""
            CREATE TABLE IF NOT EXISTS records (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                content TEXT NOT NULL,
                created TEXT NOT NULL
            )
        """)
        db.commit()
        return db

    def safe_identifier(value):
        if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", value or ""):
            raise ValueError("Nama tabel atau kolom tidak valid.")
        return '"' + value + '"'

    def get_tables(db):
        return [
            row["name"]
            for row in db.execute("""
                SELECT name FROM sqlite_master
                WHERE type='table' AND name NOT LIKE 'sqlite_%'
                ORDER BY name
            """)
        ]

    def table_columns(db, table):
        if table not in get_tables(db):
            raise ValueError("Tabel tidak ditemukan.")
        return [
            row["name"]
            for row in db.execute(
                "PRAGMA table_info(" + safe_identifier(table) + ")"
            )
        ]

    def backup_database():
        if not knowledge_db.is_file():
            return "Database Knowledge tidak ditemukan."

        backup_dir.mkdir(parents=True, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        target = backup_dir / f"knowledge-manager-{stamp}.db"

        source = sqlite3.connect(
            f"file:{knowledge_db.resolve()}?mode=ro",
            uri=True,
            timeout=10
        )
        destination = sqlite3.connect(target)

        try:
            source.backup(destination)
            destination.commit()
            check = destination.execute(
                "PRAGMA integrity_check"
            ).fetchone()[0]

            if check != "ok":
                raise RuntimeError("Backup gagal pemeriksaan integritas.")
        except Exception:
            destination.close()
            source.close()
            if target.exists():
                target.unlink()
            raise

        destination.close()
        source.close()
        return f"Backup berhasil dibuat:\n{target}"

    def export_table(table, fmt):
        if fmt not in ("csv", "json"):
            return "Format ekspor hanya mendukung CSV atau JSON."

        db = connect_readonly()
        try:
            if table not in get_tables(db):
                return "Tabel tidak ditemukan."

            rows = db.execute(
                "SELECT * FROM " + safe_identifier(table)
            ).fetchall()

            export_dir.mkdir(parents=True, exist_ok=True)
            stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
            target = export_dir / f"{table}-{stamp}.{fmt}"
            columns = table_columns(db, table)

            if fmt == "json":
                data = [dict(row) for row in rows]
                target.write_text(
                    json.dumps(data, ensure_ascii=False, indent=2),
                    encoding="utf-8"
                )
            else:
                with target.open(
                    "w", encoding="utf-8-sig", newline=""
                ) as file:
                    writer = csv.DictWriter(
                        file, fieldnames=columns
                    )
                    writer.writeheader()
                    writer.writerows(dict(row) for row in rows)

            return (
                f"Ekspor berhasil.\n"
                f"Tabel: {table}\n"
                f"Jumlah baris: {len(rows)}\n"
                f"File: {target}"
            )
        finally:
            db.close()

    def search_table(table, column, keyword):
        db = connect_readonly()
        try:
            if table not in get_tables(db):
                return "Tabel tidak ditemukan."

            columns = table_columns(db, table)
            if column not in columns:
                return "Kolom tidak ditemukan. Kolom tersedia: " + ", ".join(columns)

            sql = (
                "SELECT * FROM " + safe_identifier(table)
                + " WHERE CAST(" + safe_identifier(column)
                + " AS TEXT) LIKE ? LIMIT 20"
            )
            rows = db.execute(sql, ("%" + keyword + "%",)).fetchall()

            if not rows:
                return "Tidak ditemukan data yang cocok."

            output = []
            for row in rows:
                fields = []
                for key in row.keys():
                    value = str(row[key] if row[key] is not None else "")
                    if len(value) > 240:
                        value = value[:240] + "..."
                    fields.append(f"{key}: {value}")
                output.append("\n".join(fields))

            return (
                f"Hasil pencarian {table}.{column} "
                f"({len(rows)} baris maksimal):\n\n"
                + "\n\n---\n\n".join(output)
            )
        finally:
            db.close()

    def handle_records(q):
        parts = q.split(maxsplit=3)

        if len(parts) < 3:
            return None

        action = parts[2]

        if action == "daftar":
            db = connect_manager()
            try:
                rows = db.execute(
                    "SELECT id, content, created FROM records ORDER BY id DESC LIMIT 30"
                ).fetchall()
                if not rows:
                    return "Belum ada catatan Database Manager."

                return "Catatan Database Manager:\n" + "\n\n".join(
                    f"ID: {row['id']}\n"
                    f"Tanggal: {row['created']}\n"
                    f"Isi: {row['content']}"
                    for row in rows
                )
            finally:
                db.close()

        if action == "tambah":
            if len(parts) < 4 or not parts[3].strip():
                return "Format: db catatan tambah isi catatan"

            db = connect_manager()
            try:
                db.execute(
                    "INSERT INTO records(content, created) VALUES(?, ?)",
                    (
                        parts[3].strip(),
                        datetime.now().isoformat(timespec="seconds")
                    )
                )
                db.commit()
                return "Catatan berhasil ditambahkan."
            finally:
                db.close()

        if action == "hapus":
            if len(parts) < 4:
                return "Format: db catatan hapus ID konfirmasi"

            args = parts[3].split()
            if len(args) != 2 or args[1].lower() != "konfirmasi":
                return "Penghapusan belum dilakukan. Gunakan: db catatan hapus ID konfirmasi"

            if not args[0].isdigit():
                return "ID catatan harus berupa angka."

            db = connect_manager()
            try:
                cur = db.execute(
                    "DELETE FROM records WHERE id=?",
                    (int(args[0]),)
                )
                db.commit()
                return (
                    "Catatan berhasil dihapus."
                    if cur.rowcount else "Catatan dengan ID tersebut tidak ditemukan."
                )
            finally:
                db.close()

        return None

    def handler(query):
        q = str(query).strip()
        low = q.lower()
        parts = q.split()

        try:
            if low in ("db bantuan", "database bantuan"):
                return (
                    "PERINTAH DATABASE MANAGER\n\n"
                    "db tabel\n"
                    "db struktur NAMA_TABEL\n"
                    "db hitung NAMA_TABEL\n"
                    "db cari NAMA_TABEL KOLOM KATA_KUNCI\n"
                    "db backup\n"
                    "db ekspor NAMA_TABEL csv\n"
                    "db ekspor NAMA_TABEL json\n\n"
                    "Catatan terpisah:\n"
                    "db catatan tambah ISI\n"
                    "db catatan daftar\n"
                    "db catatan hapus ID konfirmasi\n\n"
                    "Database Knowledge hanya dapat dibaca, dibackup, dan diekspor."
                )

            if low in ("db tabel", "database tabel"):
                db = connect_readonly()
                try:
                    tables = get_tables(db)
                    return "Tabel Database Knowledge:\n" + "\n".join(
                        f"- {name}" for name in tables
                    )
                finally:
                    db.close()

            if len(parts) >= 3 and parts[1].lower() == "struktur":
                table = parts[2]
                db = connect_readonly()
                try:
                    columns = table_columns(db, table)
                    info = db.execute(
                        "PRAGMA table_info(" + safe_identifier(table) + ")"
                    ).fetchall()
                    lines = [
                        f"- {row['name']} ({row['type'] or 'tanpa tipe'})"
                        + (" PRIMARY KEY" if row["pk"] else "")
                        for row in info
                    ]
                    return f"Struktur tabel {table}:\n" + "\n".join(lines)
                finally:
                    db.close()

            if len(parts) >= 3 and parts[1].lower() == "hitung":
                table = parts[2]
                db = connect_readonly()
                try:
                    if table not in get_tables(db):
                        return "Tabel tidak ditemukan."
                    count = db.execute(
                        "SELECT COUNT(*) FROM " + safe_identifier(table)
                    ).fetchone()[0]
                    return f"Jumlah baris tabel {table}: {count}"
                finally:
                    db.close()

            if len(parts) >= 5 and parts[1].lower() == "cari":
                return search_table(
                    parts[2], parts[3], " ".join(parts[4:])
                )

            if len(parts) >= 4 and parts[1].lower() == "ekspor":
                return export_table(parts[2], parts[3].lower())

            if low == "db backup":
                return backup_database()

            if len(parts) >= 3 and parts[1].lower() == "catatan":
                result = handle_records(q)
                if result is not None:
                    return result

            return "Perintah tidak dikenal. Ketik: db bantuan"

        except sqlite3.Error as exc:
            return f"Kesalahan database: {exc}"
        except (OSError, ValueError, RuntimeError) as exc:
            return f"Database Manager: {exc}"

    def matcher(query):
        q = str(query).strip().lower()
        return (
            q == "db"
            or q.startswith("db ")
            or q == "database"
            or q.startswith("database ")
        )

    registry.add(
        name="database_manager",
        description=(
            "Database Manager: inspeksi, pencarian, backup dan ekspor "
            "Database Knowledge serta pengelolaan catatan database terpisah."
        ),
        handler=handler,
        matcher=matcher
    )
