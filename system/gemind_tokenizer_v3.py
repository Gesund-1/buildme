"""Byte Pair Encoding tokenizer for Gemind Neural v3."""

import json
from collections import Counter
from pathlib import Path


class BPETokenizer:
    def __init__(self, merges):
        self.merges = [tuple(pair) for pair in merges]

        self.vocab = [bytes([i]) for i in range(256)]

        for left, right in self.merges:
            self.vocab.append(self.vocab[left] + self.vocab[right])

    @staticmethod
    def _merge_pair(sequence, pair, new_id):
        result = []
        i = 0

        while i < len(sequence):
            if (
                i + 1 < len(sequence)
                and sequence[i] == pair[0]
                and sequence[i + 1] == pair[1]
            ):
                result.append(new_id)
                i += 2
            else:
                result.append(sequence[i])
                i += 1

        return result

    @classmethod
    def train(cls, data, vocab_size=512):
        if not data:
            raise ValueError("Data tokenizer kosong")

        if not 256 <= vocab_size <= 65536:
            raise ValueError("vocab_size harus 256 sampai 65536")

        sequence = list(bytes(data))
        merges = []

        target_merges = vocab_size - 256

        for step in range(target_merges):
            counts = Counter(zip(sequence, sequence[1:]))

            if not counts:
                break

            pair, frequency = max(
                counts.items(),
                key=lambda item: (item[1], item[0])
            )

            if frequency < 2:
                break

            new_id = 256 + len(merges)
            sequence = cls._merge_pair(
                sequence, pair, new_id
            )

            merges.append(pair)

            if (step + 1) % 32 == 0:
                print(
                    f"BPE merges: {step + 1}, "
                    f"frekuensi: {frequency}"
                )

        return cls(merges)

    def encode(self, data):
        sequence = list(
            data.encode("utf-8")
            if isinstance(data, str)
            else bytes(data)
        )

        for index, pair in enumerate(self.merges):
            sequence = self._merge_pair(
                sequence, pair, 256 + index
            )

        return sequence

    def decode(self, token_ids):
        try:
            return b"".join(
                self.vocab[token_id]
                for token_id in token_ids
            )
        except (IndexError, TypeError):
            raise ValueError("Token ID tidak valid")

    def save(self, path):
        path = Path(path)
        path.parent.mkdir(parents=True, exist_ok=True)

        payload = {
            "format": "GEMIND_BPE",
            "version": 3,
            "base_vocab": 256,
            "vocab_size": len(self.vocab),
            "merges": [list(pair) for pair in self.merges],
        }

        path.write_text(
            json.dumps(payload, separators=(",", ":")),
            encoding="utf-8"
        )

    @classmethod
    def load(cls, path):
        payload = json.loads(
            Path(path).read_text(encoding="utf-8")
        )

        if (
            payload.get("format") != "GEMIND_BPE"
            or payload.get("version") != 3
            or payload.get("base_vocab") != 256
        ):
            raise ValueError("Format tokenizer tidak cocok")

        return cls(payload["merges"])

    @property
    def vocab_size(self):
        return len(self.vocab)
