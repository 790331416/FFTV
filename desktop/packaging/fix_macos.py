"""Finish relocating Homebrew libraries that macdeployqt leaves at absolute paths."""
from pathlib import Path
import shutil
import subprocess
import sys

contents = Path(sys.argv[1]) / "Contents"
frameworks = contents / "Frameworks"
pending = [p for p in contents.rglob("*") if p.is_file() and not p.is_symlink()
           and (p.suffix == ".dylib" or p.stat().st_mode & 0o111)]
while pending:
    binary = pending.pop()
    info = subprocess.run(["otool", "-L", binary], text=True, capture_output=True)
    changes = []
    for line in info.stdout.splitlines()[1:]:
        old = line.strip().partition(" (compatibility version")[0]
        if not old.startswith(("/opt/homebrew/", "/usr/local/")):
            continue
        target = frameworks / Path(old).name
        if not target.exists():
            shutil.copy2(old, target)
            pending.append(target)
        new = "@executable_path/../Frameworks/" + target.name
        if target == binary:
            changes.extend(["-id", new])
        else:
            changes.extend(["-change", old, new])
    if changes:
        binary.chmod(binary.stat().st_mode | 0o200)
        subprocess.run(["install_name_tool", *changes, binary], check=True)
