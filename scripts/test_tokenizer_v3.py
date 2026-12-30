import sys
import shutil
from pathlib import Path
from datetime import datetime

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system.gemind_tokenizer_v3 import BPETokenizer

LIMIT = 65536
VOCAB_SIZE = 512

OUTPUT = ROOT / "config/gemind_tokenizer_v3.json"

db = engine.connect()

try:
    rows = db.execute("""
        SELECT id, text, question, answer
        FROM docs
        ORDER BY id ASC
    """).fetchall()
finally:
    db.close()


def make_document(row):
    return " ".join((
        row["text"] or "",
        row["question"] or "",
        row["answer"] or ""
    )).strip()


train_data = bytearray()
validation_data = bytearray()

train_docs = 0
validation_docs = 0

for row in rows:
    text = make_document(row)

    if not text:
        continue

    # Delimiter dipertahankan sama dengan eksperimen sebelumnya.
    chunk = (text + "\\n").encode("utf-8")

    if int(row["id"]) % 10 == 0:
        validation_data.extend(chunk)
        validation_docs += 1
    else:
        train_data.extend(chunk)
        train_docs += 1

if len(train_data) <= LIMIT:
    raise SystemExit("Data training kurang dari batas 65.536 byte.")

if not validation_data:
    raise SystemExit("Dokumen validasi kosong.")

# Batasi training agar sesuai eksperimen v1/v2.
train_data = bytes(train_data[:LIMIT])
validation_data = bytes(validation_data)

print("=== DATASET V3 ===")
print("Total dokumen:", len(rows))
print("Dokumen training:", train_docs)
print("Dokumen validasi:", validation_docs)
print("Training bytes:", len(train_data))
print("Validation bytes:", len(validation_data))

print("\n=== TRAIN BPE ===")

tokenizer = BPETokenizer.train(
    train_data,
    vocab_size=VOCAB_SIZE
)

train_tokens = tokenizer.encode(train_data)
validation_tokens = tokenizer.encode(validation_data)

# Verifikasi lossless.
assert tokenizer.decode(train_tokens) == train_data
assert tokenizer.decode(validation_tokens) == validation_data

print("\n=== HASIL TOKENIZER ===")
print("Vocabulary:", tokenizer.vocab_size)
print("Training tokens:", len(train_tokens))
print("Validation tokens:", len(validation_tokens))
print(
    "Rasio kompresi training:",
    round(len(train_data) / len(train_tokens), 4)
)
print(
    "Rasio kompresi validation:",
    round(len(validation_data) / len(validation_tokens), 4)
)
print(
    "Roundtrip training:",
    tokenizer.decode(train_tokens) == train_data
)
print(
    "Roundtrip validation:",
    tokenizer.decode(validation_tokens) == validation_data
)

if OUTPUT.exists():
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    backup = (
        ROOT / "backup/neural-v3" /
        f"tokenizer_previous_{timestamp}.json"
    )
    backup.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(OUTPUT, backup)
    print("Backup tokenizer sebelumnya:", backup)

tokenizer.save(OUTPUT)

# Tes pemuatan ulang.
loaded = BPETokenizer.load(OUTPUT)
assert loaded.decode(loaded.encode(validation_data)) == validation_data

print("\nTokenizer tersimpan:", OUTPUT)
print("Reload test: OK")
print("Tahap tokenizer selesai.")
