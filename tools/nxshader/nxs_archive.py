#!/usr/bin/env python3
# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
# Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen.

"""Prepare the local Vulkan shader cache from selected Switch 1 RomFS archives."""

import argparse
from compression import zstd
import hashlib
import mmap
from pathlib import Path
import re
import subprocess
import struct
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import nxs_cache as C
import nxs_front as F
from nxs_live import stage_of, translate_batch
import nxshader as N


SHADER_TAGS = {b'_VFX2SH', b'_SHARCPK', b'_LYTSH'}
BNSH_MAGIC = b'BNSH\0\0\0\0'
MAX_ASSET = 128 << 20
CONTROL_TAG = bytes.fromhex('3412769801000000')


def fits(size, offset, length):
    return 0 <= offset <= size and 0 <= length <= size - offset


def archive_assets(data, tags=SHADER_TAGS, *, include_untagged_shaders=False):
    if len(data) < 0x58 or data[:4] != b'SCNE' or data[0xc:0xe] != b'\xff\xfe':
        raise ValueError('expected a little-endian SCNE archive')
    count, = struct.unpack_from('<I', data, 0x20)
    table, = struct.unpack_from('<Q', data, 0x30)
    if not fits(len(data), table, count * 8):
        raise ValueError('SCNE asset table is outside the archive')
    for (entry,) in struct.iter_unpack('<Q', data[table:table + count * 8]):
        if not fits(len(data), entry, 0x48) or data[entry:entry + 4] != b'ASST':
            raise ValueError('invalid SCNE asset entry')
        tag = data[entry + 0x1c:entry + 0x28].rstrip(b'\0')
        untagged = not tag
        if tag not in tags and not (untagged and include_untagged_shaders):
            continue
        packed, size = struct.unpack_from('<II', data, entry + 0x14)
        offset, = struct.unpack_from('<Q', data, entry + 0x38)
        if not 0 < size <= MAX_ASSET or not 0 < packed <= MAX_ASSET or not fits(len(data), offset, packed):
            if untagged:
                continue
            raise ValueError('SCNE asset size is outside the supported range')
        # The resident graphics archive stores standalone BNSH assets without a tag.
        # Inspect their header before inflating unrelated untagged assets.
        magic = data[offset:offset + min(packed, 8)]
        compressed = magic.startswith(b'\x28\xb5\x2f\xfd')
        if untagged and not compressed and magic != BNSH_MAGIC:
            continue
        payload = data[offset:offset + packed]
        if compressed:
            frame = zstd.ZstdDecompressor()
            if untagged:
                prefix = frame.decompress(payload, max_length=len(BNSH_MAGIC))
                if prefix != BNSH_MAGIC:
                    continue
                payload = prefix
                if not frame.eof:
                    payload += frame.decompress(b'', max_length=max(1, size + 1 - len(prefix)))
            else:
                payload = frame.decompress(payload, max_length=size + 1)
            if not frame.eof or frame.unused_data:
                raise ValueError('invalid compressed SCNE asset')
        if len(payload) != size:
            raise ValueError('SCNE asset length does not match the archive')
        yield payload


def shader_programs(asset):
    for match in re.finditer(BNSH_MAGIC, asset):
        base = match.start()
        if not fits(len(asset), base, 0x20) or asset[base + 0xc:base + 0xe] != b'\xff\xfe':
            continue
        header, = struct.unpack_from('<H', asset, base + 0x16)
        size, = struct.unpack_from('<I', asset, base + 0x1c)
        if not fits(len(asset), base, size) or not fits(size, header, 0x30):
            continue
        if asset[base + header:base + header + 4] != b'grsc':
            continue
        count, table = struct.unpack_from('<IQ', asset, base + header + 0x1c)
        if not fits(size, table, count * 0x40):
            continue
        # Each variation's binary program points to up to six NVN stage descriptors.
        for i in range(count):
            program, = struct.unpack_from('<Q', asset, base + table + i * 0x40 + 0x10)
            if not program or not fits(size, program, 0x38):
                continue
            for descriptor in struct.unpack_from('<6Q', asset, base + program + 8):
                if descriptor and fits(size, descriptor, 0x20):
                    yield base, size, descriptor


