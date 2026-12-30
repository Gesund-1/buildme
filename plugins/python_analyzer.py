"""Analisis statis Python. Kode pengguna tidak dieksekusi."""
import ast
import re

def register(registry):
    def matcher(query):
        q = query.lower()
        return (
            q.startswith("analisis python:")
            or q.startswith("cek sintaks python:")
            or q.startswith("periksa kode python:")
        )

    def handler(query):
        parts = query.split(":", 1)
        if len(parts) != 2 or not parts[1].strip():
            return "Gunakan: analisis python: tulis_kode_di_sini"

        source = parts[1].strip()
        if len(source) > 20000:
            return "Kode terlalu panjang. Batas analisis adalah 20.000 karakter."

        try:
            tree = ast.parse(source)
        except SyntaxError as exc:
            return (
                "Sintaks Python tidak valid.\n"
                f"Baris: {exc.lineno or '?'}\n"
                f"Kolom: {exc.offset or '?'}\n"
                f"Pesan: {exc.msg}"
            )

        counts = {
            "fungsi": sum(isinstance(n, (ast.FunctionDef, ast.AsyncFunctionDef)) for n in ast.walk(tree)),
            "kelas": sum(isinstance(n, ast.ClassDef) for n in ast.walk(tree)),
            "perulangan": sum(isinstance(n, (ast.For, ast.AsyncFor, ast.While)) for n in ast.walk(tree)),
            "percabangan": sum(isinstance(n, ast.If) for n in ast.walk(tree)),
            "import": sum(isinstance(n, (ast.Import, ast.ImportFrom)) for n in ast.walk(tree)),
        }

        lines = [
            "Sintaks Python valid.",
            f"Jumlah baris: {len(source.splitlines())}",
            f"Fungsi: {counts['fungsi']}",
            f"Kelas: {counts['kelas']}",
            f"Perulangan: {counts['perulangan']}",
            f"Percabangan: {counts['percabangan']}",
            f"Import: {counts['import']}",
            "Mode: analisis statis; kode tidak dijalankan."
        ]
        return "\n".join(lines)

    registry.add(
        name="python_analyzer",
        description="Memeriksa sintaks dan struktur kode Python tanpa mengeksekusinya.",
        handler=handler,
        matcher=matcher,
        priority=100
    )
