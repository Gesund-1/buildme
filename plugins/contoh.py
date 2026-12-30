"""Contoh plugin lokal Gemind."""


def register(registry):

    def cocok(query):
        q = query.lower()

        return (
            "berapa menit dalam satu jam" in q
            or "menit per jam" in q
        )

    def jalankan(query):
        return "1 jam = 60 menit."

    registry.add(
        name="contoh_konversi_waktu",
        description="Konversi waktu",
        handler=jalankan,
        matcher=cocok
    )
