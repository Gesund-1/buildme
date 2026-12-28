<!-- Sumber: docs/pemrograman/html/materi.html -->

# HTML: HyperText Markup Language

## 1. Pengertian Dan Peran

HTML adalah bahasa markup untuk menyusun struktur dan makna konten halaman web. HTML bukan bahasa pemrograman untuk logika umum; browser membaca elemen HTML lalu membangun Document Object Model (DOM).

## 2. Dokumen Dasar

```
<!doctype html>
<html lang="id">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Halaman Pertama</title>
</head>
<body>
  <h1>Selamat Datang</h1>
  <p>Ini halaman web pertama saya.</p>
</body>
</html>
```

`doctype` menyatakan mode HTML modern; `head` berisi metadata; `body` berisi konten yang ditampilkan.

## 3. Elemen Dan Atribut

Elemen biasanya terdiri atas tag pembuka, isi, dan tag penutup. Atribut memberi informasi tambahan, misalnya `href` pada tautan dan `src` pada gambar. Gunakan tanda kutip untuk nilai atribut.

## 4. Elemen Semantik

Gunakan `header`, `nav`, `main`, `section`, `article`, `aside`, dan `footer` sesuai makna konten. Heading harus berurutan secara logis. Semantik membantu aksesibilitas, pemeliharaan, dan mesin pencari.

## 5. Teks, Tautan, Gambar, Dan Daftar

`h1`–`h6` untuk heading; `p` untuk paragraf; `a` untuk tautan; `img` untuk gambar dengan `alt` bermakna; `ul`/`ol` dan `li` untuk daftar. Teks alternatif menjelaskan fungsi atau isi gambar bagi pengguna pembaca layar.

## 6. Tabel Dan Formulir

Gunakan tabel untuk data tabular, bukan untuk tata letak. Formulir memakai `label`, `input`, `select`, `textarea`, dan `button`. Hubungkan `label` ke kontrol melalui `for` dan `id`; pilih tipe input yang sesuai.

## 7. Validasi Dan Aksesibilitas

Pastikan struktur valid, setiap input memiliki label, tautan memiliki tujuan jelas, urutan heading masuk akal, dan halaman dapat digunakan dengan keyboard. Jangan memakai elemen semantik hanya demi tampilan.

## 8. Contoh Formulir

```
<form action="/daftar" method="post">
  <label for="nama">Nama</label>
  <input id="nama" name="nama" required>
  <button type="submit">Kirim</button>
</form>
```

## 9. Latihan

Buat halaman profil siswa berisi judul, navigasi, foto dengan alt, biodata, daftar hobi, dan formulir kontak. Uji dengan browser dan periksa struktur HTML.

## 6. Formulir dan Validasi

Formulir mengumpulkan masukan pengguna. Elemen penting meliputi form, label, input, select, textarea, dan button. Pasangkan label dengan input menggunakan atribut for dan id agar mudah digunakan pembaca layar.

```
<form action="/daftar" method="post">
  <label for="nama">Nama:</label>
  <input id="nama" name="nama" required>
  <button type="submit">Kirim</button>
</form>
```

Atribut required, type="email", min, max, dan pattern membantu validasi di browser. Validasi sisi server tetap diperlukan karena validasi browser dapat dilewati.

## 7. Multimedia: Gambar, Audio, dan Video

Gunakan img dengan alt yang bermakna. Untuk video lokal gunakan video dengan controls dan source; tentukan type agar browser mengenali format media. Sediakan teks alternatif atau keterangan bila diperlukan.

```
<img src="media/foto.webp" alt="Contoh halaman web">
<video controls width="640">
  <source src="media/video.webm" type="video/webm">
  Browser tidak mendukung video.
</video>
```

## 8. Tabel Data

Tabel digunakan untuk data yang memiliki hubungan baris dan kolom. Gunakan caption, thead, tbody, th, dan td agar struktur tabel mudah dipahami. Jangan menggunakan tabel hanya untuk mengatur tata letak halaman.

```
<table>
  <caption>Nilai Siswa</caption>
  <thead><tr><th scope="col">Nama</th><th scope="col">Nilai</th></tr></thead>
  <tbody><tr><td>Ayu</td><td>90</td></tr></tbody>
</table>
```

## 9. Aksesibilitas dan Semantik

Pilih elemen berdasarkan maknanya: header, nav, main, section, article, aside, dan footer. Gunakan heading secara berurutan, teks tautan yang jelas, alt gambar, serta label formulir. Struktur semantik membantu teknologi bantu dan memudahkan pemeliharaan.

## 10. Praktik Terbaik

- Gunakan satu h1 utama untuk judul halaman dan susun subjudul secara logis.
- Pisahkan struktur HTML, aturan CSS, dan perilaku JavaScript.
- Gunakan nama file dan atribut yang jelas.
- Periksa halaman pada layar ponsel dan desktop.
- Uji tautan, formulir, media, dan aksesibilitas sebelum dipublikasikan.
