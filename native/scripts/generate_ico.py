#!/usr/bin/env python3
"""
Erzeugt eine hochauflösende Multi-Resolution-Windows-.ico-Datei (16..256 px)
aus dem ScamScaler-Quellicon (PNG/JPG).
"""
import sys
from pathlib import Path
from PIL import Image

ICON_SIZES = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]


def generate_ico(source_path: Path, target_path: Path) -> None:
    if not source_path.exists():
        raise FileNotFoundError(f"Quellbild nicht gefunden: {source_path}")
    img = Image.open(source_path).convert("RGBA")
    target_path.parent.mkdir(parents=True, exist_ok=True)
    img.save(target_path, format="ICO", sizes=ICON_SIZES)
    print(f"ICO erfolgreich erstellt: {target_path} ({len(ICON_SIZES)} Auflösungen)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("Verwendung: python generate_ico.py <quelle.png> <ziel.ico>")
        sys.exit(1)
    generate_ico(Path(sys.argv[1]), Path(sys.argv[2]))
