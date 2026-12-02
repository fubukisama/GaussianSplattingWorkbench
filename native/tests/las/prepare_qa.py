"""Install the independent verifier only for the remote test job, off the system disk where possible."""
import json
import os
from pathlib import Path
import subprocess
import sys
from qa_storage import make_owned

here=Path(__file__).resolve().parent
root=make_owned("gsw-las-oracle-")
scratch=root/"tmp";scratch.mkdir()
site=root/"python";cache=root/"pip-cache"
env=dict(os.environ,TEMP=str(scratch),TMP=str(scratch),TMPDIR=str(scratch),PIP_CACHE_DIR=str(cache),PYTHONDONTWRITEBYTECODE="1",PIP_DISABLE_PIP_VERSION_CHECK="1")
subprocess.run([sys.executable,"-I","-B","-m","pip","install","--only-binary=:all:","--no-compile","--cache-dir",str(cache),"--target",str(site),"-r",str(here/"requirements.txt")],env=env,check=True)
values={"GSW_LAS_QA_TMP":str(scratch),"GSW_LAS_QA_SITE":str(site)}
if "--scoped" in sys.argv[1:]:values.update(TEMP=str(scratch),TMP=str(scratch),TMPDIR=str(scratch),PIP_CACHE_DIR=str(cache))
if os.environ.get("GITHUB_ENV"):
    with open(os.environ["GITHUB_ENV"],"a",encoding="utf8") as f:
        for k,v in values.items():
            if "\n" in v or "\r" in v:raise ValueError("invalid owned path")
            f.write(f"{k}={v}\n")
print(json.dumps(values))
