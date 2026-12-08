"""Inspect a private project copy with the local headless JLCEDA Pro CLI. Python 3.10+."""
import argparse
import base64
from contextlib import contextmanager
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from native_project import native_files, validate_tree
from copper_state import fill_summary, saved_copper

HERE = Path(__file__).resolve().parent


def executable(override=None):
    specified = override or os.getenv("LCEDA_CLI")
    if specified:
        path = Path(os.path.expandvars(specified)).expanduser()
        if not path.is_file():
            raise SystemExit("EDA executable was not found: " + str(path))
        return str(path.resolve())
    if found := shutil.which("lceda-pro.exe"):
        return found
    if local := os.getenv("LOCALAPPDATA"):
        path = Path(local) / "Programs/lceda-pro/lceda-pro.exe"
        if path.is_file():
            return str(path)
    raise SystemExit("Set LCEDA_CLI to lceda-pro.exe, pass --eda, or add its directory to PATH.")


def cli(exe, *args, code=None, timeout=180):
    p = subprocess.run([exe, *args], input=None if code is None else code.encode("utf-8"),
                       capture_output=True, timeout=timeout, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    try:
        payload = json.loads(p.stdout.decode("utf-8-sig"))
    except (ValueError, UnicodeDecodeError):
        raise RuntimeError(p.stderr.decode("utf-8", "replace")[-1200:] or p.stdout.decode("utf-8", "replace")[-1200:] or str(p.returncode))
    if not payload.get("ok") or p.returncode:
        raise RuntimeError(json.dumps(payload.get("error"), ensure_ascii=False))
    return payload["value"]


@contextmanager
def session(exe, project=None):
    args = ("--path", str(project)) if project else ()
    sid = cli(exe, "open", "--headless", "true", *args)["sessionId"]
    try:
        yield sid
    finally:
        cli(exe, "session", "close", "--session", sid, "--destroy", "true")


def invoke(exe, sid, code, args=None, timeout=240):
    return cli(exe, "invoke", "--session", sid, "--code-file", "-", "--args", json.dumps(args or {}),
               "--timeout", str(timeout * 1000), code=code, timeout=timeout + 20)


def wait_for_project(exe, sid, name, profile=None, timeout=90):
    """Give the renderer control between probes while it loads the local project."""
    # A new blank folder has no native document UUIDs until initialization.
    expected = None if profile is None else {
        key: sorted(profile[key]) for key in ("boards", "schematics", "pcbs", "sheets")
    }
    probe = """
        const args = __CLI__.args;
        const current = await eda.dmt_Project.getCurrentProjectInfo();
        const state = {name: current?.friendlyName ?? null};
        if (!args.tree || state.name !== args.name) return state;
        const [boards, schematics, pcbs, sheets] = await Promise.all([
            eda.dmt_Board.getAllBoardsInfo(), eda.dmt_Schematic.getAllSchematicsInfo(),
            eda.dmt_Pcb.getAllPcbsInfo(), eda.dmt_Schematic.getAllSchematicPagesInfo()
        ]);
        state.tree = Object.fromEntries(Object.entries({boards, schematics, pcbs, sheets})
            .map(([key, docs]) => [key, (docs ?? []).map(d => d.uuid).sort()]));
        return state;
    """
    args = json.dumps({"name": name, "tree": expected is not None})
    retryable = {"REQUEST_TIMEOUT", "PROJECT_NOT_READY", "DOCUMENT_NOT_READY", "PROJECT_NOT_LOADED"}
    deadline = time.monotonic() + timeout
    last_state, last_error = None, None
    while (remaining := deadline - time.monotonic()) > 0.05:
        probe_ms = max(1, int(min(remaining, 6) * 1000))
        try:
            state = cli(exe, "invoke", "--session", sid, "--code-file", "-", "--args", args,
                        "--timeout", str(probe_ms), code=probe, timeout=min(remaining, 9))
            if not isinstance(state, dict) or "name" not in state:
                raise ValueError("Unexpected project readiness response: " + repr(state))
            last_state = state
            if state["name"] == name and (expected is None or state.get("tree") == expected):
                return
        except subprocess.TimeoutExpired:
            last_error = "Read-only project probe timed out in the CLI process"
        except RuntimeError as error:
            try:
                detail = json.loads(str(error))
            except ValueError:
                detail = {}
            if not isinstance(detail, dict) or detail.get("code") not in retryable:
                raise
            last_error = detail
        time.sleep(min(0.8, max(0, deadline - time.monotonic())))
    raise RuntimeError("Timed out loading local project: " + json.dumps(
        {"expectedName": name, "expectedTree": expected, "lastState": last_state, "lastError": last_error},
        ensure_ascii=False))


def check_document(exe, sid, project, operation):
    index = json.loads(project.read_text("utf-8-sig"))
    wait_for_project(exe, sid, index["name"], index["profile"])
    return invoke(exe, sid, (HERE / "native_check.js").read_text("utf-8-sig"),
                  {"project": index["name"], "pcb": next(iter(index["profile"]["pcbs"])),
                   "schematic": next(iter(index["profile"]["schematics"])),
                   "pages": list(index["profile"]["sheets"]), "action": operation}, timeout=480)


def save_blob(exe, sid, name, size, dest):
    js = """
        const {key, offset} = __CLI__.args;
        const part = globalThis.__checkOutput[key].subarray(offset, offset + 262144);
        let raw = "";
        for (let i = 0; i < part.length; i += 32768) raw += String.fromCharCode(...part.subarray(i,i+32768));
        return btoa(raw);
    """
    written = 0
    with dest.open("wb") as handle:
        while written < size:
            chunk = base64.b64decode(invoke(exe, sid, js, {"key": name, "offset": written}), validate=True)
            if not chunk:
                raise ValueError("Empty native data chunk: " + name)
            handle.write(chunk)
            written += len(chunk)
    if not size or written != size:
        raise ValueError("Incomplete native data: " + name)


def inspect(exe, project, out, operation):
    index, files = native_files(project)
    tree = validate_tree(files, lambda n: files[n].read_bytes())
    if out.exists() or out.is_relative_to(index.parent):
        raise ValueError("Choose a new report directory outside the project, under work.")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".eda-check-", dir=out.parent) as tmp:
        root = Path(tmp)
        copy = root / "project" / index.parent.name
        for rel, path in files.items():
            dest = copy / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, dest)
        prj = copy / index.name
        stage = root / "result"
        stage.mkdir()
        rebuild = None
        copper_comparison = None
        if operation == "check":
            pcb = next((copy / "pcb").glob("*.epcb2"))
            original = saved_copper(pcb)
            with session(exe, prj) as sid:
                rebuild = check_document(exe, sid, prj, "rebuild")
                before_path = root / "before-copper.json"
                save_blob(exe, sid, "before-copper.json", rebuild.pop("beforeSize"), before_path)
            rebuilt = saved_copper(pcb)
            before = fill_summary(json.loads(before_path.read_text("utf-8")))
        with session(exe, prj) as sid:
            result = check_document(exe, sid, prj, operation)
            sizes = result.pop("fileSizes")
            for name, size in sizes.items():
                if name not in {"sch.enet", "pcb.enet", "copper-and-pads.json"}:
                    raise ValueError("Unexpected evidence document: " + name)
                save_blob(exe, sid, name, size, stage / name)
        result["projectTree"] = tree
        result["rebuild"] = rebuild
        passed = result["schPassed"] is True and not result["schDrc"]
        if operation == "check":
            snapshot = json.loads((stage / "copper-and-pads.json").read_text("utf-8"))
            after = fill_summary(snapshot["pours"])
            snapshots = {"originalFile":original, "rebuiltFile":rebuilt, "originalApi":before, "reopenedApi":after}
            empty = {label:[group for group,sigs in groups.items() if "" in sigs]
                     for label,groups in snapshots.items()}
            filled = all(groups for groups in snapshots.values()) and not any(empty.values())
            copper_comparison = {"persistedOriginal":original, "persistedAfterRebuild":rebuilt,
                                 "apiBeforeRebuild":before, "apiAfterReopen":after,
                                 "sourceMatchesRebuilt":original == rebuilt, "apiGeometryMatches":before == after,
                                 "allBordersHaveGeometry":filled, "groupsWithEmptyFill":empty}
            result["copperComparison"] = copper_comparison
            passed = passed and filled and original == rebuilt and before == after
            pcb = result["pcbDrc"]
            passed = passed and pcb["state"] == "passed" and pcb["totalCount"] == 0 and pcb["failedItems"] == 0 and result["ratlines"] == 0
        result["passed"] = passed
        (stage / "native_report.json").write_text(json.dumps(result, ensure_ascii=False, indent=2), "utf-8")
        stage.rename(out)
    print(json.dumps({"operation": operation, "pages": len(result["pages"]), "passed": passed, "out": str(out)}, ensure_ascii=False))
    return 0 if passed else 2


