import sys
import shutil
from pathlib import Path
from datetime import datetime

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from system import gemind_engine as engine
from system import gemind_native_v2 as native

LIMIT = 65536
TOTAL_STEPS = 50000
BATCH_STEPS = 1000
LEARNING_RATE = 0.001
MAX_SAMPLES = 8192

WEIGHTS = ROOT / "config/gemind_weights_v2_experiment_50000.bin"
TEST_WEIGHTS = ROOT / "config/gemind_weights_v2_test.bin"

if not native.AVAILABLE:
    raise SystemExit("Library Neural v2 tidak tersedia: " + str(native.LOAD_ERROR))

print("Membaca dataset Knowledge...")

db = engine.connect()
try:
    rows = db.execute("""
        SELECT text, question, answer
        FROM docs
        ORDER BY id ASC
    """).fetchall()
finally:
    db.close()

dataset = bytearray()

for row in rows:
    text = " ".join((
        row["text"] or "",
        row["question"] or "",
        row["answer"] or ""
    )).strip()

    if text:
        dataset.extend((text + "\\n").encode("utf-8"))

data = bytes(dataset)

if len(data) <= LIMIT + 32:
    raise SystemExit("Dataset tidak cukup untuk training dan validasi.")

train_data = data[:LIMIT]

print("Dokumen:", len(rows))
print("Ukuran dataset:", len(data))
print("Training:", len(train_data))
print("Validation:", len(data) - LIMIT)
print("Context:", native.CONTEXT_SIZE)

timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
backup_dir = ROOT / "backup/neural-experiments" / ("v2_" + timestamp)
backup_dir.mkdir(parents=True, exist_ok=True)

if TEST_WEIGHTS.exists():
    shutil.copy2(TEST_WEIGHTS, backup_dir / "weights_v2_test_original.bin")

if WEIGHTS.exists():
    shutil.copy2(WEIGHTS, backup_dir / "weights_v2_previous_experiment.bin")

print("\nMenginisialisasi Neural v2...")

if not native.initialize():
    raise SystemExit("Inisialisasi v2 gagal.")

initial_backup = backup_dir / "weights_v2_initial.bin"

if not native.save(initial_backup):
    raise SystemExit("Gagal menyimpan bobot awal.")

initial = native.evaluate(data, LIMIT, MAX_SAMPLES)

print("\n=== VALIDATION AWAL ===")
print("Loss:", initial["loss"])
print("Accuracy:", initial["accuracy_percent"])
print("Samples:", initial["samples"])

best_loss = initial["loss"]
best_accuracy = initial["accuracy_percent"]
best_step = 0

best_path = backup_dir / "weights_v2_best.bin"

if not native.save(best_path):
    raise SystemExit("Gagal menyimpan checkpoint awal.")

print("\n=== TRAINING NEURAL V2 ===")

for step in range(BATCH_STEPS, TOTAL_STEPS + 1, BATCH_STEPS):
    train_loss = native.train(
        train_data,
        steps=BATCH_STEPS,
        learning_rate=LEARNING_RATE
    )

    result = native.evaluate(data, LIMIT, MAX_SAMPLES)

    val_loss = result["loss"]
    accuracy = result["accuracy_percent"]

    print(
        f"Steps {step}: "
        f"train loss {train_loss:.6f}, "
        f"val loss {val_loss:.6f}, "
        f"accuracy {accuracy:.4f}%"
    )

    if val_loss < best_loss:
        best_loss = val_loss
        best_accuracy = accuracy
        best_step = step

        if not native.save(best_path):
            raise SystemExit("Gagal menyimpan checkpoint terbaik.")

        print("  Checkpoint terbaik diperbarui.")

print("\n=== MEMUAT CHECKPOINT TERBAIK ===")

if not native.load(best_path):
    raise SystemExit("Gagal memuat checkpoint terbaik.")

if not native.save(WEIGHTS):
    raise SystemExit("Gagal menyimpan bobot eksperimen.")

final = native.evaluate(data, LIMIT, MAX_SAMPLES)

print("\n=== HASIL AKHIR NEURAL V2 ===")
print("Initial loss:", initial["loss"])
print("Initial accuracy:", initial["accuracy_percent"])
print("Best step:", best_step)
print("Best loss:", best_loss)
print("Best accuracy:", best_accuracy)
print("Final loss:", final["loss"])
print("Final accuracy:", final["accuracy_percent"])
print("Samples:", final["samples"])
print("Weights:", WEIGHTS)
print("Backup:", backup_dir)
print("\nTraining selesai.")
