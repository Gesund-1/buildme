import math
import shutil
import sys
from pathlib import Path
from datetime import datetime

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system import gemind_native as native

LIMIT = 65536
TOTAL_STEPS = 50000
BATCH_STEPS = 1000
LEARNING_RATE = 0.001
MAX_SAMPLES = 2048

weights = Path("config/gemind_weights.bin")
if not weights.exists():
    raise SystemExit("Bobot utama tidak ditemukan.")

if not native.AVAILABLE:
    raise SystemExit(f"Native tidak tersedia: {native.LOAD_ERROR}")

stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
folder = Path("backup/neural-experiments") / stamp
folder.mkdir(parents=True, exist_ok=True)

original = folder / "weights_original.bin"
best = folder / "weights_best.bin"
output = Path("config/gemind_weights_experiment_50000.bin")

shutil.copy2(weights, original)

db = engine.connect()
try:
    rows = db.execute("""
        SELECT text, question, answer
        FROM docs
        ORDER BY id ASC
    """).fetchall()
finally:
    db.close()

full = bytearray()

for row in rows:
    text = " ".join((
        row["text"] or "",
        row["question"] or "",
        row["answer"] or ""
    )).strip()

    if text:
        full.extend((text + "\\n").encode("utf-8"))

if len(full) <= LIMIT + 8:
    raise SystemExit("Data validation tidak mencukupi.")

train_data = bytes(full[:LIMIT])

def evaluate():
    return native.evaluate(
        full,
        start=LIMIT,
        max_samples=MAX_SAMPLES
    )

print("Memuat bobot awal...")
if not native.load(str(original)):
    raise SystemExit("Gagal memuat bobot awal.")

initial = evaluate()
best_loss = initial["loss"]

print("\n=== VALIDATION AWAL ===")
print(initial)

if not math.isfinite(best_loss):
    raise SystemExit("Validation awal tidak valid.")

if not native.save(str(best)):
    raise SystemExit("Gagal menyimpan checkpoint awal.")

completed = 0

print("\n=== TRAINING 50.000 LANGKAH ===")

while completed < TOTAL_STEPS:
    steps = min(BATCH_STEPS, TOTAL_STEPS - completed)

    train_loss = native.train(
        train_data,
        steps,
        LEARNING_RATE
    )

    if not math.isfinite(train_loss):
        print("Training menghasilkan loss tidak valid.")
        break

    completed += steps
    result = evaluate()
    val_loss = result["loss"]

    print(
        f"Steps: {completed}/{TOTAL_STEPS} | "
        f"Train loss: {train_loss:.6f} | "
        f"Validation loss: {val_loss:.6f} | "
        f"Accuracy: {result['accuracy_percent']:.4f}%"
    )

    if not math.isfinite(val_loss):
        print("Validation tidak valid. Menghentikan eksperimen.")
        break

    if val_loss < best_loss:
        best_loss = val_loss

        if not native.save(str(best)):
            raise SystemExit("Gagal menyimpan checkpoint terbaik.")

        print("Checkpoint terbaik diperbarui.")

    if val_loss > initial["loss"] * 1.25:
        print("Validation memburuk lebih dari 25%. Menghentikan training.")
        break

print("\nMemuat checkpoint terbaik...")
if not native.load(str(best)):
    raise SystemExit("Gagal memuat checkpoint terbaik.")

final = evaluate()

if not native.save(str(output)):
    raise SystemExit("Gagal menyimpan bobot eksperimen.")

print("\n=== HASIL EKSPERIMEN ===")
print("Langkah selesai:", completed)
print("Validation awal:", initial)
print("Validation terbaik:", best_loss)
print("Validation akhir:", final)
print("Bobot awal:", original)
print("Checkpoint terbaik:", best)
print("Bobot eksperimen:", output)
print("Bobot utama tetap:", weights)