def preflight(exe):
    info = subprocess.run([exe, "--help"], capture_output=True, timeout=30, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    header = next((line.strip() for line in info.stdout.decode("utf-8-sig").splitlines() if line.strip()), "")
    if not header or info.returncode:
        raise RuntimeError("Could not determine EDA CLI identity")
    mode = cli(exe, "mode", "query")
    with session(exe) as sid:
        apis = invoke(exe, sid, """
            const names = ["dmt_Project.waitForReady","dmt_EditorControl.openDocument","lib_Device.getByLcscIds",
                "sch_Document.waitForAllDocsConsistent","sch_Netlist.getNetlist","sch_Drc.check","pcb_Drc.checkDetailed",
                "pcb_Document.importChanges","pcb_Net.getNetlist","pcb_PrimitivePour.rebuildAllCopperRegions","pcb_Document.getRatlines"];
            return Object.fromEntries(names.map(n => {const [c,m] = n.split("."); return [n,typeof eda[c]?.[m] === "function"]; }));
        """)
    ready = all(apis.values())
    print(json.dumps({"executable": exe, "client": header, "mode": mode, "hiddenApiAvailable": ready, "apis": apis}, ensure_ascii=False))
    return 0 if ready else 2


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("preflight", "schematic", "check"))
    parser.add_argument("--eda", help="Path to the installed JLCEDA Pro executable (also LCEDA_CLI)")
    parser.add_argument("--project", type=Path, help="Project .eprj3 file")
    parser.add_argument("--out", type=Path, help="New folder for internal design checks")
    a = parser.parse_args()
    exe = executable(a.eda)
    if a.operation == "preflight":
        return preflight(exe)
    if not a.project or not a.out:
        parser.error("Provide --project <existing .eprj3> and --out <new folder under work>")
    return inspect(exe, a.project.resolve(), a.out.resolve(), a.operation)


if __name__ == "__main__":
    raise SystemExit(main())
