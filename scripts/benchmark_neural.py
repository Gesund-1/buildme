import sys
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
    raise SystemExit("Dataset validation tidak cukup.")

positions = [
    LIMIT + (i * (len(data) - LIMIT)) // SAMPLES
    for i in range(SAMPLES)
]

train = data[:LIMIT]
counts = Counter(train)
majority = counts.most_common(1)[0][0]

pairs = defaultdict(Counter)
for i in range(len(train) - 1):
    pairs[train[i]][train[i + 1]] += 1

majority_correct = 0
bigram_correct = 0

for pos in positions:
    target = data[pos]
    previous = data[pos - 1]

    majority_correct += target == majority

    prediction = (
        pairs[previous].most_common(1)[0][0]
        if previous in pairs else majority
    )
    bigram_correct += target == prediction

if not native.AVAILABLE:
    raise SystemExit("Native library tidak tersedia.")

if not native.load(WEIGHTS):
    raise SystemExit("Gagal memuat bobot eksperimen.")

result = native.evaluate(
    data,
    LIMIT,
    SAMPLES
)

print("=== BENCHMARK 8192 ===")
print("Majority:", round(majority_correct / SAMPLES * 100, 4), "%")
print("Bigram:", round(bigram_correct / SAMPLES * 100, 4), "%")
print("Neural:", result)

print("\n=== GENERATION ===")
generated = native.generate("Gemind AI", 80)
print(repr(generated))
print(generated.decode("utf-8", errors="replace"))
