# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.

"""Synthetic SCNE fixtures for standalone shader discovery."""

from compression import zstd
import struct
import unittest

from nxs_archive import BNSH_MAGIC, archive_assets


def make_archive(tag, contents, *, compressed=False, declared_size=None):
    table = 0x58
    entry = table + 8
    offset = entry + 0x48
    data = bytearray(offset)
    data[:4] = b'SCNE'
    data[0xc:0xe] = b'\xff\xfe'
    struct.pack_into('<I', data, 0x20, 1)
    struct.pack_into('<Q', data, 0x30, table)
    struct.pack_into('<Q', data, table, entry)
    data[entry:entry + 4] = b'ASST'
    data[entry + 0x1c:entry + 0x1c + len(tag)] = tag
    payload = zstd.compress(contents) if compressed else contents
    size = len(contents) if declared_size is None else declared_size
    struct.pack_into('<II', data, entry + 0x14, len(payload), size)
    struct.pack_into('<Q', data, entry + 0x38, offset)
    return bytes(data) + payload


class ArchiveAssetsTests(unittest.TestCase):
    def test_untagged_bnsh_is_available_only_to_shader_discovery(self):
        contents = BNSH_MAGIC + b'synthetic standalone data'
        for compressed in (False, True):
            with self.subTest(compressed=compressed):
                archive = make_archive(b'', contents, compressed=compressed)
                self.assertEqual(list(archive_assets(archive, include_untagged_shaders=True)), [contents])
                self.assertEqual(list(archive_assets(archive, {b'_LYTTEX'})), [])

    def test_untagged_non_shader_is_ignored(self):
        archive = make_archive(b'', b'synthetic non-shader data' * 512, compressed=True)
        self.assertEqual(list(archive_assets(archive, include_untagged_shaders=True)), [])

    def test_untagged_shader_length_is_checked(self):
        contents = BNSH_MAGIC + b'synthetic standalone data'
        archive = make_archive(b'', contents, compressed=True, declared_size=len(contents) - 1)
        with self.assertRaises(ValueError):
            list(archive_assets(archive, include_untagged_shaders=True))

    def test_tagged_asset_can_wrap_shaders(self):
        contents = b'wrapper' + BNSH_MAGIC + b'synthetic shader data'
        archive = make_archive(b'_SHARCPK', contents, compressed=True)
        self.assertEqual(list(archive_assets(archive, include_untagged_shaders=True)), [contents])


if __name__ == '__main__':
    unittest.main()
