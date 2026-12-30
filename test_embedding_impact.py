from system import gemind_engine as e

queries = [
    "teks eksposisi",
    "struktur teks eksposisi",
    "ciri-ciri teks eksposisi",
    "Jelaskan seluruh materi LHO dari awal sampai akhir"
]

original = e._make_search_vector

for query in queries:
    # Pastikan indeks dibangun terlebih dahulu.
    normal = e.search(query, 5)

    # Hilangkan kontribusi semantic query vector.
    e._make_search_vector = lambda *args, **kwargs: None
    lexical = e.search(query, 5)
    e._make_search_vector = original

    print("\n" + "=" * 65)
    print("PERTANYAAN:", query)

    print("\nEMBEDDING AKTIF")
    for item in normal:
        print(
            round(item["score"], 4),
            item["source"],
            (item["answer"] or item["text"])[:180]
        )

    print("\nTANPA KONTRIBUSI SEMANTIC QUERY")
    for item in lexical:
        print(
            round(item["score"], 4),
            item["source"],
            (item["answer"] or item["text"])[:180]
        )

e._make_search_vector = original
