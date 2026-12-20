# Last Shelter: Survival — Godot Edition

Game survival zombie 2D offline untuk Android dan desktop. Proyek ini dibuat ulang menggunakan **Godot 4.5**, bukan Unity.

## Fitur prototype yang sudah tersedia
- Dunia survival 2D dengan shelter, jalan rusak, pepohonan, dan barang loot.
- Karakter bergerak dengan WASD / tombol panah atau D-pad layar.
- Zombie mengejar dan menyerang pemain.
- Serangan jarak dekat, loot dari zombie, dan pengumpulan barang.
- Status HP, lapar, haus, stamina.
- Inventory: wood, food, water, scrap.
- Makan/minum dan pemulihan HP saat berada di shelter.
- Kontrol sentuh Android: arah, ATTACK, PICK UP, BAG, EAT/DRINK.
- Offline, tidak memakai API, akun, iklan, atau aset eksternal.

## Build APK otomatis di GitHub
Workflow sudah tersedia di `.github/workflows/android.yml`.

1. Buat repository GitHub kosong, misalnya `Gesund-1/buildme`.
2. Ekstrak ZIP ini. Pastikan `project.godot`, `Main.tscn`, `Scripts/`, `export_presets.cfg`, dan `.github/` berada di root repository.
3. Push seluruh file ke branch `main`.
4. Buka tab **Actions**. Workflow **Build Last Shelter Android APK** berjalan otomatis.
5. Buka hasil run yang berhasil, lalu unduh artifact **LastShelter-Android-APK**.
6. Ekstrak artifact dan instal `LastShelter-debug.apk` di Android.

Tidak membutuhkan `UNITY_LICENSE`, `UNITY_EMAIL`, `UNITY_PASSWORD`, Unity Hub, atau secret khusus.

## Build lokal
Buka folder proyek melalui Godot 4.5. Untuk export Android lokal, pasang Android SDK/JDK dan export templates Android yang cocok dengan versi editor. Di CI, image Godot CI menyediakan toolchain/template untuk proses export.

## Kontrol
| Aksi | Desktop | Android |
|---|---|---|
| Bergerak | WASD / panah | D-pad |
| Serang | Space | ATTACK |
| Ambil barang | E | PICK UP |
| Inventory | I | BAG |
| Makan/minum | F | EAT / DRINK |
| Restart setelah kalah | R | Tutup dan buka kembali game |

## Catatan
Ini adalah **MVP playable**, bukan game komersial final. Sistem inti survival sudah dibuat; fitur lanjutan seperti crafting, bangunan shelter, senjata jarak jauh, quest, save/load, variasi biome, dan boss dapat ditambahkan pada iterasi berikutnya.
