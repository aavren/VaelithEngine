"""Populate a project-local source cache. No installs, no mutable branch names."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import file_digest
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

directory = Path(__file__).resolve().parent
cache = directory.parent / ".deps"
cache.mkdir(exist_ok=True)


def fetch(line):
    name, expected, url = line.split()
    dest = cache / name
    stamp = dest / ".vaelith-source"
    if stamp.is_file() and stamp.read_text() == expected:
        return
    archive = cache / (name + ".tar.gz")
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        if not archive.is_file():
            print(f"Downloading {name}...", flush=True)
            partial = Path(tmp) / "download"
            subprocess.run(["curl", "--fail", "--location", "--silent", "--show-error",
                            "--retry", "3", url, "--output", partial], check=True)
            partial.replace(archive)
        with archive.open("rb") as stream:
            if file_digest(stream, "sha256").hexdigest() != expected:
                raise RuntimeError(f"Checksum mismatch. Remove {archive} and retry.")
        print(f"Extracting {name}...", flush=True)
        with tarfile.open(archive) as source:
            source.extractall(tmp, filter="data")
        folder, = Path(tmp).iterdir()
        if dest.exists():
            shutil.rmtree(dest)
        folder.rename(dest)
        stamp.write_text(expected)


if __name__ == "__main__":
    with ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(fetch, (directory / "sources.lock").read_text().splitlines()))
