#!/usr/bin/env python3
import json
import sys
import zipfile
from pathlib import Path

REQUIRED_FILES = [
    "myanmar_unicode/manifest.json",
    "myanmar_unicode/libmyanmar_unicode.so",
    "myanmar_unicode/icon.png",
    "myanmar_unicode/config/config.json",
    "myanmar_unicode/config/config.schema.json",
    "myanmar_unicode/resources/fonts/NotoSansMyanmar-Regular.ttf",
    "myanmar_unicode/resources/fonts/OFL.txt",
    "myanmar_unicode/resources/icons/icon-128.png",
    "myanmar_unicode/resources/icons/icon-256.png",
    "myanmar_unicode/resources/icons/icon-512.png",
]


def validate_package(pack_path: Path) -> None:
    if not pack_path.is_file():
        raise FileNotFoundError(f"Package not found: {pack_path}")

    with zipfile.ZipFile(pack_path, "r") as zf:
        bad = zf.testzip()
        if bad is not None:
            raise RuntimeError(f"Corrupted zip entry: {bad}")

        names = set(zf.namelist())
        missing = [item for item in REQUIRED_FILES if item not in names]
        if missing:
            raise RuntimeError("Missing required package entries: " + ", ".join(missing))

        manifest = json.loads(zf.read("myanmar_unicode/manifest.json").decode("utf-8"))
        if manifest.get("type") != "preload-native":
            raise RuntimeError(f"Invalid manifest type: {manifest.get('type')}")
        if manifest.get("entry") != "libmyanmar_unicode.so":
            raise RuntimeError(f"Invalid manifest entry: {manifest.get('entry')}")
        if manifest.get("icon") != "icon.png":
            raise RuntimeError(f"Invalid manifest icon: {manifest.get('icon')}")
        if manifest.get("version") != "0.1.0":
            raise RuntimeError(f"Unexpected version: {manifest.get('version')}")

        versions = manifest.get("minecraft_versions", [])
        expected_versions = [f"1.26.{i}" for i in range(60, 67)]
        if versions != expected_versions:
            raise RuntimeError(f"Unexpected minecraft_versions: {versions}")

        so_bytes = zf.read("myanmar_unicode/libmyanmar_unicode.so")
        if len(so_bytes) < 1024 or so_bytes[:4] != b"\x7fELF":
            raise RuntimeError("Invalid ELF shared library inside package")

        png_bytes = zf.read("myanmar_unicode/icon.png")
        if png_bytes[:8] != b"\x89PNG\r\n\x1a\n":
            raise RuntimeError("icon.png is not a valid PNG")

        cfg = json.loads(zf.read("myanmar_unicode/config/config.json").decode("utf-8"))
        if cfg.get("version") != 1 or cfg.get("defaultFont") != "NotoSansMyanmar-Regular.ttf":
            raise RuntimeError("Default config.json validation failed")

    print(f"Validated package successfully: {pack_path} ({pack_path.stat().st_size} bytes)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("Usage: validate_levipack.py <path-to-levipack>", file=sys.stderr)
        sys.exit(2)
    validate_package(Path(sys.argv[1]).resolve())
