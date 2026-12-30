import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system.gemind_tokenizer_v3 import BPETokenizer
from system import gemind_native_v3 as neural

TOKENIZER_FILE = ROOT / "config/gemind_tokenizer_v3.json"
WEIGHTS_FILE = ROOT / "config/gemind_weights_v3_smoke.bin"

LIMIT = 65536

if not neural.AVAILABLE:
    raise SystemExit("Library v3 belum tersedia: " + str(neural.LOAD_ERROR))

tokenizer = BPETokenizer.load(TOKENIZER_FILE)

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
        row["answer"] or "",
    )).strip()


train_data = bytearray()
validation_data = bytearray()

for row in rows:
    text = make_document(row)

    if not text:
        continue

    chunk = (text + "\\n").encode("utf-8")

    if int(row["id"]) % 10 == 0:
        validation_data.extend(chunk)
    else:
        train_data.extend(chunk)

train_data = bytes(train_data[:LIMIT])
validation_data = bytes(validation_data)

train_tokens = tokenizer.encode(train_data)
validation_tokens = tokenizer.encode(validation_data)

print("=== DATA V3 ===")
print("Training bytes:", len(train_data))
print("Validation bytes:", len(validation_data))
print("Training tokens:", len(train_tokens))
print("Validation tokens:", len(validation_tokens))
print("Vocabulary:", tokenizer.vocab_size)

assert len(train_tokens) > 16
assert len(validation_tokens) > 16

print("\n=== INITIALIZE ===")
assert neural.initialize()
assert neural.ready()
print("Initialize: OK")

print("\n=== INITIAL EVALUATION ===")
initial = neural.evaluate_tokens(
    validation_tokens,
    start=16,
    max_samples=2048,
)
print(initial)

print("\n=== TRAIN SMOKE TEST ===")
smoke_data = train_tokens[:5000]

loss = neural.train_tokens(
    smoke_data,
    steps=1000,
    learning_rate=0.001,
)
print("Training loss:", loss)

print("\n=== POST TRAIN EVALUATION ===")
result = neural.evaluate_tokens(
    validation_tokens,
    start=16,
    max_samples=2048,
)
print(result)

print("\n=== SAVE / LOAD ===")
assert neural.save(WEIGHTS_FILE)
print("Save: OK")

assert neural.load(WEIGHTS_FILE)
print("Load: OK")
assert neural.ready()

print("\n=== GENERATION TEST ===")
prefix = "Apa itu Gemind?"
generated = neural.generate(
    prefix,
    max_tokens=40,
    temperature=0.8,
)
print("Prefix:", prefix)
print("Generated:", repr(generated))

print("\n=== FILE CHECK ===")
print("Weights:", WEIGHTS_FILE)
print("Weight bytes:", WEIGHTS_FILE.stat().st_size)

print("\nNeural v3 smoke test selesai.")
