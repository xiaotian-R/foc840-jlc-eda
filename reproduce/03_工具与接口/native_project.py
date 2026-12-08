"""Pack or check an editable single-board JLCEDA Pro folder project."""
import argparse
import hashlib
import json
import os
import tempfile
import zipfile
from pathlib import Path, PurePosixPath, PureWindowsPath


def windows_reserved(name):
    if hasattr(os.path, "isreserved"):
        return os.path.isreserved(name)
    return PureWindowsPath(name).is_reserved()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def native_files(index):
    index = Path(index).resolve(strict=True)
    require(index.is_file() and index.suffix.lower() == ".eprj3", "Specify the project .eprj3 file")
    root = index.parent
    require(list(root.glob("*.eprj3")) == [index], "Expected one .eprj3 index in the project folder")
    paths = [index]
    sch, pcb = root / "sch", root / "pcb"
    for folder in (sch, pcb):
        require(folder.is_dir() and folder.resolve() == folder, "Missing or linked project folder: " + str(folder))
    for schematic in sch.iterdir():
        if not schematic.is_dir():
            continue
        require(schematic.resolve() == schematic, "Linked schematic folder: " + str(schematic))
        paths.extend(sorted(schematic.glob("*.ecfg")))
        paths.extend(sorted(schematic.glob("*.esch2")))
    paths.extend(sorted(pcb.glob("*.epcb2")))
    result = {}
    for path in paths:
        require(path.resolve() == path and path.is_file(), "Linked or missing project member: " + str(path))
        name = path.relative_to(root).as_posix()
        result[name] = path
    return index, result


def document_id(data, expected):
    values = set()
    for line in data.splitlines():
        head, sep, body = line.removeprefix(b"\xef\xbb\xbf").partition(b"||")
        if not sep or b'"DOCHEAD"' not in head:
            continue
        if json.loads(head).get("type") == "DOCHEAD":
            record = json.loads(body.removesuffix(b"|"))
            if record.get("docType") == expected:
                values.add(record["uuid"])
    require(len(values) == 1, "Expected one native " + expected + " document")
    return values.pop()


def validate_tree(names, read):
    indexes = [n for n in names if "/" not in n and n.lower().endswith(".eprj3")]
    require(len(indexes) == 1, "Expected a single root project index")
    index = indexes[0]
    data = json.loads(read(index))
    require(data.get("format") == "folder", "Expected an EPRJ3 folder project")
    profile = data["profile"]
    schematics, sheets, pcbs, boards = (profile[key] for key in ("schematics", "sheets", "pcbs", "boards"))
    require(len(boards) == len(pcbs) == len(schematics) == 1 and bool(sheets), "Expected one board with schematic pages and PCB")
    for group in (schematics, pcbs):
        require(all(v.get("board") in boards for v in group.values()), "Schematic or PCB is detached from board")
    require(all(p.get("schematic_uuid") in schematics for p in sheets.values()), "Page without schematic")
    types = {".ecfg": ("sch", "SCH", schematics), ".esch2": ("sch", "SCH_PAGE", sheets), ".epcb2": ("pcb", "PCB", pcbs)}
    seen = {k: {} for k in types}
    for name in sorted(set(names) - {index}):
        parts = PurePosixPath(name).parts
        ext = PurePosixPath(name).suffix.lower()
        require(ext in types, "Unexpected project member: " + name)
        folder, doc_type, expected = types[ext]
        require(len(parts) == (2 if folder == "pcb" else 3) and parts[0] == folder, "Unexpected project path: " + name)
        uid = document_id(read(name), doc_type)
        require(uid in expected and uid not in seen[ext], "Unlinked or repeated document: " + name)
        seen[ext][uid] = name
    for ext, (_, _, expected) in types.items():
        require(set(seen[ext]) == set(expected), "Missing native document(s): " + ext)
    for uid, page in sheets.items():
        cfg = seen[".ecfg"][page["schematic_uuid"]]
        require(PurePosixPath(cfg).parent == PurePosixPath(seen[".esch2"][uid]).parent, "Page and schematic directory disagree")
    return {"index": index, "schematics": len(schematics), "pages": len(sheets), "pcbs": len(pcbs), "files": len(names)}


def archive_members(z):
    names = z.namelist()
    require(names and len({n.casefold() for n in names}) == len(names), "Empty archive or duplicate paths")
    parent = None
    rel = {}
    for name in names:
        bits = name.split("/")
        require(len(bits) >= 2 and all(p and p not in (".", "..") and not windows_reserved(p) and
                not any(c in p for c in '<>:"\\|?*') and p[-1] not in ". " for p in bits), "Invalid Windows project path: " + name)
        if parent is None:
            parent = bits[0]
        require(parent == bits[0], "The ZIP must have one project directory")
        rel["/".join(bits[1:])] = name
    return parent, rel


def verify(archive, source=None):
    with zipfile.ZipFile(archive) as z:
        root, rel = archive_members(z)
        require(z.testzip() is None, "ZIP CRC check failed")
        summary = validate_tree(rel, lambda n: z.read(rel[n]))
        if source is not None:
            index, paths = native_files(source)
            require(root == index.parent.name and set(paths) == set(rel), "Project tree differs from source")
            for member, path in paths.items():
                require(z.read(rel[member]) == path.read_bytes(), "Source bytes differ: " + member)
        return dict(summary, root=root, crc="OK", sourceBytesCompared=source is not None)


def pack(index, out):
    index, paths = native_files(index)
    out = out.resolve()
    require(out.suffix.lower() == ".zip" and not out.exists(), "Choose a new .zip output")
    require(not out.is_relative_to(index.parent), "Put the ZIP outside the source project folder")
    validate_tree(paths, lambda n: paths[n].read_bytes())
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".native-pack-", dir=out.parent) as tmp:
        draft = Path(tmp) / out.name
        with zipfile.ZipFile(draft, "w", compression=zipfile.ZIP_DEFLATED) as z:
            for name, path in sorted(paths.items()):
                z.write(path, index.parent.name + "/" + name)
        summary = verify(draft, index)
        draft.rename(out)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    operations = parser.add_subparsers(dest="action", required=True)
    create = operations.add_parser("pack", help="Create and verify a new archive")
    create.add_argument("source", type=Path, help="Native .eprj3 index")
    create.add_argument("archive", type=Path)
    check = operations.add_parser("verify", help="Check internal native identities, archive paths and CRC")
    check.add_argument("archive", type=Path)
    check.add_argument("--source", type=Path, help="Also compare each member with this .eprj3 project")
    args = parser.parse_args()
    try:
        result = pack(args.source, args.archive) if args.action == "pack" else verify(args.archive, args.source)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        parser.exit(2, str(error) + "\n")
    result["zipSHA256"] = hashlib.sha256(args.archive.read_bytes()).hexdigest()
    print(json.dumps(result, ensure_ascii=False))


if __name__ == "__main__":
    main()
