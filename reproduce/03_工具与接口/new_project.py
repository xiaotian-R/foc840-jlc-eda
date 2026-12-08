"""Create a new local folder project and ask the native editor to initialize its documents."""
import argparse
import json
import shutil
import tempfile
import time
import uuid
from datetime import datetime
from pathlib import Path

from eda_run import check_document, cli, executable, session, wait_for_project


def blank_index(name):
    owner = uuid.uuid4().hex
    stamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    profile = {k: {} for k in ("boards", "schematics", "sheets", "pcbs", "panels",
                               "blockSymbols", "simSchematics", "simulations")}
    profile["owner"] = {"uuid": owner}
    return {
        "name": name, "owner_uuid": owner, "creator_uuid": owner, "modifier_uuid": owner,
        "created_at": stamp, "updated_at": stamp, "content": "", "archive": False,
        "cbb_project": 0, "thumb": "", "ticket": 1, "g_ticket": 1, "boards": [],
        "block_symbol_attrs_groups": {}, "default_sheet": "", "branch_uuid": "",
        "pcb_count": 0, "format": "folder", "profile": profile,
        "config": {"defaultSheet": "", "settings": {}},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--eda", help="Path to the installed JLCEDA Pro executable (also LCEDA_CLI)")
    parser.add_argument("directory", type=Path, help="New project directory; its basename is the project name")
    args = parser.parse_args()
    directory = args.directory.resolve()
    directory.parent.mkdir(parents=True, exist_ok=True)
    if directory.exists():
        parser.error("Choose a new directory.")
    exe = executable(args.eda)
    with tempfile.TemporaryDirectory(prefix=".create-", dir=directory.parent) as temporary:
        staging = Path(temporary) / directory.name
        staging.mkdir()
        (staging / "sch").mkdir()
        (staging / "pcb").mkdir()
        project = staging / (directory.name + ".eprj3")
        project.write_text(json.dumps(blank_index(directory.name), ensure_ascii=False, indent=2), "utf-8")
        sid = cli(exe, "open", "--headless", "true", "--path", str(project))["sessionId"]
        try:
            wait_for_project(exe, sid, directory.name)
            code = Path(__file__).with_name("init_documents.js").read_text("utf-8")
            result = cli(exe, "invoke", "--session", sid, "--code-file", "-", "--args",
                         json.dumps({"name": directory.name}), "--timeout", "120000",
                         code=code, timeout=140)
            for attempt in range(50):
                if list(staging.rglob("*.esch2")) and list(staging.rglob("*.epcb2")):
                    break
                time.sleep(0.2)
        finally:
            cli(exe, "session", "close", "--session", sid, "--destroy", "true")
        if not list(staging.rglob("*.esch2")) or not list(staging.rglob("*.epcb2")):
            raise RuntimeError("The editor did not synchronize the schematic and PCB to disk")
        profile = json.loads(project.read_text("utf-8-sig"))["profile"]
        if any(len(profile[name]) != 1 for name in ("boards", "schematics", "sheets", "pcbs")):
            raise RuntimeError("New project document tree was not synchronized as one board, page, schematic and PCB")
        # The desktop may briefly retain a filesystem watch after session closure.
        ready = Path(temporary) / "synchronized" / directory.name
        shutil.copytree(staging, ready)
        with session(exe, ready / project.name) as reopened:
            result["reopened"] = check_document(exe, reopened, ready / project.name, "tree")
        # The editor can keep watching a directory after a headless session has closed.
        publish = Path(temporary) / "publish" / directory.name
        shutil.copytree(ready, publish)
        publish.rename(directory)
    print(json.dumps({"project": str(directory / project.name), **result}, ensure_ascii=False))


if __name__ == "__main__":
    main()
