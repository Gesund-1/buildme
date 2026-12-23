# Menara Aether — Godot 4.3

Game Android 2D landscape, pixel-inspired top-down action RPG. Proyek awal playable berisi Home, pemilihan 50 tingkat, battle wave, pergerakan analog sentuh, auto-target attack, 4 skill, EXP/level, inventory dasar, save lokal + backup, pause, dan ekspor/impor clipboard.

## Build APK lewat GitHub
1. Buat repository kosong di akun GitHub.
2. Ekstrak ZIP dan push seluruh isi folder ke branch `main`.
3. Buka tab **Actions** dan jalankan **Build Menara Aether Android APK**.
4. Unduh artifact `MenaraAether-Android-APK` setelah workflow berhasil.

## Build lokal
Gunakan Godot 4.3 dan Android export templates versi yang sama. Buka `project.godot`, lalu export preset Android.

## Kontrol
- Analog virtual kiri bawah: gerak (sentuh dan geser).
- Tombol SERANG kanan bawah: tahan untuk menyerang.
- Skill 1–4 di sisi kanan.
- Tombol jeda di kanan atas.

Data desain lengkap 25 monster, 10 bos, 50 tingkat, skill, item dan wilayah disertakan di folder `data/`. Implementasi ini merupakan fondasi game yang bisa dimainkan; sprite final, audio, pola serangan khusus setiap monster/bos, penempaan, mode Extreme+ dan seluruh sistem konten lanjutan belum lengkap dan perlu tahap pengembangan berikutnya.
