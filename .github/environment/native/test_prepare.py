#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Offline unit checks for prepare.py's integrity and archive handling."""

import hashlib
import io
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

import prepare


class PrepareTests(unittest.TestCase):
    def test_hashes_a_file_in_chunks(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "asset"
            path.write_bytes(b"upstream release bytes")
            self.assertEqual(prepare.sha256_file(path), hashlib.sha256(path.read_bytes()).hexdigest())

    def test_extracts_the_requested_zip_member_only(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            archive_path = root / "ninja.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("ninja", b"verified binary")
                archive.writestr("README.txt", b"documentation")
            asset = prepare.Asset("", "", "zip", "ninja", "1.0")
            destination = root / "ninja"
            prepare.extract_member(archive_path, asset, destination)
            self.assertEqual(destination.read_bytes(), b"verified binary")

    def test_extracts_the_requested_tar_member_only(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            archive_path = root / "ccache.tar.gz"
            with tarfile.open(archive_path, "w:gz") as archive:
                payload = b"verified ccache binary"
                member = tarfile.TarInfo("ccache-release/bin/ccache")
                member.size = len(payload)
                archive.addfile(member, io.BytesIO(payload))
            asset = prepare.Asset("", "", "tar.gz", "ccache", "1.0")
            destination = root / "ccache"
            prepare.extract_member(archive_path, asset, destination)
            self.assertEqual(destination.read_bytes(), b"verified ccache binary")

    def test_download_rejects_a_wrong_digest(self):
        with tempfile.TemporaryDirectory() as temporary:
            asset = prepare.Asset("https://example.invalid/tool.zip", "0" * 64, "zip", "tool", "1.0")
            with patch("prepare.urllib.request.urlopen", return_value=io.BytesIO(b"not the pinned release")):
                with self.assertRaisesRegex(RuntimeError, "SHA-256 mismatch"):
                    prepare.download(asset, Path(temporary) / "tool.zip")

    def test_checks_the_reported_tool_version(self):
        with patch("prepare.subprocess.run") as run:
            run.return_value.stdout = "1.13.2\n"
            run.return_value.stderr = ""
            run.return_value.returncode = 0
            prepare.check_version(Path("ninja"), "1.13.2")
            with self.assertRaisesRegex(RuntimeError, "Unexpected version"):
                prepare.check_version(Path("ninja"), "1.13.3")


if __name__ == "__main__":
    unittest.main()
