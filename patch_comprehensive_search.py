from pathlib import Path
from datetime import datetime
import shutil
import sys

path = Path("system/gemind_engine.py")
source = path.read_text(encoding="utf-8")

old = '''    topic_tokens = [
        word for word in query_tokens
        if (
            word not in intent_words
            and len(word) >= 2
            and word.isalpha()
        )
    ]

    topic_set = set(topic_tokens)
'''

new = '''    topic_tokens = [
        word for word in query_tokens
        if (
            word not in intent_words
            and len(word) >= 2
            and word.isalpha()
        )
    ]

    # Mode komprehensif: ambil topik dari pertanyaan terbaru saja.
    # Kata instruksi cakupan tidak boleh memengaruhi pencarian dokumen.
    if comprehensive_request:
        comprehensive_words = set(tokens(
            "seluruh semua isi materi pembahasan lengkap menyeluruh "
            "dari awal sampai akhir jelaskan uraikan paparkan "
            "terangkan bahas"
        ))

        latest_tokens = tokens(low)
        topic_tokens = [
            word for word in latest_tokens
            if (
                word not in intent_words
                and word not in comprehensive_words
                and len(word) >= 2
                and word.isalpha()
            )
        ]

    topic_set = set(topic_tokens)
'''

if source.count(old) != 1:
    print("GAGAL: blok topic_tokens tidak ditemukan secara unik.")
    sys.exit(1)

old_search = '''    results = search(q, 16)
'''

new_search = '''    search_query = (
        " ".join(topic_tokens)
        if comprehensive_request
        else q
    )
    results = search(search_query, 16)
'''

if source.count(old_search) != 1:
    print("GAGAL: pemanggilan search(q, 16) tidak ditemukan secara unik.")
    sys.exit(1)

updated = source.replace(old, new, 1)
updated = updated.replace(old_search, new_search, 1)

backup = path.with_name(
    path.name + ".bak_comprehensive_search_" +
    datetime.now().strftime("%Y%m%d_%H%M%S")
)

shutil.copy2(path, backup)
path.write_text(updated, encoding="utf-8")

print("PATCH BERHASIL")
print("Backup:", backup)

try:
    compile(updated, str(path), "exec")
    print("Pemeriksaan sintaks Python: LULUS")
except SyntaxError as exc:
    shutil.copy2(backup, path)
    print("Sintaks gagal, file dipulihkan dari backup:", exc)
    sys.exit(1)
