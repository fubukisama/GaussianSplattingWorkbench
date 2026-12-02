"""Observe the *frozen* original GUI and portable archive on a GitHub Windows runner."""
import hashlib,json,os,shutil,subprocess,sys,time,zipfile
from pathlib import Path
from make_fixtures import make
root=Path(os.environ["GSW_LAS_QA_TMP"])
out=root/"reopen-evidence";out.mkdir()
repo="repos/fubukisama/GaussianSplattingWorkbench/"
source="176b724e0a2ad7616a57a4b56f6ba86103426e95";run=46913495754;ident=15629200011
def need(x,s):
    if not x:raise ValueError(s)
def api(p):return json.loads(subprocess.check_output(["gh","api",repo+p]))
def H(b):return hashlib.sha256(b).hexdigest()
def write(n,v):(out/n).write_text(json.dumps(v,ensure_ascii=True,indent=2),encoding="utf8")
need(os.name=="nt" and os.environ.get("GITHUB_ACTIONS")=="true","remote owned fixtures only")
a=api("actions/artifacts/"+str(ident));w=a["workflow_run"]
need(a["name"]=="native-windows-failed-run-diagnostics" and a["id"]==ident and not a["expired"] and w["id"]==run and w["head_sha"]==source and w["repository_id"]==w["head_repository_id"]==1286130219 and a["digest"]=="sha256:0f3365339459940531eadf884d1dbb47a3f642aa7b35333abfdd3b67430f9287","wrong diagnostic transport")
p=root/"frozen.zip"
with p.open("xb") as f:subprocess.run(["gh","api",repo+f"actions/artifacts/{ident}/zip"],stdout=f,check=True)
with p.open("rb") as f:need(p.stat().st_size==a["size_in_bytes"] and "sha256:"+hashlib.file_digest(f,"sha256").hexdigest()==a["digest"],"transport differs")
image=root/"frozen";image.mkdir()
with zipfile.ZipFile(p) as z:
    members=z.infolist();need(sum(i.file_size for i in members)<2*1024**3,"oversize")
    for i in members:
        path=Path(i.filename);need(not path.is_absolute() and not path.drive and ".." not in path.parts and not i.filename.startswith(("/","\\")) and (i.external_attr>>16)&0o170000!=0o120000,"unsafe recorded path")
    z.extractall(image)
exe=image/"bin/Gaussian Scene Workbench.exe"; need(exe.is_file(),"missing tested GUI")
home=root/"run";home.mkdir();cases=home/"external";make(cases)
temp=home/"tmp";temp.mkdir();sessions=home/"sessions";sessions.mkdir();results=home/"outputs";results.mkdir()
env=dict(os.environ,TMP=str(temp),TEMP=str(temp),TMPDIR=str(temp),GSW_UNTITLED_ROOT=str(sessions),GSW_LAS_QA_OUTPUT=str(results),GSW_FORCE_POINT_PAGING="0",QT_OPENGL="software",QT_FORCE_STDERR_LOGGING="1")
for key in ("GH_TOKEN","GITHUB_TOKEN","QT_PLUGIN_PATH","QT_QPA_PLATFORM_PLUGIN_PATH"):env.pop(key,None)
app=subprocess.Popen([str(exe),"--smoke-test-las-points",str(cases),"--language","en_US","--theme","dark"],cwd=exe.parent,env=env)
start=time.monotonic();trace=[];captured=False;arc={};opened=None
try:
    while app.poll() is None and time.monotonic()-start<130:
        f=results/"trace.txt"
        if f.exists():
            lines=f.read_text(encoding="utf8",errors="replace").splitlines()
            for l in lines[len(trace):]:
                trace.append({"s":round(time.monotonic()-start,3),"state":l})
                if l.startswith("PASS portable reopen"):opened=trace[-1]["s"]
        if not captured and any("truncated compressed input" in row["state"] for row in trace):
            for pk in list(temp.glob("*/moved/portable.gsw"))+list(temp.glob("*/survey.gsw")):
                try:
                    with zipfile.ZipFile(pk) as z:
                        m=json.loads(z.read("project.json"));collection=m["sceneCollection"]
                        layer=next(o for o in collection["objects"] if o["id"]==collection["activeId"])
                        rel=layer["path"];names=z.namelist()
                        def read_rel(rel):
                            possible=[n for n in names if n==rel or n.endswith("/"+rel)]
                            need(len(possible)==1,"unknown archived path");return z.read(possible[0])
                        meta=layer["lasCloud"];model=read_rel(rel);points=read_rel(rel.rsplit("/",1)[0]+"/source.lasblob")
                        arc={"activeSurvey":meta["name"],"count":meta["pointCount"],"intensityView":layer["intensityView"],
                             "workingShaMatches":H(model)==meta["workingSha256"],"sourceShaMatches":H(points)==meta["sourceSha256"],
                             "sourceIsGrid":H(points)==H((home/"originals-away/調査_測量.laz" if (home/"originals-away/調査_測量.laz").exists() else cases/"調査_測量.laz").read_bytes()),"activeIdPresent":bool(layer["id"])}
                    shutil.copyfile(pk,out/"frozen-portable.gsw");captured=True;break
                except (FileNotFoundError,PermissionError,zipfile.BadZipFile):pass
        time.sleep(.02)
finally:
    if app.poll() is None:app.kill()
    app.wait(timeout=15)
    if (results/"trace.txt").exists():
        rows=(results/"trace.txt").read_text(encoding="utf8",errors="replace").splitlines()
        for l in rows[len(trace):]:trace.append({"s":round(time.monotonic()-start,3),"state":l})
    for n in ("rgb.png","intensity.png","trace.txt"):
        if (results/n).exists():shutil.copyfile(results/n,out/n)
    verdict={"diagnosticOnly":True,"product":source,"originalRun":run,"artifact":ident,"exe":H(exe.read_bytes()),"exit":app.returncode,"archive":arc,"trace":trace,"secondsAfterOpen":None if opened is None else round(trace[-1]["s"]-opened,3)}
    write("observation.json",verdict);print(json.dumps(verdict,ensure_ascii=True))
need(app.returncode==2 and captured and opened is not None and trace[-1]["state"].startswith("FAIL original point attributes") and arc["workingShaMatches"] and arc["sourceShaMatches"] and arc["sourceIsGrid"] and arc["intensityView"] and arc["count"]==1271,"original outcome or archive mismatch; inspect retained diagnostic evidence")
