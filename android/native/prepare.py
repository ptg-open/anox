"""Apply the Android entry point and platform hooks to the pinned source."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys


def prepare(source, destination):
    overlay = Path(__file__).resolve().parent
    platform_sources = sorted([*overlay.glob("*.hpp"), *overlay.glob("*.cpp")])
    patches = sorted((overlay / "patches").glob("*.patch"))
    digest = hashlib.sha256()
    for root, paths in ((source, sorted(source.rglob("*"))), (overlay, [overlay / "prepare.py", *platform_sources, *patches])):
        for path in paths:
            if not path.is_file():
                continue
            digest.update(path.relative_to(root).as_posix().encode())
            digest.update(b"\0")
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    stamp = digest.hexdigest()
    marker = destination / ".android-overlay"
    if marker.is_file() and marker.read_text() == stamp:
        return

    staging = destination.with_suffix(".staging")
    if staging.exists():
        shutil.rmtree(staging)
    shutil.copytree(source, staging)
    for patch in patches:
        subprocess.run(["git", "apply", "--whitespace=nowarn", str(patch)], cwd=staging, check=True)
    for path in platform_sources:
        shutil.copy2(path, staging / "noxsdl/src" / path.name)
    (staging / ".android-overlay").write_text(stamp)
    if destination.exists():
        # Retain timestamps of identical generated inputs for incremental native builds.
        for path in staging.rglob("*"):
            if not path.is_file():
                continue
            original = destination / path.relative_to(staging)
            if not original.is_file():
                continue
            if path.stat().st_mtime_ns != original.stat().st_mtime_ns and path.read_bytes() == original.read_bytes():
                shutil.copystat(original, path)
        shutil.rmtree(destination)
    staging.rename(destination)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
