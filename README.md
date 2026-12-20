# Last Shelter: Survival (Godot 4.3)

Game survival zombie 2D offline. Proyek menggunakan Godot 4.3 dan GitHub Actions untuk membangun APK Android.

## Fitur MVP
- Gerak karakter dengan WASD/panah dan tombol sentuh.
- Zombie mengejar dan menyerang pemain.
- Serangan jarak dekat.
- Loot kayu, makanan, air, dan scrap.
- Status HP, lapar, haus, stamina.
- Inventory, makan/minum, zona shelter untuk pemulihan HP.
- Tidak membutuhkan API, akun, internet, atau aset eksternal saat bermain.

## Build APK lewat GitHub Actions
1. Ekstrak ZIP ke folder proyek.
2. Push semua isi folder ke repository `Gesund-1/buildme` pada branch `main`.
3. Buka tab Actions.
4. Jalankan workflow **Build Last Shelter Android APK**.
5. Setelah sukses, unduh artifact **LastShelter-Android-APK**.
6. Ekstrak artifact lalu instal APK di Android.

Tidak membutuhkan Unity License atau secret Unity.

## Kontrol
- Desktop: WASD/panah untuk bergerak, Space menyerang, E mengambil loot, I membuka tas, F makan/minum.
- Android: D-pad, ATTACK, PICK UP, BAG, dan EAT/DRINK.

## Catatan
Ini adalah MVP playable berbasis bentuk/geometri 2D, bukan remake komersial penuh Last Shelter: Survival. Fitur lanjutan seperti crafting, bangun shelter, senjata jarak jauh, quest, save/load, NPC, boss, sprite art dan audio belum termasuk.
