from system import gemind_engine as e

queries = [
    "Jelaskan materi teks eksposisi",
    "Apa struktur teks eksposisi?",
    "Apa ciri-ciri teks eksposisi?",
    "Jelaskan seluruh materi LHO dari awal sampai akhir"
]

for query in queries:
    print("\n" + "=" * 70)
    print("PERTANYAAN:", query)
    print("=" * 70)

    try:
        result = e.answer(query, [], None)
        print(result)
    except Exception as exc:
        print("ERROR:", repr(exc))
