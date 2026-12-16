"""Restore the vendor dependencies of the B4 example, without flashing hardware."""
import argparse
import io
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

PROJECT = Path(__file__).resolve().parents[1] / "firmware" / "B4"
REMOTE = "https://github.com/NSING-Community/n32h473_pmsm_foc.git"
COMMIT = "b4c91d7c452d364de68772ace6b8b91ad5e5fe4d"
DEPENDENCIES = ("Driver", "Makefile/N32H473.svd", "Makefile/flash_op/n32h47x_48x_flash_op.bin")


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args])


def restore(source, check_only):
    if git(source, "rev-parse", "--verify", COMMIT + "^{commit}").decode().strip() != COMMIT:
        raise SystemExit("Missing pinned B4 commit.")
    data = git(source, "archive", "--format=zip", COMMIT, "--", *DEPENDENCIES)
    pending, conflicts = [], []
    with ZipFile(io.BytesIO(data)) as archive:
        files = [f for f in archive.infolist() if not f.is_dir()]
        for entry in files:
            name = entry.filename
            path = PROJECT / name
            if not (name.startswith("Driver/") or name in DEPENDENCIES):
                raise SystemExit(f"Unexpected entry: {name}")
            if not path.resolve().is_relative_to(PROJECT.resolve()) or path.is_symlink():
                raise SystemExit(f"Unsafe path: {name}")
            content = archive.read(entry)
            if not path.exists():
                pending.append((path, content))
            elif not path.is_file() or path.read_bytes() != content:
                conflicts.append(name)
    if conflicts:
        raise SystemExit("Local changes, no files written: " + ", ".join(conflicts))
    if check_only and pending:
        raise SystemExit(f"Missing {len(pending)} vendor files. Run without --check.")
    for path, content in pending:
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as dest:
            dest.write(content)
    print(f"B4 {COMMIT[:12]}: {len(files)} vendor files, {len(pending)} restored.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="Use an existing local upstream Git clone offline")
    parser.add_argument("--check", action="store_true", help="Compare files without writing to the project")
    args = parser.parse_args()
    if args.source:
        restore(args.source.resolve(), args.check)
    else:
        with TemporaryDirectory(prefix="b4-sdk-") as tmp:
            git(tmp, "init", "--quiet", "--bare")
            git(tmp, "fetch", "--no-tags", "--depth=1", REMOTE, COMMIT)
            restore(tmp, args.check)


if __name__ == "__main__":
    main()
