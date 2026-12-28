<!-- Sumber: docs/informatika/algoritma/materi.html -->

# Algoritma

## Pengertian

Pengertian Algoritma

Algoritma adalah kumpulan instruksi terstruktur dan terbatas yang dapat diterapkan di program komputer, digunakan untuk menyelesaikan permasalahan komputasi tertentu. Dalam bahasa sederhana, algoritma adalah sekumpulan instruksi yang jika dijalankan dapat menyelesaikan suatu tugas — ibarat "resep" untuk menyelesaikan masalah.

Algoritma merupakan hasil dari proses berpikir komputasional, sehingga pembuatannya memerlukan orang yang mampu berpikir komputasional. Penyusunan algoritma diawali dengan menganalisis masalah (teknik abstraksi dan dekomposisi), mengenali pola dari masalah sejenis, lalu merepresentasikan algoritma dalam bentuk sederhana dan mudah dipahami.

## Fungsi

Fungsi Algoritma

Algoritma berfungsi membantu programmer ketika menulis kode agar merancang kode yang efektif, efisien, dan mudah dipahami. Secara rinci:

· Menyederhanakan program komputasi yang rumit agar lebih sederhana, mudah dipahami, efektif, dan efisien.
· Mempermudah penemuan masalah program sehingga bisa segera diatasi.
· Mempermudah proses modifikasi karena tidak memerlukan perubahan pada seluruh modul, tetapi yang berhubungan saja.
· Meringankan permasalahan kompleks dan mengurangi kesalahan perhitungan matematis program.
· Mempermudah proses pengembangan program karena sudah mengandung script.
· Mempermudah proses penulisan kembali program.

## Ciri

Ciri-Ciri Algoritma

1. Terbatas (finiteness) – algoritma harus dibuat dengan batas yang jelas sebagai akhirnya.
2. Jelas (definiteness) – penulisan instruksi wajib jelas agar tidak ambigu.
3. Input – algoritma dimulai dengan proses input.
4. Output – algoritma menghasilkan output tertentu.
5. Umum (generality) – algoritma bisa dipakai untuk menyelesaikan sejumlah permasalahan yang serupa.
6. Efektivitas – algoritma tersusun atas langkah yang logis, efektif, serta bisa dijalankan secara jelas.

## Struktur

Unsur Dasar atau Struktur Algoritma

1. Urutan (Sequence) – program dikerjakan lewat tahapan berurutan; perintah diberikan secara berurutan dari baris awal sampai akhir.
2. Pemilihan (Selection) – memerlukan suatu kondisi khusus; diperlukan pengujian kondisi sebelum menentukan perubahan baris.
3. Pengulangan (Repetition) – programmer bisa merombak program sebanyak beberapa kali di suatu baris.

## Representasi Dan Pengujian Algoritma

### Bentuk Representasi

1. **Deskripsi naratif:** langkah dijelaskan menggunakan kalimat.
2. **Pseudocode:** langkah ditulis menyerupai kode, tetapi tidak terikat sintaks bahasa tertentu.
3. **Flowchart:** alur digambarkan menggunakan simbol standar, seperti oval untuk mulai/selesai, persegi panjang untuk proses, jajar genjang untuk input/output, dan belah ketupat untuk keputusan.

### Contoh Pseudocode

```
MULAI
  INPUT nilai
  JIKA nilai >= 75 MAKA
    OUTPUT "Lulus"
  JIKA TIDAK
    OUTPUT "Belum lulus"
  AKHIR JIKA
SELESAI
```

Algoritma menerima nilai, memeriksa kondisi, lalu menampilkan keluaran sesuai hasil perbandingan.

### Pengujian

Uji algoritma dengan beberapa data: nilai di bawah 75, tepat 75, dan di atas 75. Pengujian pada batas kondisi membantu menemukan kesalahan logika. Pastikan setiap jalur menghasilkan keluaran yang benar.

### Efisiensi

Algoritma yang benar harus menghasilkan keluaran sesuai tujuan. Efisiensi juga dipertimbangkan, misalnya jumlah langkah, penggunaan memori, dan waktu eksekusi. Algoritma paling singkat belum tentu paling mudah dipahami atau paling efisien.

### Latihan

1. Apa perbedaan pseudocode dan flowchart?
2. Sebutkan tiga struktur dasar algoritma.
3. Mengapa nilai batas perlu diuji? **Kunci ringkas:** Pseudocode berupa langkah tertulis mirip kode, flowchart berupa diagram; sequence, selection, repetition; nilai batas menguji ketepatan kondisi.

## Pendalaman Algoritma Dan Pemecahan Masalah

### Dekomposisi Dan Abstraksi

Dekomposisi yaiku mecah masalah gedhe dadi tugas cilik. Abstraksi milih informasi sing penting lan nyingkirake rincian sing ora dibutuhake. Pangenalan pola mbantu nemokake kesamaan antarane masalah.

### Struktur Kendali

Urutan (sequence) nglakokake instruksi miturut susunan; percabangan (selection) milih tindakan adhedhasar kondisi; perulangan (iteration) mbaleni langkah nganti kondisi tartamtu.

### Contoh Pseudocode

```
INPUT nilai
IF nilai >= 75 THEN
  OUTPUT "Lulus"
ELSE
  OUTPUT "Perlu remedial"
END IF
```

### Pengujian Dan Perbaikan

Uji kasus normal, batas, input salah, lan kondisi khusus. Telusuri nilai variabel langkah demi langkah. Kesalahan sintaks yaiku aturan penulisan; kesalahan logika yaiku program mlaku nanging asil salah; kesalahan runtime muncul nalika program dieksekusi.

### Kompleksitas Dasar

Waktu eksekusi dipengaruhi jumlah operasi dan ukuran input. Notasi Big-O menggambarkan pertumbuhan kebutuhan sumber daya, bukan waktu pasti pada satu perangkat. Contoh umum: O(1), O(n), O(n log n), dan O(n²).

### Latihan

Buat algoritma menghitung rata-rata tiga nilai, tentukan input-proses-output, tulis pseudocode, dan uji dengan nilai 70, 80, 90.
