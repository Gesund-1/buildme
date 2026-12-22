# Finance Manager — Android Kotlin

Konversi plugin Finance Manager MySuite menjadi aplikasi Android berbasis Kotlin + WebView lokal offline. Semua modul asli dipertahankan: dashboard, pencatatan manual, tabel transaksi, pencarian/filter, edit/hapus, impor/ekspor Excel, ekspor CSV, analitik pemasukan/pengeluaran/tabungan/utang, budget harian/mingguan/bulanan, log aktivitas, dan tema. Penyimpanan tetap lokal di WebView localStorage.

## Build lewat GitHub Actions
1. Buat repository GitHub kosong.
2. Ekstrak ZIP, lalu push seluruh isi folder ini ke branch `main`.
3. Buka tab **Actions** → workflow **Build Finance Manager APK** → **Run workflow** (atau tunggu push selesai).
4. Buka hasil run → **Artifacts** → unduh `FinanceManager-debug-apk`.

## Build lokal
Butuh JDK 17 dan Gradle 8.9+. Jalankan `gradle assembleDebug`. APK: `app/build/outputs/apk/debug/app-debug.apk`.

## Izin Android
Aplikasi meminta izin notifikasi hanya setelah tombol **Aktifkan notifikasi** ditekan. Pemilihan file impor memakai Android document picker; ekspor diunduh ke folder Downloads lewat DownloadManager. Tidak meminta akses kontak, SMS, lokasi, mikrofon, kamera, atau seluruh penyimpanan karena fitur Finance Manager tidak membutuhkannya.

## Privasi & catatan
Data transaksi disimpan lokal pada penyimpanan WebView dan tidak dikirim ke server. Hapus data aplikasi dapat menghapus data keuangan; ekspor backup secara berkala. Versi ini membungkus mesin fitur asli agar perilaku/format data tetap kompatibel, bukan menulis ulang aturan transaksi.


## Build compatibility

Java and Kotlin compilation targets are both configured to JVM 17. The GitHub Actions workflow installs JDK 17 and runs `gradle assembleDebug`.
