import sys
import time
from pathlib import Path
from collections import Counter

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system import gemind_native_v3 as neural
from system.gemind_tokenizer_v3 import BPETokenizer

LIMIT = 65536
CHUNK_STEPS = 5000
TOTAL_STEPS = 20000
LR = 0.003
SAMPLES = 2048

TOKENIZER_FILE = ROOT / "config/gemind_tokenizer_v3.json"
SOURCE_FILE = ROOT / "config/gemind_weights_v3_best.bin"
BEST_FILE = ROOT / "config/gemind_weights_v3_continue_best.bin"
FINAL_FILE = ROOT / "config/gemind_weights_v3_continue_20000.bin"

if not neural.AVAILABLE:
    raise SystemExit("Native v3 tidak tersedia: " + str(neural.LOAD_ERROR))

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

train_data = bytearray()
validation_data = bytearray()

for row in rows:
    text = " ".join((
        row["text"] or "",
        row["question"] or "",
        row["answer"] or "",
    )).strip()

    if not text:
        continue

    chunk = (text + "\\n").encode("utf-8")

    if int(row["id"]) % 10 == 0:
        validation_data.extend(chunk)
    else:
        train_data.extend(chunk)

train_tokens = tokenizer.encode(bytes(train_data[:LIMIT]))
validation_tokens = tokenizer.encode(bytes(validation_data))

available = len(validation_tokens) - 16
samples = min(SAMPLES, available)

positions = [
    16 + (i * available) // samples
    for i in range(samples)
]

print("Training tokens:", len(train_tokens))
print("Validation tokens:", len(validation_tokens))

if not neural.load(SOURCE_FILE):
    raise SystemExit("Gagal memuat checkpoint v3.1.")

print("Checkpoint dimuat:", SOURCE_FILE)

best_loss = neural.evaluate_tokens(
    validation_tokens,
    start=16,
    max_samples=samples,
)["loss"]

print("Validation awal:", best_loss)

started_total = time.perf_counter()

for step in range(CHUNK_STEPS, TOTAL_STEPS + 1, CHUNK_STEPS):
    started = time.perf_counter()

    train_loss = neural.train_tokens(
        train_tokens,
        steps=CHUNK_STEPS,
        learning_rate=LR,
    )

    result = neural.evaluate_tokens(
        validation_tokens,
        start=16,
        max_samples=samples,
    )

    prediction_counts = Counter()

    for pos in positions:
        context = validation_tokens[pos - 16:pos]
        probs = neural.predict_context(context)
        predicted = max(range(len(probs)), key=probs.__getitem__)
        prediction_counts[predicted] += 1

    print("\nCheckpoint tambahan:", step)
    print("Training loss:", train_loss)
    print("Validation:", result)
    print("Prediksi token unik:", len(prediction_counts))
    print("Prediksi teratas:", prediction_counts.most_common(5))
    print("Waktu:", round(time.perf_counter() - started, 2), "detik")

    if result["loss"] < best_loss:
        best_loss = result["loss"]
        if not neural.save(BEST_FILE):
            raise SystemExit("Gagal menyimpan best checkpoint.")
        print("Best checkpoint disimpan.")

    if not neural.save(FINAL_FILE):
        raise SystemExit("Gagal menyimpan final checkpoint.")

print("\n=== SELESAI ===")
print("Total langkah tambahan:", TOTAL_STEPS)
print("Best validation loss:", best_loss)
print("Waktu total:", round(time.perf_counter() - started_total, 2))
print("Best:", BEST_FILE)
print("Final:", FINAL_FILE)
