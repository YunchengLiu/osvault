"""Test the installed package against the current user's credential store."""

import errno
import sys
import unittest

import osvault

VAULT_NAME = "osvault-tests/python/"


class VaultTests(unittest.TestCase):
    def test_binary_values(self):
        storage = osvault.vault(VAULT_NAME)
        self.addCleanup(osvault.clear, VAULT_NAME)

        value = bytearray(b"a\0\xffb")
        storage.write("key", memoryview(value)[1:3])
        value.clear()  # A leaked buffer export would prevent resizing.
        self.assertEqual(storage.read("key"), b"\0\xff")

        storage.write("key", b"")
        self.assertEqual(storage.read("key"), b"")

    def test_errors(self):
        storage = osvault.vault(VAULT_NAME)
        with self.assertRaises(KeyError) as missing:
            storage.read("密钥")
        self.assertEqual(missing.exception.args, ("密钥",))

        value = bytearray(b"data")
        with self.assertRaises(ValueError):
            storage.write("", value)
        value.clear()  # A failed write must also release the buffer.

    @unittest.skipUnless(
        sys.platform == "win32", "Windows limits credential key length"
    )
    def test_os_error(self):
        storage = osvault.vault(VAULT_NAME)
        with self.assertRaises(OSError) as failure:
            storage.read("x" * (storage.max_key_size() + 1))
        self.assertEqual(failure.exception.errno, errno.ENAMETOOLONG)


if __name__ == "__main__":
    unittest.main()
