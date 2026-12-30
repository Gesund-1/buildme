import sys
import time
import math
from pathlib import Path
from collections import Counter, defaultdict

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system.gemind_tokenizer_v3 import BPETokenizer
from system import gemind_native_v3 as neural

LIMIT = 65536
CHUNK_STEPS = 5000
TOTAL_STEPS = 20000
LR = 0.003
SAMPLES = 2048

TOKENIZER_FILE = ROOT / "config/gemind_tokenizer_v3.json"
BEST_FILE = ROOT / "config/gemind_weights_v3_best.bin"
FINAL_FILE = ROOT / "config/gemind_weights_v3_20000.bin"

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

print("Training tokens:", len(train_tokens))
print("Validation tokens:", len(validation_tokens))

# Posisi sampel harus sama dengan native evaluate().
available = len(validation_tokens) - 16
sample_positions = [
    16 + (i * available) // SAMPLES
    for i in range(SAMPLES)
]

unigram = Counter(train_tokens)
bigram = defaultdict(Counter)

for a, b in zip(train_tokens, train_tokens[1:]):
    bigram[a][b] += 1

def baseline():
    total_uni = 0.0
    total_bi = 0.0
    correct_uni = 0
    correct_bi = 0

    for pos in sample_positions:
        target = validation_tokens[pos]
        previous = validation_tokens[pos - 1]

        uni_total = sum(unigram.values()) + tokenizer.vocab_size
        uni_prob = (
            unigram.get(target, 0) + 1
        ) / uni_total

        bi_counts = bigram.get(previous, {})
        bi_total = sum(bi_counts.values()) + tokenizer.vocab_size
        bi_prob = (
            bi_counts.get(target, 0) + 1
        ) / bi_total

        uni_prediction = max(
            range(tokenizer.vocab_size),
            key=lambda token: unigram.get(token, 0)
        )

        bi_prediction = max(
            range(tokenizer.vocab_size),
            key=lambda token: bi_counts.get(token, 0)
        )

        total_uni -= math.log(uni_prob)
        total_bi -= math.log(bi_prob)

        correct_uni += uni_prediction == target
        correct_bi += bi_prediction == target

    return {
        "unigram_loss": total_uni / SAMPLES,
        "unigram_accuracy": correct_uni / SAMPLES * 100,
        "bigram_loss": total_bi / SAMPLES,
        "bigram_accuracy": correct_bi / SAMPLES * 100,
        "samples": SAMPLES,
    }

print("\n=== BASELINE SETARA ===")
print(baseline())

assert neural.initialize()

best_loss = float("inf")
total_started = time.perf_counter()

print("\n=== TRAINING CHECKPOINT ===")

for step in range(CHUNK_STEPS, TOTAL_STEPS + 1, CHUNK_STEPS):
    started = time.perf_counter()

    loss = neural.train_tokens(
        train_tokens,
        steps=CHUNK_STEPS,
        learning_rate=LR,
    )

    elapsed = time.perf_counter() - started

    result = neural.evaluate_tokens(
        validation_tokens,
        start=16,
        max_samples=SAMPLES,
    )

    print("\nCheckpoint:", step)
    print("Training loss:", loss)
    print("Validation:", result)
    print("Waktu segmen:", round(elapsed, 2), "detik")

    if result["loss"] < best_loss:
        best_loss = result["loss"]
        assert neural.save(BEST_FILE)
        print("Best weights disimpan:", BEST_FILE)

    assert neural.save(FINAL_FILE)

total_elapsed = time.perf_counter() - total_started

print("\n=== SELESAI ===")
print("Total langkah:", TOTAL_STEPS)
print("Waktu total:", round(total_elapsed, 2), "detik")
print("Best validation loss:", best_loss)
print("Best weights:", BEST_FILE)
print("Final weights:", FINAL_FILE)
