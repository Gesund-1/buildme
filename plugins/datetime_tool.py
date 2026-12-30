"""Tanggal, kalender, dan selisih hari."""
import datetime as dt
import re

def register(registry):
    def matcher(query):
        q = query.lower()
        return (
            "hari apa tanggal" in q
            or "tanggal berapa" in q
            or "berapa hari lagi" in q
            or "berapa hari sejak" in q
            or "selisih hari" in q
        )

    def handler(query):
        q = query.lower()
        today = dt.date.today()

        if "berapa hari lagi" in q:
            m = re.search(r"(\d{1,2})[-/](\d{1,2})[-/](\d{4})", q)
            if not m:
                return "Gunakan format tanggal DD-MM-YYYY."
            target = dt.date(int(m.group(3)), int(m.group(2)), int(m.group(1)))
            days = (target - today).days
            return f"Menuju {target.strftime('%d-%m-%Y')} tersisa {days} hari." if days >= 0 else f"Tanggal tersebut sudah lewat {abs(days)} hari."

        if "hari apa tanggal" in q:
            m = re.search(r"(\d{1,2})[-/](\d{1,2})[-/](\d{4})", q)
            if not m:
                return "Gunakan format tanggal DD-MM-YYYY."
            target = dt.date(int(m.group(3)), int(m.group(2)), int(m.group(1)))
            names = ["Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu", "Minggu"]
            return f"{target.strftime('%d-%m-%Y')} adalah hari {names[target.weekday()]}."

        if "tanggal berapa" in q:
            return today.strftime("Tanggal sekarang %d-%m-%Y.")

        if "selisih hari" in q or "berapa hari sejak" in q:
            dates = re.findall(r"(\d{1,2})[-/](\d{1,2})[-/](\d{4})", q)
            if len(dates) < 2:
                return "Masukkan dua tanggal dengan format DD-MM-YYYY."
            parsed = [
                dt.date(int(y), int(m), int(d))
                for d, m, y in dates[:2]
            ]
            return f"Selisih kedua tanggal adalah {abs((parsed[1] - parsed[0]).days)} hari."

        return "Perintah tanggal tidak dikenali."

    registry.add(
        name="datetime_pro",
        description="Kalender, nama hari, dan perhitungan selisih tanggal.",
        handler=handler,
        matcher=matcher
    )
