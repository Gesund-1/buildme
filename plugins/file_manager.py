"""Pencarian dan pembacaan materi lokal di folder learn."""
from pathlib import Path

def register(registry):
    root = Path(__file__).resolve().parent.parent
    learn_dir = (root / "learn").resolve()

    def matcher(query):
        q = query.lower()
        return (
            q.startswith("cari dokumen ")
            or q.startswith("cari materi ")
            or q.startswith("baca dokumen ")
            or q.startswith("daftar materi")
        )

    def handler(query):
        q = query.strip()
        if q.lower().startswith("daftar materi"):
            if not learn_dir.exists():
                return "Folder learn/ belum tersedia."
            files = sorted(
                p.relative_to(learn_dir).as_posix()
                for p in learn_dir.rglob("*")
                if p.is_file() and p.suffix.lower() in (".txt", ".md", ".csv", ".json", ".jsonl")
            )
            if not files:
                return "Belum ada materi yang tersimpan di learn/."
            return "Materi lokal:\n" + "\n".join("- " + x for x in files[:40])

        if not learn_dir.exists():
            return "Folder learn/ belum tersedia."

        keyword = q.split(" ", 2)[-1].strip()
        if not keyword:
            return "Masukkan nama file atau kata kunci."

        if q.lower().startswith("baca dokumen "):
            wanted = keyword.lower()
            matches = [
                p for p in learn_dir.rglob("*")
                if p.is_file() and wanted in p.name.lower()
            ]
            if not matches:
                return "Dokumen tidak ditemukan."
            path = matches[0].resolve()
            if learn_dir not in path.parents:
                return "Akses dokumen ditolak."
            try:
                content = path.read_text(encoding="utf-8", errors="replace")
                return content[:5000] or "Dokumen kosong."
            except OSError as exc:
                return f"Gagal membaca dokumen: {exc}"

        found = []
        needle = keyword.lower()
        for path in learn_dir.rglob("*"):
            if not path.is_file() or path.suffix.lower() not in (".txt", ".md", ".csv"):
                continue
            try:
                content = path.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            if needle in content.lower():
                found.append(path.relative_to(learn_dir).as_posix())
            if len(found) >= 30:
                break

        return "Dokumen yang cocok:\n" + "\n".join("- " + x for x in found) if found else "Tidak ditemukan materi yang cocok."

    registry.add(
        name="file_manager",
        description="Mencari, membaca, dan menampilkan daftar materi di learn/.",
        handler=handler,
        matcher=matcher
    )
