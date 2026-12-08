"""Place one approved official device into a new working schematic."""
import argparse
import json
from pathlib import Path

from eda_run import HERE, cli, executable


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--eda", help="Path to the installed JLCEDA Pro executable (also LCEDA_CLI)")
    parser.add_argument("project", type=Path)
    parser.add_argument("page")
    parser.add_argument("ref")
    parser.add_argument("code")
    parser.add_argument("mpn")
    parser.add_argument("x", type=float)
    parser.add_argument("y", type=float)
    parser.add_argument("--rotation", type=float, default=0)
    parser.add_argument("--sub-part", help="Symbol part name for a multi-unit device")
    a = parser.parse_args()
    project = a.project.resolve(strict=True)
    if project.suffix.lower() != ".eprj3":
        parser.error("Provide the new working project's .eprj3 file")
    request = {"projectName": json.loads(project.read_text(encoding="utf-8-sig"))["name"],
               "pageName": a.page, "ref": a.ref, "code": a.code, "mpn": a.mpn,
               "x": a.x, "y": a.y, "rotation": a.rotation}
    if a.sub_part:
        request["subPartName"] = a.sub_part
    exe = executable(a.eda)
    sid = cli(exe, "open", "--headless", "true", "--path", str(project))["sessionId"]
    try:
        result = cli(exe, "invoke", "--session", sid, "--code-file", str(HERE / "place_official.js"),
                     "--args", json.dumps(request), "--timeout", "60000", timeout=80)
    finally:
        cli(exe, "session", "close", "--session", sid, "--destroy", "true")
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()

