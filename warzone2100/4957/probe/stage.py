"""Stage a standalone skirmish test. No changes to game data or user config."""
import argparse
import hashlib
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

HERE = Path(__file__).resolve().parent
AI = Path("multiplay/skirmish")
NAME = "reach4957"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("new_config_dir", type=Path)
    parser.add_argument("--rotate", type=int, choices=range(4), default=0)
    parser.add_argument("--clear-gap", action="store_true",
                        help="remove three specific trees from the running test only")
    parser.add_argument("--seconds", type=int, choices=range(5, 271), metavar="5..270", default=120)
    parser.add_argument("--derricks", action="store_true", help="order construction directly on four oils")
    parser.add_argument("--peacemaker", type=Path, metavar="MAP_JS", help="also compare the pinned PeacemakerAI map.js")
    args = parser.parse_args()
    dest = args.new_config_dir.resolve()
    dest.mkdir(parents=True, exist_ok=False)
    (dest / "tests").mkdir()
    (dest / AI).mkdir(parents=True)
    mods = dest / "mods/4.7.0/multiplay"
    mods.mkdir(parents=True)
    src = (HERE / AI / f"{NAME}.js").read_text(encoding="utf-8")
    src = src.replace("var probeRotation = 0;", f"var probeRotation = {args.rotate};")
    src = src.replace("var probeDuration = 120000;", f"var probeDuration = {1000*args.seconds};")
    if args.clear_gap:
        src = src.replace("var probeClearGap = false;", "var probeClearGap = true;")
    if args.derricks:
        src = src.replace("var probeBuild = false;", "var probeBuild = true;")
    if args.peacemaker:
        # No network access. Use the exact reference file only in the local test mod.
        content = args.peacemaker.read_bytes().replace(b"\r\n", b"\n")
        if hashlib.sha256(content).hexdigest() != "f3569b9ff5ceefd8b9003ba20170dbc24c6982ae648a64316a631e5a66d534fa":
            parser.error("Expected PeacemakerAI map.js at f5d6cf8a085fdd86720a6b353e9c8b71a1875ead")
        src += "\n" + (HERE / "compare.js").read_text(encoding="utf-8") + "\n" + content.decode("utf-8")
    (dest / "tests" / f"{NAME}.json").write_bytes((HERE / f"{NAME}.json").read_bytes())
    # The selected player receives the same script via scripts.extra in skirmish tests.
    (dest / "tests" / f"{NAME}.js").write_text(src, encoding="utf-8")
    (dest / AI / f"{NAME}.js").write_text(src, encoding="utf-8")
    (dest / AI / f"{NAME}.json").write_bytes((HERE / AI / f"{NAME}.json").read_bytes())
    with ZipFile(mods / "Reach4957.wz", "x", ZIP_DEFLATED) as pack:
        for ext in ("js", "json"):
            path = AI / f"{NAME}.{ext}"
            pack.write(dest / path, path.as_posix())
    print(dest)


if __name__ == "__main__":
    main()
