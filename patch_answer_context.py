from pathlib import Path
from datetime import datetime
import re
import py_compile
import shutil

path = Path("system/gemind_engine.py")

if not path.exists():
    raise SystemExit("GAGAL: system/gemind_engine.py tidak ditemukan.")

source = path.read_text(encoding="utf-8")

match = re.search(r"(?m)^def answer\(.*?(?=^def |^class |\Z)", source, re.S)
if not match:
    raise SystemExit("GAGAL: fungsi answer() tidak ditemukan.")

part = match.group(0)

if "effective_low = q.lower().strip()" in part:
    raise SystemExit("GAGAL: effective_low sudah ada. Periksa patch sebelumnya.")

anchor = (
    "        if context_text:\n"
    "            q = context_text + \" \" + str(query)\n"
    "\n"
    "\n"
    "    # 4. Klasifikasi intent."
)

if part.count(anchor) != 1:
    raise SystemExit("GAGAL: anchor konteks tidak cocok.")

part = part.replace(
    anchor,
    "        if context_text:\n"
    "            q = context_text + \" \" + str(query)\n"
    "\n"
    "    effective_low = q.lower().strip()\n"
    "\n"
    "    # 4. Klasifikasi intent.",
    1
)

generic = "re.search(pattern, low)"
if part.count(generic) != 3:
    raise SystemExit(
        f"GAGAL: pola klasifikasi ditemukan {part.count(generic)} kali, seharusnya 3."
    )
part = part.replace(generic, "re.search(pattern, effective_low)")

kg_old = '''    if edges and any(
        word in low
        for word in ("siapa", "ibu kota", "dimana", "di mana")
    ):'''

kg_new = '''    if edges and any(
        word in effective_low
        for word in ("siapa", "ibu kota", "dimana", "di mana")
    ):'''

if part.count(kg_old) != 1:
    raise SystemExit("GAGAL: pola Knowledge Graph tidak cocok.")
part = part.replace(kg_old, kg_new, 1)

tech_old = 're.search(r"\\b(teknik|metode)\\b", low)'
tech_new = 're.search(r"\\b(teknik|metode)\\b", effective_low)'

if part.count(tech_old) != 1:
    raise SystemExit("GAGAL: pola teknik/metode tidak cocok.")
part = part.replace(tech_old, tech_new, 1)

train_old = 're.search(r"\\b(cara melatih|nglatih)\\b", low)'
train_new = 're.search(r"\\b(cara melatih|nglatih)\\b", effective_low)'

if part.count(train_old) != 2:
    raise SystemExit(
        f"GAGAL: pola cara melatih ditemukan {part.count(train_old)} kali, seharusnya 2."
    )
part = part.replace(train_old, train_new)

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
print("Klasifikasi intent: 3 pola diperbarui")
print("Knowledge Graph: 1 pola diperbarui")
print("Filter teknik/metode: 1 pola diperbarui")
print("Filter cara melatih: 2 pola diperbarui")
print("Pemeriksaan sintaks Python: LULUS")
