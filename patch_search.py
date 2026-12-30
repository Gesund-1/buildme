from pathlib import Path
import datetime
import re
import sys

path = Path("system/gemind_engine.py")
source = path.read_text(encoding="utf-8")

match = re.search(r"(?m)^def _get_search_index\(db\):", source)
if not match:
    sys.exit("GAGAL: _get_search_index() tidak ditemukan.")

next_func = re.search(r"(?m)^def \w+\(", source[match.end():])
end = match.end() + next_func.start() if next_func else len(source)

function = source[match.start():end]

old_tokens = '''            document_tokens = tokens(
                question + " " + text
            )'''

new_tokens = '''            document_tokens = tokens(
                question + " " + text + " " + item["answer"]
            )'''

old_vector = '''                document_vector = _make_search_vector(
                    question,
                    vectors,
                    shared_tokens
                )'''

new_vector = '''                # Pertanyaan mendapat bobot lebih besar,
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
                )'''

if function.count(old_tokens) != 1:
    sys.exit("GAGAL: blok document_tokens tidak cocok. Tidak ada perubahan.")

if function.count(old_vector) != 1:
    sys.exit("GAGAL: blok document_vector tidak cocok. Tidak ada perubahan.")

function = function.replace(old_tokens, new_tokens, 1)
function = function.replace(old_vector, new_vector, 1)

# Naikkan format cache agar indeks lama tidak digunakan.
if 'saved.get("format") == 1' not in function:
    sys.exit("GAGAL: pemeriksaan format cache tidak ditemukan.")

if '"format": 1' not in function:
    sys.exit("GAGAL: format penyimpanan cache tidak ditemukan.")

function = function.replace('saved.get("format") == 1',
                            'saved.get("format") == 2', 1)
function = function.replace('"format": 1',
                            '"format": 2', 1)

updated = source[:match.start()] + function + source[end:]

backup = path.with_name(
    path.name + ".bak_" +
    datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
)

backup.write_text(source, encoding="utf-8")
path.write_text(updated, encoding="utf-8")

print("Patch pencarian berhasil diterapkan.")
print("Backup:", backup)
print("Perubahan:")
print("- BM25 mempertimbangkan question, text, dan answer.")
print("- Embedding mempertimbangkan question, text, dan answer.")
print("- Pertanyaan mendapat bobot 3 kali.")
print("- Format cache dinaikkan ke versi 2.")