def shader_records(asset):
    for base, size, descriptor in shader_programs(asset):
        ctl, code, code_len, ctl_len = struct.unpack_from('<QQII', asset, base + descriptor + 8)
        if (not ctl or not code or ctl_len < 0x880 or not 0 < code_len < 1 << 24
                or not fits(size, ctl, ctl_len) or not fits(size, code, code_len)):
            continue
        control = asset[base + ctl:base + ctl + 0x880]
        if not control.startswith(CONTROL_TAG) or struct.unpack_from('<I', control, 0x704)[0] != code_len:
            continue
        instructions = asset[base + code:base + code + code_len]
        if instructions[:4] not in (b'\x78\x56\x34\x12', b'\x79\x56\x34\x12'):
            continue
        stage = stage_of(control, instructions)
        if not stage:
            continue
        # Match the Switch 1 NVN cache key used by keys_hash in hle_nvn.c.
        own, = struct.unpack_from('<I', control, 0x20)
        key_control = control[:own] if 0x760 <= own < 0x880 else control
        key = hashlib.sha256(key_control + instructions).hexdigest()[:16]
        yield key, (stage + '_archive.bin', bytes(0x38) + instructions + control)


class ArchiveCorpus:
    def __init__(self):
        self.records = {}
        self.facts = {}
        self.facts_raw = {}
        self.source = {}

    def record(self, key):
        return self.records[key]


def read_archive(path):
    with path.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
        assets = archive_assets(data, include_untagged_shaders=True)
        return dict(pair for asset in assets for pair in shader_records(asset))


def say(message):
    print(message, flush=True)


def archive_paths(parser, romfs, names):
    root = (romfs / 'Archive').resolve()
    paths = []
    for name in dict.fromkeys(names):
        if not re.fullmatch(r'[A-Za-z0-9_.~-]+\.nx\.bea', name) or (root / name).resolve().parent != root:
            parser.error('select archive file names inside RomFS/Archive')
        paths.append(root / name)
    return paths


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--romfs', type=Path, required=True)
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--archive', action='append', required=True, help='file name inside RomFS/Archive')
    parser.add_argument('--dotnet', default='dotnet')
    args = parser.parse_args()
    paths = archive_paths(parser, args.romfs, args.archive)

    N.below_normal()
    corpus = ArchiveCorpus()
    try:
        if not N.vk_tool('spirv-opt'):
            raise FileNotFoundError('SPIRV-Tools (spirv-opt) is required')
        translator = F.Translator(HERE / 'xlate_bin', args.dotnet)
        cache = C.Cache(args.cache)
        with tempfile.TemporaryDirectory(prefix='nxs_archive_') as work:
            builder = N.Builder(corpus, cache, translator, work, validate=False)
            cache.set_chain(builder.chain)
            failures = 0
            for i, path in enumerate(paths):
                print(f'progress {i / len(paths):.3f} Preparing Vulkan shaders from {path.name}', flush=True)
                corpus.records = read_archive(path)
                if not corpus.records:
                    raise ValueError(f'{path.name}: no supported shader records found')
                pending = [key for key in sorted(corpus.records) if cache.lookup(key, builder.chain) is None]
                for start in range(0, len(pending), 48):
                    _, failed = translate_batch(builder, pending[start:start + 48], say)
                    failures += len(failed)
                print(f'{path.name}: {len(corpus.records)} shader keys, {len(corpus.records) - len(pending)} reused', flush=True)
        if failures:
            print(f'Vulkan shader preparation finished with {failures} failed translations.', flush=True)
            return 1
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired, zstd.ZstdError) as error:
        print(f'Vulkan shader preparation failed: {error}', flush=True)
        return 1
    print('progress 1.000 Vulkan shader cache prepared', flush=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
