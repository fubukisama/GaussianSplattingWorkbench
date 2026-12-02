"""Owned scratch space for LiDAR acceptance; never assumes the Windows system drive is C:."""
import os
from pathlib import Path
import string
import tempfile

def candidates():
    names=("GSW_LAS_QA_TMP","RUNNER_TEMP","GITHUB_WORKSPACE","TMPDIR","TMP","TEMP")
    known=[Path(p).resolve() for n in names if (p:=os.environ.get(n))]
    known.append(Path.cwd().resolve())
    if os.name!="nt":
        return known
    import ctypes
    system=Path(os.environ.get("SystemRoot",os.environ.get("SystemDrive","")+"/Windows")).drive.casefold()
    dtype=ctypes.windll.kernel32.GetDriveTypeW
    dtype.argtypes=(ctypes.c_wchar_p,);dtype.restype=ctypes.c_uint
    drives=[Path(x+":/") for x in string.ascii_uppercase if dtype(x+":\\")==3]
    # Prefer suitable existing runner/workspace paths on the designated data drive,
    # then other non-system volumes. Only then fall back to existing local paths.
    non_system=[p for p in known+drives if p.drive and p.drive.casefold()!=system]
    non_system.sort(key=lambda p:p.drive.casefold()!="d:")
    return non_system+known

def make_owned(prefix):
    seen=set()
    for base in candidates():
        if base in seen:continue
        seen.add(base)
        try:
            if base.is_dir():return Path(tempfile.mkdtemp(prefix=prefix,dir=base))
        except OSError:continue
    # The existing environment's configured temp path when no preferred writable root exists.
    return Path(tempfile.mkdtemp(prefix=prefix))
