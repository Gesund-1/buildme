import sys
import time
import math
from pathlib import Path
from collections import defaultdict, Counter

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system.gemind_tokenizer_v3 import BPETokenizer
from system import gemind_native_v3 as neural

LIMIT = 65536
STEPS = 5000
LR = 0.001
SAMPLES = 2048

TOKENIZER_FILE = ROOT / "config/gemind_tokenizer_v3.json"
WEIGHTS_FILE = ROOT / "config/gemind_weights_v3_experiment_5000.bin"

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

train_data = bytes(train_data[:LIMIT])
validation_data = bytes(validation_data)

train_tokens = tokenizer.encode(train_data)
validation_tokens = tokenizer.encode(validation_data)

print("=== DATASET ===")
print("Training tokens:", len(train_tokens))
print("Validation tokens:", len(validation_tokens))

# Baseline unigram dan bigram dengan smoothing.
print("\n=== BASELINE ===")

vocab_size = tokenizer.vocab_size
unigram = Counter(train_tokens)
bigram = defaultdict(Counter)

for a, b in zip(train_tokens, train_tokens[1:]):
    bigram[a][b] += 1

def evaluate_baseline(mode):
    total_loss = 0.0
    correct = 0
    count = 0

    for pos in range(16, min(
        len(validation_tokens),
        16 + SAMPLES
    )):
        target = validation_tokens[pos]

        if mode == "unigram":
            counts = unigram
        else:
            counts = bigram.get(validation_tokens[pos - 1], {})

        total = sum(counts.values()) + vocab_size
        probability = (counts.get(target, 0) + 1) / total

        predicted = max(
            range(vocab_size),
            key=lambda token: counts.get(token, 0)
        )

        total_loss -= math.log(probability)
        correct += predicted == target
        count += 1

    return {
        "loss": total_loss / count,
        "accuracy_percent": correct / count * 100,
        "samples": count,
    }

print("Unigram:", evaluate_baseline("unigram"))
print("Bigram:", evaluate_baseline("bigram"))

# Neural v3.
print("\n=== NEURAL V3 ===")

assert neural.initialize()

before = neural.evaluate_tokens(
    validation_tokens,
    start=16,
    max_samples=SAMPLES,
)

print("Sebelum training:", before)

started = time.perf_counter()

training_loss = neural.train_tokens(
    train_tokens,
    steps=STEPS,
    learning_rate=LR,
)

elapsed = time.perf_counter() - started

after = neural.evaluate_tokens(
    validation_tokens,
    start=16,
    max_samples=SAMPLES,
)

print("Training loss:", training_loss)
print("Waktu training:", round(elapsed, 2), "detik")
print("Sesudah training:", after)

assert neural.save(WEIGHTS_FILE)

print("\n=== HASIL EKSPERIMEN ===")
print("Weights:", WEIGHTS_FILE)
print("Ukuran:", WEIGHTS_FILE.stat().st_size)
print("Save: OK")
print("Training selesai.")
