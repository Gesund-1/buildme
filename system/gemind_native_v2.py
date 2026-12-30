"""Native Neural v2 component for Gemind."""

import ctypes
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIBRARY = ROOT / "build" / "libgemind_neural_v2.so"

CONTEXT_SIZE = 32

_lib = None
LOAD_ERROR = None

try:
    _lib = ctypes.CDLL(str(LIBRARY))

    _lib.gemind_neural_v2_init.restype = ctypes.c_int

    _lib.gemind_neural_v2_train.argtypes = [
        ctypes.POINTER(ctypes.c_ubyte),
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_float,
    ]
    _lib.gemind_neural_v2_train.restype = ctypes.c_float

    _lib.gemind_neural_v2_evaluate.argtypes = [
        ctypes.POINTER(ctypes.c_ubyte),
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.POINTER(ctypes.c_float),
        ctypes.POINTER(ctypes.c_float),
        ctypes.POINTER(ctypes.c_int),
    ]
    _lib.gemind_neural_v2_evaluate.restype = ctypes.c_int

    _lib.gemind_neural_v2_generate.argtypes = [
        ctypes.POINTER(ctypes.c_ubyte),
        ctypes.c_int,
        ctypes.POINTER(ctypes.c_ubyte),
        ctypes.c_int,
        ctypes.c_float,
    ]
    _lib.gemind_neural_v2_generate.restype = ctypes.c_int

    _lib.gemind_neural_v2_save.argtypes = [ctypes.c_char_p]
    _lib.gemind_neural_v2_save.restype = ctypes.c_int

    _lib.gemind_neural_v2_load.argtypes = [ctypes.c_char_p]
    _lib.gemind_neural_v2_load.restype = ctypes.c_int

    _lib.gemind_neural_v2_ready.restype = ctypes.c_int

except Exception as exc:
    LOAD_ERROR = str(exc)
    _lib = None

AVAILABLE = _lib is not None


def _require():
    if _lib is None:
        raise RuntimeError(
            "Gemind Neural v2 unavailable: " + str(LOAD_ERROR)
        )


def initialize():
    _require()
    return bool(_lib.gemind_neural_v2_init())


def ready():
    return bool(_lib and _lib.gemind_neural_v2_ready())


def train(data, steps=100, learning_rate=0.001):
    _require()

    data = bytes(data)
    if not data:
        raise ValueError("Training data cannot be empty")

    buffer = ctypes.create_string_buffer(data, len(data))
    pointer = ctypes.cast(
        buffer, ctypes.POINTER(ctypes.c_ubyte)
    )

    result = _lib.gemind_neural_v2_train(
        pointer, len(data), int(steps), float(learning_rate)
    )

    if result < 0:
        raise RuntimeError("Native v2 training failed")

    return float(result)


def generate(prefix=b"", max_length=100, temperature=1.0):
    _require()

    prefix = (
        prefix.encode("utf-8")
        if isinstance(prefix, str)
        else bytes(prefix)
    )

    max_length = int(max_length)
    if max_length <= 0:
        raise ValueError("max_length must be positive")

    source = ctypes.create_string_buffer(
        prefix, max(1, len(prefix))
    )
    output = ctypes.create_string_buffer(max_length)

    source_ptr = ctypes.cast(
        source, ctypes.POINTER(ctypes.c_ubyte)
    )
    output_ptr = ctypes.cast(
        output, ctypes.POINTER(ctypes.c_ubyte)
    )

    result = _lib.gemind_neural_v2_generate(
        source_ptr,
        len(prefix),
        output_ptr,
        max_length,
        float(temperature),
    )

    if result < 0:
        raise RuntimeError("Native v2 generation failed")

    return output.raw[:result]


def save(path):
    _require()
    return bool(
        _lib.gemind_neural_v2_save(
            str(Path(path).resolve()).encode()
        )
    )


def load(path):
    _require()
    return bool(
        _lib.gemind_neural_v2_load(
            str(Path(path).resolve()).encode()
        )
    )


def evaluate(data, start, max_samples=2048):
    """Evaluasi byte berikutnya tanpa mengubah bobot."""
    _require()

    data = bytes(data)
    start = int(start)
    max_samples = int(max_samples)

    if len(data) <= start or start < CONTEXT_SIZE:
        raise ValueError("Rentang evaluasi tidak valid")

    if max_samples <= 0:
        raise ValueError("max_samples harus positif")

    buffer = ctypes.create_string_buffer(data, len(data))
    pointer = ctypes.cast(
        buffer, ctypes.POINTER(ctypes.c_ubyte)
    )

    loss = ctypes.c_float()
    accuracy = ctypes.c_float()
    samples = ctypes.c_int()

    ok = _lib.gemind_neural_v2_evaluate(
        pointer,
        len(data),
        start,
        max_samples,
        ctypes.byref(loss),
        ctypes.byref(accuracy),
        ctypes.byref(samples),
    )

    if not ok:
        raise RuntimeError("Native v2 evaluation gagal")

    return {
        "loss": float(loss.value),
        "accuracy": float(accuracy.value),
        "accuracy_percent": float(accuracy.value * 100),
        "samples": int(samples.value),
    }
