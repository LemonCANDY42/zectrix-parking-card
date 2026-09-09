#!/usr/bin/env python3
"""Convert pinned OFL source fonts to embedded WOFF2; requires fonttools[woff]."""
import hashlib
from pathlib import Path
from fontTools.ttLib import TTFont
root = Path(__file__).resolve().parent.parent
sources = [
    ('unifont-17.0.05.otf', '85701ab9b1e251ee16f4df00b13f22eac311d72b7dab427a7d975fe7f5064702', 'note4-body'),
    ('fusion-pixel-12px-proportional-zh_hans-2026.09.01.ttf', '1b423de0be589d159ef71af7d00530a7176e16af768a26adbc2e524e8817aad9', 'note4-heading'),
]
for filename, expected, output in sources:
    source = root / 'local/fonts' / filename
    if hashlib.sha256(source.read_bytes()).hexdigest() != expected:
        raise ValueError(f'Source font hash mismatch: {filename}')
    font = TTFont(source, recalcTimestamp=False)
    font.flavor = 'woff2'
    target = root / 'web/src/fonts' / (output + '.woff2')
    target.parent.mkdir(parents=True, exist_ok=True)
    font.save(target)
    print(output, target.stat().st_size, hashlib.sha256(target.read_bytes()).hexdigest())
