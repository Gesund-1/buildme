import sys
import math
from pathlib import Path
from collections import Counter, defaultdict

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system import gemind_native_v3 as neural
from system.gemind_tokenizer_v3 import BPETokenizer

LIMIT = 65536
SAMPLES = 2048
CONTEXT = 16

TOKENIZER_FILE = ROOT / "config/gemind_tokenizer_v3.json"
WEIGHTS_FILE = ROOT / "config/gemind_weights_v3_best.bin"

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

available = len(validation_tokens) - CONTEXT
samples = min(SAMPLES, available)

if samples <= 0:
    raise SystemExit("Data validasi tidak cukup.")

positions = [
    CONTEXT + (i * available) // samples
    for i in range(samples)
]

unigram = Counter(train_tokens)
bigram = defaultdict(Counter)

for a, b in zip(train_tokens, train_tokens[1:]):
    bigram[a][b] += 1

global_prediction = min(
    range(tokenizer.vocab_size),
    key=lambda token: (-unigram.get(token, 0), token)
)

if not neural.load(WEIGHTS_FILE):
    raise SystemExit("Gagal memuat bobot: " + str(WEIGHTS_FILE))

print("=== DATA ===")
print("Training tokens:", len(train_tokens))
print("Validation tokens:", len(validation_tokens))
print("Samples:", samples)
print("Weights:", WEIGHTS_FILE)

uni_correct = 0
bi_correct = 0
neural_correct = 0

uni_loss = 0.0
bi_loss = 0.0
neural_loss = 0.0

prediction_counts = Counter()
target_counts = Counter()
probability_sums = []
neural_entropy = 0.0

uni_total = len(train_tokens) + tokenizer.vocab_size

for pos in positions:
    target = validation_tokens[pos]
    previous = validation_tokens[pos - 1]

    # Unigram dengan Laplace smoothing.
    uni_prob = (
        unigram.get(target, 0) + 1
    ) / uni_total

    uni_pred = global_prediction

    # Bigram dengan fallback ke unigram bila konteks belum dikenal.
    counts = bigram.get(previous, {})
    bi_total = sum(counts.values()) + tokenizer.vocab_size

    if counts:
        bi_pred = min(
            range(tokenizer.vocab_size),
            key=lambda token: (-counts.get(token, 0), token)
        )
    else:
        bi_pred = global_prediction

    bi_prob = (
        counts.get(target, 0) + 1
    ) / bi_total

    context = validation_tokens[pos - CONTEXT:pos]
    probs = neural.predict_context(context)

    total_prob = sum(probs)
    if not math.isfinite(total_prob) or abs(total_prob - 1.0) > 0.01:
        raise SystemExit(
            "Distribusi probabilitas tidak normal pada posisi " + str(pos)
        )

    predicted = max(range(len(probs)), key=probs.__getitem__)
    target_prob = max(probs[target], 1e-12)

    uni_loss -= math.log(uni_prob)
    bi_loss -= math.log(bi_prob)
    neural_loss -= math.log(target_prob)

    uni_correct += uni_pred == target
    bi_correct += bi_pred == target
    neural_correct += predicted == target

    prediction_counts[predicted] += 1
    target_counts[target] += 1

    probability_sums.append(total_prob)

    neural_entropy -= sum(
        p * math.log(max(p, 1e-12))
        for p in probs
    )

print("\n=== PERBANDINGAN ===")
print("Unigram loss:", uni_loss / samples)
print("Bigram loss:", bi_loss / samples)
print("Neural loss:", neural_loss / samples)

print("Unigram accuracy:", uni_correct / samples * 100)
print("Bigram accuracy:", bi_correct / samples * 100)
print("Neural accuracy:", neural_correct / samples * 100)

print("\n=== DISTRIBUSI PREDIKSI NEURAL ===")
print("Jumlah token prediksi unik:", len(prediction_counts))
print("Jumlah token target unik:", len(target_counts))
print("Token prediksi terbanyak:", prediction_counts.most_common(10))

print("\n=== TOKEN PREDIKSI TERATAS ===")
for token, count in prediction_counts.most_common(15):
    raw = tokenizer.decode([token])
    decoded = raw.decode("utf-8", errors="replace")
    print(
        "ID:", token,
        "| jumlah:", count,
        "| persen:", round(count / samples * 100, 2),
        "| token:", repr(decoded)
    )

print("\n=== DISTRIBUSI PROBABILITAS ===")
print("Rata-rata jumlah probabilitas:", sum(probability_sums) / samples)
print("Rata-rata entropy:", neural_entropy / samples)
print("Prediksi paling dominan:", prediction_counts.most_common(1))

print("\nDiagnostik selesai.")
