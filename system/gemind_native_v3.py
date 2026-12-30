"""Native token-level neural component for Gemind v3."""

import ctypes
from pathlib import Path

from system.gemind_tokenizer_v3 import BPETokenizer

ROOT = Path(__file__).resolve().parent.parent
LIBRARY = ROOT / "build" / "libgemind_neural_v3.so"
TOKENIZER_FILE = ROOT / "config" / "gemind_tokenizer_v3.json"

CONTEXT_SIZE = 16
VOCAB_SIZE = 512

_lib = None
LOAD_ERROR = None
_tokenizer = None

try:
    _lib = ctypes.CDLL(str(LIBRARY))

    U16_PTR = ctypes.POINTER(ctypes.c_uint16)

    _lib.gemind_neural_v3_init.restype = ctypes.c_int

    _lib.gemind_neural_v3_train.argtypes = [
        U16_PTR,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_float,
    ]
    _lib.gemind_neural_v3_train.restype = ctypes.c_float

    _lib.gemind_neural_v3_predict.argtypes = [
        U16_PTR,
        ctypes.POINTER(ctypes.c_float),
    ]
    _lib.gemind_neural_v3_predict.restype = ctypes.c_int

    _lib.gemind_neural_v3_evaluate.argtypes = [
        U16_PTR,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.POINTER(ctypes.c_float),
        ctypes.POINTER(ctypes.c_float),
        ctypes.POINTER(ctypes.c_int),
    ]
    _lib.gemind_neural_v3_evaluate.restype = ctypes.c_int

    _lib.gemind_neural_v3_generate.argtypes = [
        U16_PTR,
        ctypes.c_int,
        U16_PTR,
        ctypes.c_int,
        ctypes.c_float,
    ]
    _lib.gemind_neural_v3_generate.restype = ctypes.c_int

    _lib.gemind_neural_v3_save.argtypes = [ctypes.c_char_p]
    _lib.gemind_neural_v3_save.restype = ctypes.c_int

    _lib.gemind_neural_v3_load.argtypes = [ctypes.c_char_p]
    _lib.gemind_neural_v3_load.restype = ctypes.c_int

    _lib.gemind_neural_v3_ready.restype = ctypes.c_int

except Exception as exc:
    LOAD_ERROR = str(exc)
    _lib = None


AVAILABLE = _lib is not None


def _require():
    if _lib is None:
        raise RuntimeError(
            "Gemind native v3 unavailable: " + str(LOAD_ERROR)
        )


def _get_tokenizer():
    global _tokenizer

    if _tokenizer is None:
        if not TOKENIZER_FILE.exists():
            raise FileNotFoundError(
                "Tokenizer v3 tidak ditemukan: " + str(TOKENIZER_FILE)
            )

        _tokenizer = BPETokenizer.load(TOKENIZER_FILE)

        if _tokenizer.vocab_size != VOCAB_SIZE:
            raise ValueError("Ukuran vocabulary tokenizer tidak cocok")

    return _tokenizer


def encode(data):
    tokenizer = _get_tokenizer()

    if isinstance(data, str):
        data = data.encode("utf-8")

    return tokenizer.encode(bytes(data))


def decode(token_ids, errors="replace"):
    raw = _get_tokenizer().decode(token_ids)
    return raw.decode("utf-8", errors=errors)


def _make_buffer(tokens):
    tokens = [int(token) for token in tokens]

    if not tokens:
        raise ValueError("Token data kosong")

    if any(token < 0 or token >= VOCAB_SIZE for token in tokens):
        raise ValueError("Token ID harus berada pada rentang 0-511")

    array_type = ctypes.c_uint16 * len(tokens)
    buffer = array_type(*tokens)

    return buffer, len(tokens)


def initialize():
    _require()
    _get_tokenizer()
    return bool(_lib.gemind_neural_v3_init())


def ready():
    return bool(_lib and _lib.gemind_neural_v3_ready())


