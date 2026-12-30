"""Informasi runtime dan penyimpanan Gemind."""
import os
import platform
import shutil
import sys
from pathlib import Path

def register(registry):
    def matcher(query):
        q = query.lower()
        return (
            "info perangkat" in q
            or "informasi sistem" in q
            or "info sistem" in q
            or "status gemind" in q
            or "penggunaan penyimpanan" in q
        )

    def handler(query):
        root = Path(__file__).resolve().parent.parent
        total, used, free = shutil.disk_usage(root)

        def size(value):
            return f"{value / (1024 ** 3):.2f} GB"

        lines = [
            "Informasi sistem Gemind",
            f"Sistem: {platform.system()} {platform.release()}",
            f"Arsitektur: {platform.machine()}",
            f"Python: {sys.version.split()[0]}",
            f"CPU tersedia: {os.cpu_count() or 'tidak diketahui'}",
            f"Penyimpanan total: {size(total)}",
            f"Penyimpanan terpakai: {size(used)}",
            f"Penyimpanan bebas: {size(free)}",
        ]

        try:
            with open("/proc/meminfo", "r", encoding="utf-8") as f:
                mem = {}
                for line in f:
                    if line.startswith(("MemTotal:", "MemAvailable:")):
                        key, value = line.split(":", 1)
                        mem[key] = int(value.strip().split()[0]) * 1024
                if "MemTotal" in mem:
                    lines.append(f"RAM total: {size(mem['MemTotal'])}")
                if "MemAvailable" in mem:
                    lines.append(f"RAM tersedia: {size(mem['MemAvailable'])}")
        except (OSError, ValueError):
            pass

        return "\n".join(lines)

    registry.add(
        name="system_info",
        description="Informasi runtime, arsitektur, RAM, CPU, dan penyimpanan.",
        handler=handler,
        matcher=matcher
    )
