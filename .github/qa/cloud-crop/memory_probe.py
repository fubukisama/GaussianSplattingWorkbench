"""Run only an owned QA command in a Windows job with a hard per-process commit cap."""
import ctypes as C
from ctypes import wintypes as W
import json
import subprocess
import sys
from pathlib import Path
SIZE=C.c_size_t
class Basic(C.Structure):
    _fields_=[("processTime",C.c_longlong),("jobTime",C.c_longlong),("flags",W.DWORD),
              ("minWorkingSet",SIZE),("maxWorkingSet",SIZE),("activeLimit",W.DWORD),
              ("affinity",SIZE),("priority",W.DWORD),("scheduling",W.DWORD)]
class Io(C.Structure):
    _fields_=[(n,C.c_ulonglong) for n in ("readOps","writeOps","otherOps","readBytes","writeBytes","otherBytes")]
class Extended(C.Structure):
    _fields_=[("basic",Basic),("io",Io),("processLimit",SIZE),("jobLimit",SIZE),("peakProcess",SIZE),("peakJob",SIZE)]

def main(args):
    # This small Python controller assigns only itself. Its own newly started
    # native crop command and worker inherit the same hard memory limit.
    cap=160*1024**2;k=C.WinDLL("kernel32",use_last_error=True)
    def fn(name,res,*params):
        f=getattr(k,name);f.restype=res;f.argtypes=params;return f
    create=fn("CreateJobObjectW",W.HANDLE,W.LPVOID,W.LPCWSTR)
    assign=fn("AssignProcessToJobObject",W.BOOL,W.HANDLE,W.HANDLE)
    current=fn("GetCurrentProcess",W.HANDLE)
    setlimit=fn("SetInformationJobObject",W.BOOL,W.HANDLE,C.c_int,W.LPVOID,W.DWORD)
    query=fn("QueryInformationJobObject",W.BOOL,W.HANDLE,C.c_int,W.LPVOID,W.DWORD,C.POINTER(W.DWORD))
    handle=create(None,None)
    info=Extended();info.basic.flags=0x100;info.processLimit=cap
    if not handle or not setlimit(handle,9,C.byref(info),C.sizeof(info)) or not assign(handle,current()):raise C.WinError(C.get_last_error())
    p=subprocess.run(args[1:],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=200)
    if p.returncode:raise RuntimeError((p.returncode,p.stdout[-2048:]))
    actual=Extended();n=W.DWORD()
    if not query(handle,9,C.byref(actual),C.sizeof(actual),C.byref(n)):raise C.WinError(C.get_last_error())
    assert 0<actual.peakProcess<=cap and actual.processLimit==cap and actual.basic.flags&0x100
    Path(args[0]).write_text(json.dumps({"perProcessCommitLimit":cap,"peakProcessCommit":actual.peakProcess,"peakJobCommit":actual.peakJob}),encoding="utf8")
if __name__=="__main__":main(sys.argv[1:])
