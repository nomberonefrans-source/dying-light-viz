"""Build the two release archives from the sources and the compiled x64 add-on."""
import argparse
from io import BytesIO
from pathlib import Path
from struct import unpack_from
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]


def archive(files):
    stream = BytesIO()
    with ZipFile(stream, "w") as target:
        for name, data in sorted(files.items()):
            entry = ZipInfo(name, date_time=(2020, 1, 1, 0, 0, 0))
            entry.external_attr = 0o100644 << 16
            target.writestr(entry, data, compress_type=ZIP_DEFLATED)
    return stream.getvalue()


def package(addon, output):
    binary = addon.read_bytes()
    if binary[:2] != b"MZ" or len(binary) < 64:
        raise ValueError("Expected a Windows x64 add-on")
    header = unpack_from("<I", binary, 0x3C)[0]
    if (binary[header:header + 6] != b"PE\0\0\x64\x86"
            or not unpack_from("<H", binary, header + 22)[0] & 0x2000):
        raise ValueError("Expected an AMD64 DLL")

    native = {p.relative_to(ROOT / "game").as_posix(): p.read_bytes()
              for p in (ROOT / "game").rglob("*") if p.is_file()}
    client = {p.relative_to(ROOT / "client").as_posix(): p.read_bytes()
              for p in (ROOT / "client").rglob("*") if p.is_file()}
    client["DyingLightViz.addon64"] = binary
    docs = {name: (ROOT / name).read_bytes()
            for name in ("README.md", "LICENSE-Heartfelt.txt", "LICENSE-ReShade.txt")}

    # A PAK-only download includes the client files for manual extraction.
    pak = archive({**native, **{"client/" + k: v for k, v in client.items()}, **docs})
    output.mkdir(parents=True, exist_ok=True)
    (output / "Data3.pak").write_bytes(pak)
    (output / "DyingLightViz-Win64.zip").write_bytes(
        archive({"DW/Data3.pak": pak, **client, **docs}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("addon", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    package(args.addon, args.output)
