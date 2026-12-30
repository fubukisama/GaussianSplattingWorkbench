from pathlib import Path
import hashlib,json,struct,subprocess,sys,tempfile
def sha(data):
    return hashlib.sha256(data).hexdigest()
def files(path):
    return {p.name:p.read_bytes() for p in sorted(path.iterdir())}
apps=[Path(arg).resolve() for arg in sys.argv[1:]]
assert len(apps)==2
proof={'appSha256':[sha(p.read_bytes()) for p in apps], 'cases':{}}
rows=[(1,2,0,101),(3,4,2,102),(3,4,2,103),(5,5,2,104),(9,8,4,105)]
for fmt,prefix in [('ascii',''),('ascii_float',''),('binary_little_endian','<'),('binary_big_endian','>')]:
    with tempfile.TemporaryDirectory() as tmp:
        d=Path(tmp)
        src=d/'survey A.ply'
        header=('ply\nformat '+fmt+' 1.0\ncomment units cm\nelement vertex 5\nproperty double x\nproperty double y\nproperty double z\nproperty ushort survey_id\nend_header\n').encode()
        body=[struct.pack(prefix+'dddH',*p) if prefix else ('%d %d %d %d\n'%p).encode() for p in rows]
        if fmt=='ascii_float':
            # 4.99999999 rounds onto the internal plane as float32. Keep the
            # declared scalar convention for assignment and the original text.
            header=header.replace(b'ascii_float',b'ascii').replace(b'double',b'float').replace(
                b'end_header',b'property float intensity\nproperty uchar intensity_valid\nend_header')
            body=[p.strip()+b' '+s+b'\n' for p,s in zip(body,[b'0 1',b'1.234567891 1',b'4.2 0',b'2 1',b'3 1'])]
            body[3]=body[3].replace(b'5 5 2',b'4.99999999 5 2')
        original=header+b''.join(body)
        src.write_bytes(original)
        results=[]
        for idx,app in enumerate(apps):
            def run(dest):
                return subprocess.run([app,'--crop-point-cloud',src,dest,'--bounds','0,0,-1,10,10,5','--grid','2,1,1'],capture_output=True,timeout=15)
            dest=d/str(idx)
            a=run(dest)
            assert a.returncode==0 and json.loads(a.stdout)['ok'], (a.returncode,a.stderr)
            content=files(dest)
            assert set(content)=={'tile_0_0_0.ply','tile_1_0_0.ply','crop.json'}
            m=json.loads(content['crop.json'])
            assert m['keptPoints']==5 and m['sourceSha256']==sha(original) and m==json.loads(a.stdout)['result']
            assert b'placementBounds' not in a.stdout and b'placementBounds' not in content['crop.json']
            if fmt=='ascii_float':
                intensity=struct.unpack('f',struct.pack('f',1.234567891))[0]
                assert m['tiles'][0]['intensityRange']==[0,intensity]
                assert m['tiles'][0]['validIntensityCount']==2
            for j,part in enumerate([body[:3],body[3:]]):
                assert content[f'tile_{j}_0_0.ply'].split(b'end_header\n',1)[1]==b''.join(part)
            b=run(dest)
            assert b.returncode==2 and not json.loads(b.stderr)['ok'] and files(dest)==content
            retry=d/('retry'+str(idx))
            c=run(retry)
            assert c.returncode==0 and c.stdout==a.stdout and files(retry)==content
            assert src.read_bytes()==original
            results.append((a.stdout,content,b.stderr))
        assert results[0]==results[1]
        proof['cases'][fmt]={'input':sha(original),'stdout':sha(a.stdout),'existingError':sha(b.stderr),'exitPerVersion':[a.returncode,b.returncode,c.returncode],'identical':{n:sha(buf) for n,buf in content.items()}}
# Exercise the same worker dispatch the desktop uses to prepare new layers.
# Selection is rounded to float32 per field. Layer bounds must reflect the
# retained ASCII decimals. The masked second row must not affect any bound.
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp).resolve()
    src=d/'shifted.ply'
    original=(b'ply\nformat ascii 1.0\ncomment units cm\nelement vertex 4\n'
              b'property float x\nproperty float y\nproperty float z\nproperty ushort survey_id\nend_header\n'
              b'0 4500002.375 0 101\n2 4500000 -4 102\n3 4500004.375 2 103\n4.99999999 4500008.125 4 104\n')
    src.write_bytes(original)
    checks=[]
    for idx,app in enumerate(apps):
        txn=d/f'cloud-crop-{idx}'
        spool=d/f'cloud-crop-spool-{idx}'
        txn.mkdir()
        spool.mkdir()
        req=dict(schema='gsw.crop_request/1',source=str(src),survey={},low=[0,4500000,-4],high=[10,4500010,5],
                 grid=[2,1,1],outside=False,maskBits=4,prepareLayers=True,spool=str(spool),language='en_US',
                 editSourceSha256=sha(original),loadedBytes=len(original),loadedModifiedMs=-1)
        (txn/'mask.bits').write_bytes(b'\x02')
        (txn/'request.json').write_text(json.dumps(req),encoding='utf8')
        result=subprocess.run([app,'--internal-cloud-crop',txn],capture_output=True,timeout=15)
        assert result.returncode==0
        response=json.loads((txn/'result.json').read_bytes())
        assert response['ok'] and response['manifest']['keptPoints']==3 and src.read_bytes()==original
        published=files(txn/'tiles')
        assert b'placementBounds' not in published['crop.json']
        assert [t['count'] for t in response['manifest']['tiles']]==[2,1]
        if idx:
            first=[0,4500002.375,0]
            last=[4.99999999,4500008.125,4]
            placement=[t.pop('placementBounds') for t in response['manifest']['tiles']]
            assert placement==[[first,first,[3,4500004.375,2]],[last,last,last]]
        assert response['manifest']==json.loads(published['crop.json'])
        checks.append((published,response))
    assert checks[0]==checks[1]
    proof['privateWorker']={'input':sha(original),'exitCodes':[0,0],'tilePointCounts':[2,1],
                            'candidateBounds':placement,'identical':{n:sha(buf) for n,buf in published.items()}}
print(json.dumps(proof,indent=2))
