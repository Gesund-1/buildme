"""Penyimpanan riwayat percakapan Gemind yang terpisah dari Knowledge."""
from pathlib import Path
import sqlite3
import uuid
import datetime as dt

BASE = Path(__file__).resolve().parent.parent
DB = BASE / "database" / "chat_history.db"


def now():
    return dt.datetime.now().astimezone().isoformat(timespec="seconds")


def connect():
    DB.parent.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(str(DB), timeout=20)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA journal_mode=WAL")
    db.execute("PRAGMA foreign_keys=ON")
    db.executescript("""
        CREATE TABLE IF NOT EXISTS conversations (
            id TEXT PRIMARY KEY,
            title TEXT NOT NULL DEFAULT 'Chat baru',
            client TEXT NOT NULL DEFAULT 'web',
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );

        CREATE TABLE IF NOT EXISTS messages (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            chat_id TEXT NOT NULL,
            role TEXT NOT NULL CHECK(role IN ('user','assistant')),
            content TEXT NOT NULL,
            created_at TEXT NOT NULL,
            FOREIGN KEY(chat_id) REFERENCES conversations(id)
                ON DELETE CASCADE
        );

        CREATE TABLE IF NOT EXISTS settings (
            client TEXT PRIMARY KEY,
            active_chat_id TEXT
        );

        CREATE INDEX IF NOT EXISTS idx_chat_messages
        ON messages(chat_id, id);

        CREATE INDEX IF NOT EXISTS idx_chat_updated
        ON conversations(updated_at);
    """)
    db.commit()
    return db


def create_chat(title=None, client="web"):
    chat_id = uuid.uuid4().hex[:16]
    timestamp = now()
    title = (title or "Chat baru").strip()[:80] or "Chat baru"

    db = connect()
    try:
        db.execute("""
            INSERT INTO conversations
            (id,title,client,created_at,updated_at)
            VALUES (?,?,?,?,?)
        """, (chat_id, title, client, timestamp, timestamp))
        db.execute("""
            INSERT INTO settings(client,active_chat_id)
            VALUES (?,?)
            ON CONFLICT(client) DO UPDATE SET
                active_chat_id=excluded.active_chat_id
        """, (client, chat_id))
        db.commit()
    finally:
        db.close()

    return chat_id


def set_active(chat_id, client="web"):
    db = connect()
    try:
        exists = db.execute(
            "SELECT id FROM conversations WHERE id=? AND client=?",
            (chat_id, client)
        ).fetchone()
        if not exists:
            return False

        db.execute("""
            INSERT INTO settings(client,active_chat_id)
            VALUES (?,?)
            ON CONFLICT(client) DO UPDATE SET
                active_chat_id=excluded.active_chat_id
        """, (client, chat_id))
        db.commit()
        return True
    finally:
        db.close()


def get_active(client="web"):
    db = connect()
    try:
        row = db.execute(
            "SELECT active_chat_id FROM settings WHERE client=?",
            (client,)
        ).fetchone()
        if row and row["active_chat_id"]:
            exists = db.execute(
                "SELECT id FROM conversations WHERE id=?",
                (row["active_chat_id"],)
            ).fetchone()
            if exists:
                return row["active_chat_id"]
        return None
    finally:
        db.close()


def list_chats(client="web", limit=100):
    db = connect()
    try:
        rows = db.execute("""
            SELECT c.id,c.title,c.created_at,c.updated_at,
                   COUNT(m.id) AS message_count
            FROM conversations c
            LEFT JOIN messages m ON m.chat_id=c.id
            WHERE c.client=?
            GROUP BY c.id
            ORDER BY c.updated_at DESC
            LIMIT ?
        """, (client, max(1, min(int(limit), 500)))).fetchall()
        return [dict(row) for row in rows]
    finally:
        db.close()


def get_messages(chat_id, client=None):
    db = connect()
    try:
        if client:
            rows = db.execute("""
                SELECT m.id,m.role,m.content,m.created_at
                FROM messages m
                JOIN conversations c ON c.id=m.chat_id
                WHERE m.chat_id=? AND c.client=?
                ORDER BY m.id ASC
            """, (chat_id, client)).fetchall()
        else:
            rows = db.execute("""
                SELECT id,role,content,created_at
                FROM messages
                WHERE chat_id=?
                ORDER BY id ASC
            """, (chat_id,)).fetchall()
        return [dict(row) for row in rows]
    finally:
        db.close()


def get_context(chat_id, limit=6):
    """Mengambil pertanyaan pengguna sebelumnya untuk answer()."""
    db = connect()
    try:
        rows = db.execute("""
            SELECT content FROM messages
            WHERE chat_id=? AND role='user'
            ORDER BY id DESC LIMIT ?
        """, (chat_id, max(1, min(int(limit), 20)))).fetchall()
        return [row["content"] for row in reversed(rows)]
    finally:
        db.close()



