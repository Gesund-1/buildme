# Mini AI Belajar (ARM32)

Aplikasi Android offline berbahasa Indonesia dengan antarmuka chat sederhana, materi belajar, riwayat chat, dan fitur "latih pengetahuan" berbasis pasangan pertanyaan-jawaban.

## Batasan penting
Target perangkat hanya menyediakan sekitar 200 MB RAM bebas. Karena itu proyek ini **tidak memuat LLM**. Model generatif lokal yang layak umumnya membutuhkan memori lebih besar; memaksakan model berisiko crash atau membuat Android kehabisan memori. Mesin jawaban pada versi ini mencari materi lokal yang paling cocok. Fitur "latih" berarti menambah/mengubah basis pengetahuan, bukan fine-tuning bobot neural network.

## ARM32
Proyek tidak memakai library native AI/ABI eksternal. APK Android biasa dapat berjalan pada Android ARM32 selama perangkat memenuhi minSdk 23. Gradle menghasilkan APK universal; tidak ada model yang perlu diunduh.

## Build
- Android Studio + JDK 17
- Android SDK 35
- Buka folder ini di Android Studio lalu Build > Build APK(s).
- Atau: `gradle assembleDebug`
- APK: `app/build/outputs/apk/debug/app-debug.apk`

## Fitur
- Chat offline Bahasa Indonesia
- Materi belajar contoh
- Tambah pengetahuan Q&A secara offline
- Simpan data dengan SharedPreferences
- Riwayat chat
- Ikon native/vector-ready, tanpa emoji sebagai ikon

## Catatan
Ini starter MVP yang bisa dikembangkan. Belum ada model LLM generatif, import dokumen, ekspor backup, atau pencarian semantik embedding.

## Build otomatis GitHub Actions
Workflow ada di `.github/workflows/android.yml`. Setiap push ke branch `main` akan membangun APK debug dan menyimpan hasil sebagai artifact bernama `Mini-AI-Belajar-debug`. Bisa juga dijalankan manual melalui tab Actions > Build Android APK > Run workflow.
