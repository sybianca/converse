#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Download pinned Ninja and ccache binaries into a portable output directory."""

from __future__ import annotations

import argparse
import hashlib
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from dataclasses import dataclass
from pathlib import Path, PurePosixPath


@dataclass(frozen=True)
class Asset:
    url: str
    sha256: str
    archive: str
    member: str
    version: str


ASSETS = {
    "Darwin": {
        "ninja": Asset(
            "https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-mac.zip",
            "c99048673aa765960a99cf10c6ddb9f1fad506099ff0a0e137ad8960a88f321b",
            "zip",
            "ninja",
            "1.13.2",
        ),
        "ccache": Asset(
            "https://github.com/ccache/ccache/releases/download/v4.14.4/ccache-4.14.4-darwin.tar.gz",
            "de1429cbcd37d761c5b01153aa99f6f7df7b9a6796d0bd6661bea72782954c72",
            "tar.gz",
            "ccache",
            "4.14.4",
        ),
    },
    "Windows": {
        "ninja": Asset(
            "https://github.com/ninja-build/ninja/releases/download/v1.13.2/ninja-win.zip",
            "07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65",
            "zip",
            "ninja.exe",
            "1.13.2",
        ),
        "ccache": Asset(
            "https://github.com/ccache/ccache/releases/download/v4.14.4/ccache-4.14.4-windows-x86_64.zip",
            "e3084bd3660319dd27d561edb95e33a926b11ca1617985ea50ed8a2ec24fe80e",
            "zip",
            "ccache.exe",
            "4.14.4",
        ),
    },
}


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def download(asset: Asset, destination: Path) -> None:
    request = urllib.request.Request(asset.url, headers={"User-Agent": "Converse-native-tools/1"})
    with urllib.request.urlopen(request, timeout=60) as response, destination.open("wb") as target:
        shutil.copyfileobj(response, target)
    actual = sha256_file(destination)
    if actual != asset.sha256:
        raise RuntimeError(f"SHA-256 mismatch for {asset.url}: got {actual}")


def extract_member(archive_path: Path, asset: Asset, destination: Path) -> None:
    if asset.archive == "zip":
        with zipfile.ZipFile(archive_path) as archive:
            matches = [entry for entry in archive.infolist()
                       if not entry.is_dir() and PurePosixPath(entry.filename).name == asset.member]
            if len(matches) != 1:
                raise RuntimeError(f"Expected one {asset.member} in {archive_path.name}, found {len(matches)}")
            with archive.open(matches[0]) as source, destination.open("wb") as target:
                shutil.copyfileobj(source, target)
    else:
        with tarfile.open(archive_path, "r:gz") as archive:
            matches = [entry for entry in archive.getmembers()
                       if entry.isfile() and PurePosixPath(entry.name).name == asset.member]
            if len(matches) != 1:
                raise RuntimeError(f"Expected one {asset.member} in {archive_path.name}, found {len(matches)}")
            source = archive.extractfile(matches[0])
            if source is None:
                raise RuntimeError(f"Could not read {asset.member} from {archive_path.name}")
            with source, destination.open("wb") as target:
                shutil.copyfileobj(source, target)
    if os.name != "nt":
        destination.chmod(0o755)


def check_version(path: Path, expected: str) -> None:
    result = subprocess.run([str(path), "--version"], check=True, capture_output=True, text=True, timeout=15)
    version_text = result.stdout.strip() or result.stderr.strip()
    if expected not in version_text:
        raise RuntimeError(f"Unexpected version from {path.name}: expected {expected}, got {version_text!r}")


def check_macos_architectures(paths: list[Path]) -> None:
    if sys.platform != "darwin":
        return
    for path in paths:
        result = subprocess.run(["lipo", "-archs", str(path)], check=True, capture_output=True, text=True, timeout=15)
        architectures = set(result.stdout.split())
        missing = {"arm64", "x86_64"} - architectures
        if missing:
            raise RuntimeError(f"{path.name} is not universal; missing architectures: {', '.join(sorted(missing))}")


def prepare(output: Path) -> None:
    system = platform.system()
    if system not in ASSETS:
        raise RuntimeError(f"Unsupported host OS: {system}; supported: Darwin and Windows")
    output = output.expanduser().resolve()
    output.mkdir(parents=True, exist_ok=True)
    suffix = ".exe" if system == "Windows" else ""

    with tempfile.TemporaryDirectory(prefix="converse-native-") as temporary:
        temporary_path = Path(temporary)
        staged: dict[str, Path] = {}
        for name, asset in ASSETS[system].items():
            archive_path = temporary_path / f"{name}.{asset.archive}"
            executable_path = temporary_path / f"{name}{suffix}"
            print(f"Fetching {name} {asset.version} for {system}...", flush=True)
            download(asset, archive_path)
            extract_member(archive_path, asset, executable_path)
            check_version(executable_path, asset.version)
            staged[name] = executable_path

        check_macos_architectures(list(staged.values()))
        for name, staged_path in staged.items():
            os.replace(staged_path, output / f"{name}{suffix}")

    print(f"Prepared Ninja {ASSETS[system]['ninja'].version} and ccache {ASSETS[system]['ccache'].version} in {output}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True, help="directory for ninja and ccache executables")
    args = parser.parse_args(argv)
    try:
        prepare(args.output)
    except (OSError, RuntimeError, subprocess.SubprocessError, tarfile.TarError, zipfile.BadZipFile) as error:
        print(f"prepare: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
