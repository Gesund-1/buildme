#!/usr/bin/env python3
"""Gemind AI - compatibility layer."""
from system import gemind_engine as engine


def kata(teks):
    return engine.tokens(teks)


def kunci(daftar):
    return " ".join(sorted(set(daftar)))


def latih():
    engine.training()
    return {}, []


def latih_neural(steps=500, learning_rate=0.01):
    return engine.neural_training(
        steps=steps,
        learning_rate=learning_rate
    )


def cari(teks, model=None):
    hasil = engine.search(teks, 1)

    if not hasil:
        return None

    return hasil[0]["answer"] or hasil[0]["text"]


def hitung(teks):
    return engine.calculate(teks)


def jawab(teks, model=None):
    registry = engine.ToolRegistry()
    engine.load_plugins(registry)

    return engine.answer(teks, [], registry)


def cli():
    engine.cli()


def main():
    engine.main()


if __name__ == "__main__":
    main()
