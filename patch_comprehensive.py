from pathlib import Path
import shutil
import py_compile
from datetime import datetime

path = Path("system/gemind_engine.py")
source = path.read_text(encoding="utf-8")
updated = source

# 1. Sisipkan deteksi mode lengkap setelah klasifikasi intent.
anchor = '''    for name, pattern in intent_patterns.items():
        if re.search(pattern, low):
            intent = name
            break

    # 5. Pisahkan kata topik dari kata perintah/intent.
'''

if anchor not in updated:
    raise SystemExit("GAGAL: titik penyisipan klasifikasi intent tidak ditemukan.")

addition = '''    for name, pattern in intent_patterns.items():
        if re.search(pattern, low):
            intent = name
            break

    # Mode penjelasan seluruh materi.
    comprehensive_request = (
        re.search(
            r"\\b(seluruh|semua)\\s+(?:isi\\s+)?materi\\b",
            low,
            re.I
        )
        or re.search(
            r"\\b(materi|pembahasan)\\b.*\\b(lengkap|menyeluruh)\\b",
            low,
            re.I
        )
        or re.search(
            r"\\b(jelaskan|uraikan|paparkan|terangkan|bahas)"
            r"\\s+(?:seluruh\\s+|semua\\s+)?materi\\b",
            low,
            re.I
        )
        or re.search(
            r"\\bdari\\s+awal\\s+sampai\\s+akhir\\b",
            low,
            re.I
        )
    )

    if comprehensive_request:
        intent = "comprehensive"

    # 5. Pisahkan kata topik dari kata perintah/intent.
'''

updated = updated.replace(anchor, addition, 1)

# 2. Ganti hanya blok pemilihan selected_sections.
start_marker = "            selected_sections = []"
end_marker = "            # Hilangkan heading duplikat dan pertahankan urutan dokumen."

start = updated.find(start_marker)
end = updated.find(end_marker, start + len(start_marker))

if start < 0 or end < 0:
    raise SystemExit("GAGAL: batas blok selected_sections tidak ditemukan.")

new_selection = '''            selected_sections = []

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

                    for heading in headings:
                        if excluded_heading.search(heading["title"]):
                            continue

                        if re.search(pattern, heading["title"], re.I):
                            selected_sections.append(heading)
                            break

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
                            r"^\\s*(contoh|perbedaan|pendalaman)\\b",
                            heading["title"],
                            re.I
                        )
                    ]

'''

updated = updated[:start] + new_selection + updated[end:]

# 3. Nonaktifkan batas karakter hanya untuk mode lengkap.
old_limit = '''                if total_chars + len(part) > 5200:
                    break
'''
new_limit = '''                if (
                    intent != "comprehensive"
                    and total_chars + len(part) > 5200
                ):
                    break
'''

if old_limit not in updated:
    raise SystemExit("GAGAL: batas karakter tidak ditemukan.")

updated = updated.replace(old_limit, new_limit, 1)

# 4. Nonaktifkan batas tiga bagian untuk mode lengkap.
old_count = '''                if intent != "general" and len(answer_parts) >= 3:
                    break
'''
new_count = '''                if (
                    intent not in ("general", "comprehensive")
                    and len(answer_parts) >= 3
                ):
                    break
'''

if old_count not in updated:
    raise SystemExit("GAGAL: batas jumlah bagian tidak ditemukan.")

updated = updated.replace(old_count, new_count, 1)

if updated == source:
    raise SystemExit("GAGAL: tidak ada perubahan.")

# Backup dan tulis perubahan.
backup = path.with_name(
    path.name + ".bak_comprehensive_" +
    datetime.now().strftime("%Y%m%d_%H%M%S")
)
shutil.copy2(path, backup)

try:
    path.write_text(updated, encoding="utf-8")
    py_compile.compile(str(path), doraise=True)
except Exception as exc:
    shutil.copy2(backup, path)
    raise SystemExit(
        f"GAGAL: file dipulihkan dari backup.\n{exc}"
    )

print("PATCH COMPREHENSIVE BERHASIL")
print("Deteksi permintaan materi lengkap: OK")
print("Pemilihan seluruh heading utama: OK")
print("Subbagian contoh dan pendalaman: DIPERTAHANKAN")
print("Batas 5200 karakter: DINONAKTIFKAN UNTUK MODE LENGKAP")
print("Batas 3 bagian: DINONAKTIFKAN UNTUK MODE LENGKAP")
print("Intent lama: DIPERTAHANKAN")
print(f"Backup: {backup}")
print("Pemeriksaan sintaks Python: LULUS")
