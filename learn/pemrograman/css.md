<!-- Sumber: docs/pemrograman/css/materi.html -->

# CSS: Cascading Style Sheets

## 1. Pengertian

CSS mengatur presentasi halaman web, seperti warna, tipografi, jarak, tata letak, dan responsivitas. HTML membentuk struktur; CSS mengatur tampilan; JavaScript menambahkan perilaku interaktif.

## 2. Sintaks Dasar

```
p {
  color: #222;
  font-size: 1rem;
  line-height: 1.6;
}
```

Aturan terdiri atas selector dan deklarasi. Setiap deklarasi memiliki properti dan nilai.

## 3. Cara Memasang CSS

Inline memakai atribut `style`; internal memakai elemen `style`; eksternal memakai file `.css` yang dihubungkan dengan `link`. CSS eksternal umumnya lebih mudah dirawat.

## 4. Selector Dan Specificity

Selector elemen memilih tag; `.kelas` memilih class; `#id` memilih id; selector atribut dan pseudo-class seperti `:hover` memilih kondisi tertentu. Ketika aturan bertentangan, cascade, origin, importance, specificity, dan urutan sumber menentukan hasil. Hindari penggunaan `!important` tanpa alasan kuat.

## 5. Box Model

Setiap kotak memiliki content, padding, border, dan margin. `box-sizing: border-box` membuat ukuran yang ditetapkan mencakup padding dan border, sehingga perhitungan layout lebih mudah.

## 6. Layout

Flexbox cocok untuk tata letak satu dimensi; CSS Grid cocok untuk baris dan kolom dua dimensi. Properti penting meliputi `display`, `gap`, `justify-content`, `align-items`, `grid-template-columns`, dan `max-width`.

## 7. Responsive Design

Gunakan unit relatif seperti `%`, `rem`, `vw` secara tepat, gambar fleksibel, dan media query. Contoh:

```
.container { width: min(90%, 70rem); margin-inline: auto; }
@media (max-width: 600px) {
  .menu { flex-direction: column; }
}
```

## 8. Tipografi Dan Warna

Pilih ukuran teks yang terbaca, kontras warna yang memadai, jarak baris nyaman, dan font cadangan. Jangan menyampaikan informasi hanya melalui warna.

## 9. Debugging

Periksa ejaan selector/properti, kurung kurawal, urutan cascade, specificity, dan ukuran viewport. Gunakan Developer Tools browser untuk melihat aturan yang diterapkan.

## 10. Latihan

Buat stylesheet untuk halaman profil HTML: atur warna, font, kartu biodata, tombol, Flexbox/Grid, serta tampilan layar kecil.

## 8. Cascade, Inheritance, dan Specificity

Cascade menentukan deklarasi mana yang diterapkan ketika beberapa aturan cocok pada elemen yang sama. Perhatikan origin, importance, specificity, dan urutan aturan. Sebagian properti seperti color diwariskan, sedangkan margin umumnya tidak.

```
/* selector elemen */
p { color: #222; }
/* selector class */
.notice { color: navy; }
/* selector id */
#utama { color: darkgreen; }
```

## 9. Variabel CSS dan Fungsi

Custom properties menyimpan nilai yang dapat digunakan ulang. Deklarasikan biasanya pada :root lalu panggil dengan var(). Fungsi seperti calc(), min(), max(), dan clamp() membantu membuat ukuran fleksibel.

```
:root { --warna-utama: #2563eb; --jarak: 1rem; }
.button { background: var(--warna-utama); padding: var(--jarak); }
.title { font-size: clamp(1.4rem, 3vw, 2.4rem); }
```

## 10. Transisi dan Transformasi

transition mengatur perubahan nilai properti secara bertahap. transform dapat menggeser, memutar, atau mengubah skala elemen. Gunakan efek secukupnya dan pertimbangkan preferensi reduced motion pengguna.

```
.card { transition: transform .2s ease, box-shadow .2s ease; }
.card:hover { transform: translateY(-3px); }
```

## 11. Debugging CSS

- Periksa apakah file CSS berhasil dimuat.
- Pastikan selector benar-benar cocok dengan elemen.
- Periksa cascade dan specificity ketika aturan tertimpa.
- Gunakan developer tools browser untuk melihat computed styles.
- Uji layout pada ukuran layar yang berbeda.
