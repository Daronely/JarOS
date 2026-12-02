import contextlib
import io
import struct
import unittest

from check_iso import SECTOR, check_catalog


class CatalogTests(unittest.TestCase):
    def catalog(self, uefi_media=0):
        data = bytearray(SECTOR)
        data[0] = 1
        data[30:32] = b"\x55\xaa"
        checksum = sum(struct.unpack_from("<16H", data)) & 0xFFFF
        struct.pack_into("<H", data, 28, (-checksum) & 0xFFFF)
        data[32] = 0x88
        data[33] = 3
        struct.pack_into("<H", data, 38, 1)
        struct.pack_into("<I", data, 40, 35)
        data[64] = 0x91
        data[65] = 0xEF
        struct.pack_into("<H", data, 66, 1)
        data[96] = 0x88
        data[97] = uefi_media
        struct.pack_into("<H", data, 102, 8192)
        struct.pack_into("<I", data, 104, 1475)
        return data

    def test_valid_dual_catalog(self):
        with contextlib.redirect_stdout(io.StringIO()) as output:
            errors, images = check_catalog(self.catalog(), 0)
        self.assertEqual(errors, 0)
        self.assertEqual(images, [(1475, 8192, 0)])
        self.assertIn("floppy emulation 3", output.getvalue())

    def test_uefi_emulation_rejected(self):
        with contextlib.redirect_stdout(io.StringIO()):
            errors, _ = check_catalog(self.catalog(3), 0)
        self.assertGreater(errors, 0)

    def test_truncated_catalog(self):
        with contextlib.redirect_stdout(io.StringIO()):
            errors, images = check_catalog(b"short", 0)
        self.assertGreater(errors, 0)
        self.assertEqual(images, [])


if __name__ == "__main__":
    unittest.main()
