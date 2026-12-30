from pathlib import Path
from datetime import datetime
import py_compile
import shutil
import sys

target = Path("system/gemind_engine.py")
source = target.read_text(encoding="utf-8")

old = '"tuliskan paparkan ringkas rangkum carilah "'
new = '"tuliskan paparkan ringkas rangkum carilah lengkap "'

if source.count(old) != 1:
    print("GAGAL: lokasi perubahan tidak cocok atau tidak unik.")
    sys.exit(1)

backup = target.with_name(
    target.name + ".bak_modifier_" +
    datetime.now().strftime("%Y%m%d_%H%M%S")
)

shutil.copy2(target, backup)

try:
    updated = source.replace(old, new, 1)
    target.write_text(updated, encoding="utf-8")
    py_compile.compile(str(target), doraise=True)
except Exception as exc:
    shutil.copy2(backup, target)
    print("GAGAL: perubahan dibatalkan.")
    print(exc)
    sys.exit(1)

print("PATCH BERHASIL")
print("Kata 'lengkap' ditambahkan ke intent_words.")
print("Mode comprehensive tetap menggunakan deteksi sebelumnya.")
print("Backup:", backup)
print("Validasi sintaks Python: LULUS")
