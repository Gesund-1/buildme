#!/usr/bin/env python3
"""Evaluator baseline Gemind. Tidak mengubah database atau memuat plugin."""

import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine


CASES = [
    {
        "name": "Materi umum LHO",
        "query": "Jelaskan Laporan Hasil Observasi.",
        "required": ["Pengertian", "Fungsi", "Ciri", "Struktur"],
        "source_required": False,
    },
    {
        "name": "Contoh catatan pengamatan",
        "query": "Berikan contoh catatan pengamatan dalam LHO.",
        "required": ["Objek", "tanaman mangga"],
        "source_required": True,
    },
    {
        "name": "Perbedaan LHO dan deskripsi",
        "query": "Apa perbedaan LHO dan teks deskripsi?",
        "required": ["LHO", "Teks deskripsi"],
        "source_required": True,
    },
    {
        "name": "Kaidah kebahasaan LHO",
        "query": "Jelaskan kaidah kebahasaan LHO.",
        "required": ["Kaidah Kebahasaan", "Konjungsi"],
        "source_required": True,
    },
    {
        "name": "Sapaan",
        "query": "Halo",
        "required": ["Halo", "Ada yang bisa saya bantu"],
        "source_required": False,
    },
    {
        "name": "Kalkulator",
        "query": "Hitung 12 x 8",
        "required": ["96"],
        "source_required": False,
    },
]


def run_case(case):
    started = time.perf_counter()
    result = engine.answer(
        case["query"],
        context=None,
        registry=None
    )
    elapsed = (time.perf_counter() - started) * 1000

    answer = str(result or "")
    missing = [
        item for item in case["required"]
        if item.lower() not in answer.lower()
    ]

    source_ok = (
        "Sumber lokal:" in answer
        if case["source_required"]
        else True
    )

    passed = bool(answer.strip()) and not missing and source_ok

    return {
        "passed": passed,
        "answer": answer,
        "missing": missing,
        "source_ok": source_ok,
        "elapsed_ms": elapsed,
    }


def main():
    print("GEMIND BASELINE EVALUATOR")
    print("Mode: read-only, tanpa plugin")
    print("Kasus:", len(CASES))
    print("=" * 60)

    passed = 0
    failed = 0
    total_ms = 0.0

    for index, case in enumerate(CASES, 1):
        try:
            result = run_case(case)
            total_ms += result["elapsed_ms"]

            if result["passed"]:
                passed += 1
                status = "PASS"
            else:
                failed += 1
                status = "FAIL"

            print(f"\n[{status}] {index}. {case['name']}")
            print("Pertanyaan:", case["query"])
            print("Waktu:", f"{result['elapsed_ms']:.2f} ms")

            if result["missing"]:
                print("Bagian yang belum ditemukan:", ", ".join(result["missing"]))

            if not result["source_ok"]:
                print("Peringatan: sumber lokal tidak ditemukan.")

            print("Jawaban:", result["answer"][:900].replace("\n", " "))

        except Exception as exc:
            failed += 1
            print(f"\n[ERROR] {index}. {case['name']}")
            print(type(exc).__name__ + ":", str(exc))

    print("\n" + "=" * 60)
    print("RINGKASAN")
    print("Lulus :", passed)
    print("Gagal :", failed)
    print("Total :", len(CASES))
    print("Rata-rata waktu:", f"{total_ms / max(1, len(CASES)):.2f} ms")

    if failed:
        print("HASIL: BASELINE PERLU DIPERIKSA")
        return 1

    print("HASIL: BASELINE LULUS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
