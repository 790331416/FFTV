from pathlib import Path
import re
import shutil
import subprocess

stage = Path('stage')
bin_dir = Path(shutil.which('gcc')).parent
libs = {p.name.lower(): p for p in bin_dir.glob('*.dll')}
pending = list(stage.rglob('*.dll')) + list(stage.glob('*.exe'))
copied = {p.name.lower() for p in pending}
while pending:
    binary = pending.pop()
    info = subprocess.check_output(['objdump', '-p', binary], text=True, errors='replace')
    for dll in re.findall(r'DLL Name: (\S+)', info):
        key = dll.lower()
        if key in copied or key not in libs:
            continue
        copied.add(key)
        pending.append(Path(shutil.copy2(libs[key], stage)))