def train_tokens(tokens, steps=100, learning_rate=0.001):
    _require()

    buffer, length = _make_buffer(tokens)

    if length <= CONTEXT_SIZE:
        raise ValueError("Data harus lebih panjang dari context 16 token")

    result = _lib.gemind_neural_v3_train(
        buffer,
        length,
        int(steps),
        float(learning_rate),
    )

    if result < 0:
        raise RuntimeError("Native v3 training gagal")

    return float(result)


def train(data, steps=100, learning_rate=0.001):
    return train_tokens(
        encode(data),
        steps=steps,
        learning_rate=learning_rate,
    )


def predict_context(context_tokens):
    _require()

    context_tokens = list(context_tokens)

    if len(context_tokens) != CONTEXT_SIZE:
        raise ValueError("Konteks harus tepat 16 token")

    buffer, _ = _make_buffer(context_tokens)

    output_type = ctypes.c_float * VOCAB_SIZE
    output = output_type()

    ok = _lib.gemind_neural_v3_predict(
        buffer,
        output,
    )

    if not ok:
        raise RuntimeError("Native v3 prediction gagal")

    return list(output)


def evaluate_tokens(tokens, start=CONTEXT_SIZE, max_samples=2048):
    _require()

    buffer, length = _make_buffer(tokens)

    start = int(start)
    max_samples = int(max_samples)

    if start < CONTEXT_SIZE or start >= length:
        raise ValueError("Rentang evaluasi tidak valid")

    if max_samples <= 0:
        raise ValueError("max_samples harus positif")

    loss = ctypes.c_float()
    accuracy = ctypes.c_float()
    samples = ctypes.c_int()

    ok = _lib.gemind_neural_v3_evaluate(
        buffer,
        length,
        start,
        max_samples,
        ctypes.byref(loss),
        ctypes.byref(accuracy),
        ctypes.byref(samples),
    )

    if not ok:
        raise RuntimeError("Native v3 evaluation gagal")

    return {
        "loss": float(loss.value),
        "accuracy": float(accuracy.value),
        "accuracy_percent": float(accuracy.value * 100),
        "samples": int(samples.value),
    }


def evaluate(data, start=CONTEXT_SIZE, max_samples=2048):
    return evaluate_tokens(
        encode(data),
        start=start,
        max_samples=max_samples,
    )


def generate_tokens(prefix_tokens=None, max_tokens=100, temperature=1.0):
    _require()

    prefix_tokens = list(prefix_tokens or [])

    if len(prefix_tokens) > 100000:
        raise ValueError("Prefix terlalu panjang")

    max_tokens = int(max_tokens)

    if max_tokens <= 0:
        raise ValueError("max_tokens harus positif")

    if any(
        int(token) < 0 or int(token) >= VOCAB_SIZE
        for token in prefix_tokens
    ):
        raise ValueError("Prefix mengandung token ID tidak valid")

    prefix_buffer, prefix_length = (
        _make_buffer(prefix_tokens)
        if prefix_tokens
        else ((ctypes.c_uint16 * 1)(0), 0)
    )

    output_type = ctypes.c_uint16 * max_tokens
    output_buffer = output_type()

    result = _lib.gemind_neural_v3_generate(
        prefix_buffer,
        prefix_length,
        output_buffer,
        max_tokens,
        float(temperature),
    )

    if result < 0:
        raise RuntimeError("Native v3 generation gagal")

    return list(output_buffer[:result])


def generate(prefix="", max_tokens=100, temperature=1.0):
    tokens = encode(prefix) if prefix else []

    generated = generate_tokens(
        tokens,
        max_tokens=max_tokens,
        temperature=temperature,
    )

    return decode(generated)


def save(path):
    _require()

    return bool(
        _lib.gemind_neural_v3_save(
            str(Path(path).resolve()).encode()
        )
    )


def load(path):
    _require()

    return bool(
        _lib.gemind_neural_v3_load(
            str(Path(path).resolve()).encode()
        )
    )
