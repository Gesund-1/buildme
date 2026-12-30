import sys
import math
from pathlib import Path
from collections import Counter, defaultdict

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system import gemind_native as native

LIMIT = 65536
SAMPLES = 8192
WEIGHTS = "config/gemind_weights_experiment_50000.bin"

db = engine.connect()
try:
    rows = db.execute("""
        SELECT text, question, answer
        FROM docs ORDER BY id ASC
    """).fetchall()
finally:
    db.close()

data = bytearray()

for row in rows:
    text = " ".join((
        row["text"] or "",
        row["question"] or "",
        row["answer"] or ""
    )).strip()

    if text:
        data.extend((text + "\\n").encode("utf-8"))

if len(data) <= LIMIT + 8:
    raise SystemExit("Validation tidak mencukupi.")

train = data[:LIMIT]
positions = [
    LIMIT + (i * (len(data) - LIMIT)) // SAMPLES
    for i in range(SAMPLES)
]

counts = Counter(train)
majority = counts.most_common(1)[0][0]

pairs = defaultdict(Counter)
for i in range(len(train) - 1):
    pairs[train[i]][train[i + 1]] += 1

# Add-one smoothing agar probabilitas tidak nol.
majority_loss = 0.0
bigram_loss = 0.0
majority_correct = 0
bigram_correct = 0

for pos in positions:
    target = data[pos]
    previous = data[pos - 1]

    majority_prob = counts[target] / len(train)
    majority_loss -= math.log(max(majority_prob, 1e-12))
    majority_correct += target == majority

    context = pairs[previous]
    total = sum(context.values())
    probability = (context[target] + 1) / (total + 256)

    bigram_loss -= math.log(probability)

    prediction = (
        context.most_common(1)[0][0]
        if context else majority
    )
    bigram_correct += target == prediction

majority_loss /= SAMPLES
bigram_loss /= SAMPLES

if not native.load(WEIGHTS):
    raise SystemExit("Gagal memuat bobot eksperimen.")

neural = native.evaluate(data, LIMIT, SAMPLES)

print("=== PERBANDINGAN LENGKAP ===")
print("Sampel:", SAMPLES)
print()
print("Majority")
print("  Accuracy:", majority_correct / SAMPLES * 100)
print("  Loss:", majority_loss)
print()
print("Bigram")
print("  Accuracy:", bigram_correct / SAMPLES * 100)
print("  Loss:", bigram_loss)
print()
print("Neural")
print("  Accuracy:", neural["accuracy_percent"])
print("  Loss:", neural["loss"])
