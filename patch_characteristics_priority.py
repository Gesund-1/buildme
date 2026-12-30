from pathlib import Path
import shutil
import datetime
import py_compile
import sys

target = Path("system/gemind_engine.py")

source = target.read_text(encoding="utf-8")

old = '''                    for heading in headings:
                        if excluded_heading.search(heading["title"]):
                            continue

                        if re.search(pattern, heading["title"], re.I):
                            selected_sections.append(heading)
                            break
'''

new = '''                    matching_headings = []

                    for heading in headings:
                        if excluded_heading.search(heading["title"]):
                            continue

                        if re.search(pattern, heading["title"], re.I):
                            matching_headings.append(heading)

                    # Prioritaskan judul yang paling sesuai dengan
                    # istilah yang digunakan dalam pertanyaan.
                    if wanted_intent == "characteristics":
                        query_uses_characteristic = bool(
                            re.search(r"\\bkarakteristik\\b", low, re.I)
                        )

                        def characteristic_priority(heading):
                            title = re.sub(
                                r"[-_]+",
                                " ",
                                heading["title"].lower()
                            )

                            if query_uses_characteristic:
                                if re.search(
                                    r"\\bkarakteristik\\b",
                                    title
                                ):
                                    return 0

                                if re.search(r"\\bciri\\s+ciri\\b", title):
                                    return 1

                                return 2

                            if re.search(r"\\bciri\\s+ciri\\b", title):
                                return 0

                            if re.search(r"\\bciri\\b", title):
                                return 1

                            if re.search(r"\\bkarakteristik\\b", title):
                                return 2

                            return 3

                        matching_headings.sort(
                            key=characteristic_priority
                        )

                    if matching_headings:
                        selected_sections.append(
                            matching_headings[0]
                        )
'''

count = source.count(old)

if count != 1:
    print(
        "PATCH DIBATALKAN: blok target ditemukan",
        count,
        "kali. Tidak ada perubahan."
    )
    sys.exit(1)

backup = target.with_name(
    target.name + ".bak_characteristics_" +
    datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
)

shutil.copy2(target, backup)

updated = source.replace(old, new, 1)
target.write_text(updated, encoding="utf-8")

try:
    py_compile.compile(str(target), doraise=True)
except Exception:
    shutil.copy2(backup, target)
    print("Validasi gagal. File asli dipulihkan dari backup.")
    raise

print("PATCH BERHASIL DITERAPKAN")
print("Backup:", backup)
print("Validasi sintaks Python: LULUS")
