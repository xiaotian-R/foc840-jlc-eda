"""Verify the two v0.1.0 archives against their source directories. Python 3.10+."""
import hashlib
from pathlib import Path, PurePosixPath
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
RELEASE = ROOT / "releases" / "v0.1.0"
EDA_ZIP = "FOC840-EDA-v0.1.0.zip"
INPUT_ZIP = "FOC840-reproduction-input-v0.1.0.zip"


def verify_input_package(archive, directory):
    source = {p.relative_to(directory).as_posix(): p for p in directory.rglob("*") if p.is_file()}
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
        if len(names) != len(set(names)) or set(names) != set(source):
            raise ValueError("Input archive and reproduce/ have different members")
        for name in names:
            path = PurePosixPath(name)
            if path.is_absolute() or ".." in path.parts or "\\" in name:
                raise ValueError(f"Unexpected archive member: {name}")
            if z.read(name) != source[name].read_bytes():
                raise ValueError(f"Archived input differs from reproduce/{name}")
    print(f"Reproduction package: {len(source)} matching files", flush=True)


def main():
    records = (RELEASE / "SHA256SUMS.txt").read_text("ascii").splitlines()
    hashes = {}
    for line in records:
        digest, name = line.split("  ", 1)
        hashes[name] = digest
    if set(hashes) != {EDA_ZIP, INPUT_ZIP} or len(records) != len(hashes):
        raise ValueError("Expected exactly one SHA-256 entry for each release archive")
    for name, expected in hashes.items():
        actual = hashlib.sha256((RELEASE / name).read_bytes()).hexdigest()
        if actual != expected:
            raise ValueError(f"SHA-256 mismatch: {name}")
    native = ROOT / "reproduce" / "03_工具与接口" / "native_project.py"
    subprocess.run([sys.executable, "-B", str(native), "verify", str(RELEASE / EDA_ZIP),
                    "--source", str(ROOT / "hardware" / "FOC840" / "FOC840.eprj3")], check=True)
    verify_input_package(RELEASE / INPUT_ZIP, ROOT / "reproduce")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, zipfile.BadZipFile, subprocess.CalledProcessError) as err:
        sys.exit(str(err))