def get_turn_context(
    chat_id,
    limit=6,
    max_chars=1600,
    exclude_last_user=False
):
    """
    Mengambil pasangan percakapan user-assistant terbaru.

    Hasil:
    [
        {"user": "...", "assistant": "..."},
        ...
    ]

    exclude_last_user=True digunakan saat regenerate.
    """
    limit = max(1, min(int(limit), 12))
    max_chars = max(200, min(int(max_chars), 4000))

    db = connect()
    try:
        before_id = None

        if exclude_last_user:
            latest_user = db.execute("""
                SELECT id FROM messages
                WHERE chat_id=? AND role='user'
                ORDER BY id DESC LIMIT 1
            """, (chat_id,)).fetchone()

            if latest_user:
                before_id = latest_user["id"]

        if before_id is not None:
            rows = db.execute("""
                SELECT id, role, content
                FROM messages
                WHERE chat_id=? AND id<?
                ORDER BY id DESC
                LIMIT ?
            """, (chat_id, before_id, limit * 2 + 2)).fetchall()
        else:
            rows = db.execute("""
                SELECT id, role, content
                FROM messages
                WHERE chat_id=?
                ORDER BY id DESC
                LIMIT ?
            """, (chat_id, limit * 2 + 2)).fetchall()

        rows = list(reversed(rows))
        turns = []
        pending_user = None

        for row in rows:
            content = str(row["content"] or "").strip()

            if row["role"] == "user":
                pending_user = content
                continue

            if row["role"] == "assistant" and pending_user is not None:
                if pending_user and content:
                    turns.append({
                        "user": pending_user[:max_chars],
                        "assistant": content[:max_chars]
                    })
                pending_user = None

        return turns[-limit:]

    finally:
        db.close()


def add_message(chat_id, role, content):
    if role not in ("user", "assistant"):
        raise ValueError("Peran pesan tidak valid.")

    content = str(content)
    timestamp = now()

    db = connect()
    try:
        chat = db.execute(
            "SELECT id,title FROM conversations WHERE id=?",
            (chat_id,)
        ).fetchone()
        if not chat:
            raise ValueError("Percakapan tidak ditemukan.")

        db.execute("""
            INSERT INTO messages(chat_id,role,content,created_at)
            VALUES (?,?,?,?)
        """, (chat_id, role, content, timestamp))

        title = chat["title"]
        if role == "user" and title == "Chat baru":
            title = " ".join(content.split())[:60]
            if len(content.strip()) > 60:
                title += "..."

        db.execute("""
            UPDATE conversations
            SET title=?,updated_at=?
            WHERE id=?
        """, (title, timestamp, chat_id))
        db.commit()
    finally:
        db.close()



def replace_last_assistant(chat_id, content, client="web"):
    db = connect()
    try:
        chat = db.execute(
            "SELECT id FROM conversations WHERE id=? AND client=?",
            (chat_id, client)
        ).fetchone()
        if not chat:
            return False

        user = db.execute("""
            SELECT id FROM messages
            WHERE chat_id=? AND role='user'
            ORDER BY id DESC LIMIT 1
        """, (chat_id,)).fetchone()

        assistant = db.execute("""
            SELECT id FROM messages
            WHERE chat_id=? AND role='assistant'
            ORDER BY id DESC LIMIT 1
        """, (chat_id,)).fetchone()

        if not user or not assistant or assistant["id"] <= user["id"]:
            return False

        db.execute(
            "UPDATE messages SET content=? WHERE id=?",
            (str(content), assistant["id"])
        )
        db.execute(
            "UPDATE conversations SET updated_at=? WHERE id=?",
            (now(), chat_id)
        )
        db.commit()
        return True
    finally:
        db.close()


def search_chats(keyword, client="web", limit=50):
    keyword = "%" + str(keyword).strip() + "%"
    db = connect()
    try:
        rows = db.execute("""
            SELECT DISTINCT c.id,c.title,c.created_at,c.updated_at
            FROM conversations c
            LEFT JOIN messages m ON m.chat_id=c.id
            WHERE c.client=?
              AND (c.title LIKE ? OR m.content LIKE ?)
            ORDER BY c.updated_at DESC
            LIMIT ?
        """, (client, keyword, keyword, max(1, min(int(limit), 200)))).fetchall()
        return [dict(row) for row in rows]
    finally:
        db.close()


def delete_chat(chat_id, client="web"):
    db = connect()
    try:
        row = db.execute(
            "SELECT id FROM conversations WHERE id=? AND client=?",
            (chat_id, client)
        ).fetchone()
        if not row:
            return False

        db.execute("DELETE FROM conversations WHERE id=?", (chat_id,))

        active = db.execute(
            "SELECT active_chat_id FROM settings WHERE client=?",
            (client,)
        ).fetchone()

        if active and active["active_chat_id"] == chat_id:
            replacement = db.execute("""
                SELECT id FROM conversations
                WHERE client=?
                ORDER BY updated_at DESC LIMIT 1
            """, (client,)).fetchone()
            db.execute("""
                UPDATE settings SET active_chat_id=?
                WHERE client=?
            """, (replacement["id"] if replacement else None, client))

        db.commit()
        return True
    finally:
        db.close()
