#!/usr/bin/env python3
# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
# Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen.

"""Find local RomFS archives that can cover shader misses from a Vulkan replay."""

import argparse
from compression import zstd
import json
import math
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nxs_archive import read_archive

STAMP = r'^\[\s*(\d+(?:\.\d+)?)\] '
OPENED = re.compile(STAMP + r'romfs: /Archive/([A-Za-z0-9_.~-]+\.nx\.bea) \(', re.MULTILINE)
ROMFS = re.compile(STAMP + r'romfs: (/.*?) \(', re.MULTILINE)
MISSES = re.compile(STAMP + r'\[RED\] shader ([0-9a-f]{16}) is not in the shader cache', re.MULTILINE)


def recommend(log, romfs, scene, seconds=20, until_romfs=None):
    opened = [(float(t), name) for t, name in OPENED.findall(log)]
    landmarks = [(float(t), path) for t, path in ROMFS.findall(log)]
    entry_path = scene if scene.startswith('/') else f'/Archive/{scene}'
    start = next((t for t, path in landmarks if path == entry_path), None)
    if start is None:
        raise ValueError(f'scene did not open in the replay: {scene}')
    if until_romfs is None:
        end = start + seconds
        if max(map(float, re.findall(STAMP, log, re.MULTILINE))) < end:
            raise ValueError('replay log ends before the requested window')
    else:
        end = next((t for t, path in landmarks if t > start and path == until_romfs), None)
        if end is None:
            raise ValueError(f'RomFS landmark did not occur after scene entry: {until_romfs}')
    root = (romfs / 'Archive').resolve()
    if not root.is_dir():
        raise ValueError('expected an extracted RomFS folder with Archive/')
    archives = list(dict.fromkeys(name for t, name in opened if t <= end))
    remaining = {key for t, key in MISSES.findall(log) if start <= float(t) <= end}
    count = len(remaining)
    matches, skipped, suggestions = {}, [], []
    if remaining:
        for name in archives:
            path = root / name
            try:
                if path.resolve().parent != root:
                    raise ValueError('archive points outside RomFS/Archive')
                keys = read_archive(path).keys() & remaining
            except (OSError, ValueError, zstd.ZstdError) as error:
                skipped.append({'archive': name, 'reason': str(error)})
                continue
            if keys:
                matches[name] = keys
    # Each choice covers the most keys still missing. Equal counts keep replay order.
    while remaining and matches:
        name = max(matches, key=lambda candidate: len(matches[candidate] & remaining))
        covered = matches.pop(name) & remaining
        if not covered:
            break
        suggestions.append({'archive': name, 'additional_keys': len(covered)})
        remaining -= covered
    return {
        'scene': scene,
        'window_s': seconds if until_romfs is None else round(end - start, 3),
        **({'until_romfs': until_romfs} if until_romfs is not None else {}),
        'missing_keys': count,
        'covered_keys': count - len(remaining),
        'archive_candidates': len(archives),
        'suggestions': suggestions,
        'unmatched_keys': sorted(remaining),
        'skipped': skipped,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path, help='completed replay Jamboree.log')
    parser.add_argument('--romfs', type=Path, required=True)
    parser.add_argument('--scene', required=True, help='archive file name or exact RomFS path marking scene entry')
    window = parser.add_mutually_exclusive_group()
    window.add_argument('--seconds', type=float, default=20, help='seconds after scene entry (default: 20)')
    window.add_argument('--until-romfs', help='exact RomFS path that ends the window after scene entry')
    args = parser.parse_args()
    if not math.isfinite(args.seconds) or args.seconds <= 0:
        parser.error('--seconds must be finite and positive')
    try:
        report = recommend(args.log.read_text(encoding='utf-8', errors='replace'),
                           args.romfs, args.scene, args.seconds, until_romfs=args.until_romfs)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
