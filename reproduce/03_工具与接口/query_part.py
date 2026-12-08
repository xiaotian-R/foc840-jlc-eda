"""Look up an official part by C code or exact manufacturer part number in a hidden session."""
import argparse
import hashlib
import json
import re
import tempfile
from pathlib import Path

from eda_run import HERE, executable, cli


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--eda", help="Path to the installed JLCEDA Pro executable (also LCEDA_CLI)")
    parser.add_argument("--code")
    parser.add_argument("--mpn")
    parser.add_argument("--out", type=Path, help="Optional new directory for original symbol, footprint and metadata")
    args = parser.parse_args()
    if not args.code and not args.mpn:
        parser.error("Provide --mpn or --code")
    if args.code and not re.fullmatch("C[0-9]+", args.code):
        parser.error("Invalid C code")
    if args.out and args.out.exists():
        parser.error("Choose a new output directory")
    exe = executable(args.eda)
    sid = cli(exe, "open", "--headless", "true")["sessionId"]
    try:
        result = cli(exe, "invoke", "--session", sid, "--code-file", str(HERE / "query_official.js"),
                     "--args", json.dumps({"code": args.code, "mpn": args.mpn}), "--timeout", "120000", timeout=145)
    finally:
        cli(exe, "session", "close", "--session", sid, "--destroy", "true")
    if result["status"] != "ok":
        print(json.dumps(result, ensure_ascii=False, indent=2))
        return 2
    sources = {}
    for key, name in (("symbol", "symbol.esym"), ("footprint", "footprint.efoo")):
        content = result.pop(key + "Source").encode("utf-8")
        result[key + "SHA256"] = hashlib.sha256(content).hexdigest()
        sources[name] = content
    if args.out:
        dest = args.out.resolve()
        dest.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest.parent) as staging:
            part = Path(staging) / "part"
            part.mkdir()
            for name, content in sources.items():
                (part / name).write_bytes(content)
            (part / "official.json").write_text(json.dumps(result, ensure_ascii=False, indent=2), "utf-8")
            part.rename(dest)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
