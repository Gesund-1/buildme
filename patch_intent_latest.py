from pathlib import Path
from datetime import datetime
import re
import shutil
import py_compile

path = Path("system/gemind_engine.py")
source = path.read_text(encoding="utf-8")

match = re.search(
    r"(?m)^def answer\(.*?(?=^def |^class |\Z)",
    source,
    re.S
)

if not match:
    raise SystemExit("GAGAL: fungsi answer() tidak ditemukan.")

part = match.group(0)

if "effective_low" not in part:
    raise SystemExit("GAGAL: effective_low tidak ditemukan.")

count = part.count("effective_low")
part = part.replace(
    "    effective_low = q.lower().strip()\n",
    "",
    1
)

part = part.replace("effective_low", "low")

if "effective_low" in part:
    raise SystemExit("GAGAL: masih ada effective_low.")

updated = source[:match.start()] + part + source[match.end():]

backup = path.with_name(
    path.name + ".bak_" + datetime.now().strftime("%Y%m%d_%H%M%S")
)

shutil.copy2(path, backup)

try:
    path.write_text(updated, encoding="utf-8")
    py_compile.compile(str(path), doraise=True)
except Exception:
    shutil.copy2(backup, path)
    raise

print("PATCH BERHASIL")
print("Backup:", backup)
print("Penggunaan effective_low dikoreksi:", count)
print("Intent sekarang membaca pertanyaan terbaru.")
print("Konteks pencarian q tetap dipertahankan.")
print("Pemeriksaan sintaks Python: LULUS")
