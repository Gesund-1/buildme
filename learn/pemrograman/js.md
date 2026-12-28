<!-- Sumber: docs/pemrograman/js/materi.html -->

# JavaScript: Dasar Pemrograman Web

## 1. Pengertian Dan Peran

JavaScript adalah bahasa pemrograman yang dapat berjalan di browser dan lingkungan lain. Di web, JavaScript mengubah DOM, merespons peristiwa, memvalidasi input, dan berkomunikasi dengan layanan melalui API.

## 2. Menambahkan JavaScript

File eksternal dapat dipanggil dengan `<script src="app.js" defer></script>`. `defer` menjalankan skrip setelah dokumen selesai diparsing. Hindari menulis logika besar langsung di atribut HTML.

## 3. Variabel Dan Tipe Data

Gunakan `const` untuk binding yang tidak akan ditugaskan ulang dan `let` bila nilainya perlu berubah. Tipe dasar meliputi string, number, boolean, null, undefined, bigint, dan symbol; object mencakup array dan objek biasa.

```
const nama = "Ayu";
let nilai = 80;
const lulus = nilai >= 75;
```

## 4. Operator Dan Percabangan

Operator aritmetika, perbandingan, logika, dan assignment membentuk ekspresi. Gunakan `===` untuk perbandingan ketat. `if/else` dan `switch` memilih alur berdasarkan kondisi.

## 5. Perulangan Dan Fungsi

`for`, `while`, dan `for...of` mengulang pekerjaan. Fungsi mengemas tugas yang dapat digunakan kembali dan dapat menerima parameter serta mengembalikan nilai.

```
function rataRata(a, b, c) {
  return (a + b + c) / 3;
}
```

## 6. Array Dan Object

Array menyimpan urutan nilai; object menyimpan pasangan properti dan nilai. Metode seperti `map`, `filter`, dan `find` membantu mengolah array tanpa selalu menggunakan perulangan manual.

## 7. DOM Dan Event

Pilih elemen dengan `querySelector`, ubah teks dengan `textContent`, dan dengarkan tindakan pengguna dengan `addEventListener`. Hindari memasukkan teks pengguna melalui `innerHTML` tanpa sanitasi karena dapat membuka celah injeksi.

```
const tombol = document.querySelector("#tombol");
tombol.addEventListener("click", () => {
  document.querySelector("#pesan").textContent = "Tombol diklik";
});
```

## 8. Asynchronous JavaScript

Promise mewakili hasil operasi yang selesai kemudian. `async/await` membuat alur asynchronous lebih mudah dibaca. Tangani kegagalan dengan `try/catch`; periksa status respons saat memakai `fetch`.

## 9. Debugging Dan Praktik Aman

Gunakan console, breakpoint, dan pesan error. Validasi input di sisi server juga diperlukan; validasi browser tidak cukup untuk keamanan. Jangan menyimpan kata sandi atau kunci rahasia di kode frontend.

## 10. Latihan

Buat penghitung nilai dengan input angka, tombol hitung, validasi rentang 0–100, dan pesan hasil. Pisahkan HTML, CSS, dan JavaScript.

## 8. DOM dan Manipulasi Halaman

Document Object Model (DOM) merepresentasikan dokumen sebagai struktur objek. JavaScript dapat memilih elemen, membaca atau mengubah teks, atribut, dan class. Gunakan textContent untuk memasukkan teks biasa dari pengguna.

```
const judul = document.querySelector("#judul");
judul.textContent = "Materi JavaScript";
judul.classList.add("aktif");
```

## 9. Event dan Interaksi

Event adalah kejadian seperti click, input, submit, dan keydown. addEventListener memasang fungsi yang dijalankan ketika event terjadi. Untuk formulir, cegah pengiriman jika data belum valid.

```
const tombol = document.querySelector("#tombol");
tombol.addEventListener("click", () => {
  console.log("Tombol ditekan");
});
```

## 10. Array, Object, dan Pengolahan Data

Array menyimpan kumpulan nilai berurutan. map menghasilkan array baru, filter memilih elemen yang memenuhi kondisi, dan find mengambil elemen pertama yang cocok. Object menyimpan data dalam pasangan key dan value.

```
const nilai = [70, 85, 90];
const lulus = nilai.filter(n => n >= 75);
const duaKali = nilai.map(n => n * 2);
```

## 11. Asynchronous JavaScript dan Fetch

Operasi asynchronous tidak harus menghentikan seluruh alur program sambil menunggu hasil. Promise merepresentasikan hasil yang tersedia kemudian. async/await membuat kode asynchronous lebih mudah dibaca. Periksa response.ok dan tangani kesalahan jaringan.

```
async function ambilData() {
  try {
    const response = await fetch("/api/data");
    if (!response.ok) throw new Error("Permintaan gagal");
    const data = await response.json();
    console.log(data);
  } catch (error) {
    console.error(error);
  }
}
```

## 12. Praktik Terbaik dan Keamanan

- Gunakan const secara default dan let ketika nilai perlu ditugaskan ulang.
- Gunakan === untuk perbandingan ketat.
- Pisahkan kode ke fungsi kecil dengan nama yang jelas.
- Jangan memasukkan input pengguna ke innerHTML tanpa sanitasi.
- Tangani error dan uji kasus data kosong atau tidak valid.
