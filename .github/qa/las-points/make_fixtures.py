"""Author external, losslessly compressed fixtures using laspy + lazrs, not LASzip."""
from pathlib import Path
import os
import sys
if os.environ.get("GSW_LAS_QA_SITE"):sys.path.insert(0,os.environ["GSW_LAS_QA_SITE"])
import laspy
import numpy as np

def make(root):
    root.mkdir(parents=True,exist_ok=True)
    for version,fmt in (("1.2",0),("1.3",1),("1.2",2),("1.2",3),("1.4",6),("1.4",7),("1.4",8)):
        h=laspy.LasHeader(version=version,point_format=fmt)
        h.scales=np.array([0.001,0.002,0.00025]);h.offsets=np.array([650000.125,4500000.25,120.5])
        if fmt>=6:
            h.global_encoding.wkt=True
            h.vlrs.append(laspy.VLR(user_id="LASF_Projection",record_id=2112,description="known test coordinates",record_data=b'LOCAL_CS["Survey grid",UNIT["metre",1]]\0'))
        elif fmt==3:
            import struct
            h.vlrs.append(laspy.VLR(user_id="LASF_Projection",record_id=34735,record_data=struct.pack("<12H",1,1,0,2,1024,0,1,1,3072,0,1,32654)))
        ls=laspy.LasData(h)
        ls.X=np.array([-201,0,108,2003,99017]);ls.Y=np.array([300,0,-408,19,19999]);ls.Z=np.array([129,-3,497,8000,-1201])
        ls.intensity=np.array([0,1,4096,32768,65535],dtype="u2")
        ls.return_number=[1,2,1,3,10 if fmt>=6 else 5];ls.number_of_returns=[1,2,2,4,12 if fmt>=6 else 5]
        ls.classification=[0,2,6,17,205 if fmt>=6 else 31]
        if fmt in (1,3,6,7,8):ls.gps_time=[0.0,14301.125,0.5,-10.25,123456789.125]
        ls.synthetic=[0,0,1,1,0];ls.key_point=[0,1,0,1,1];ls.withheld=[1,0,0,1,0]
        ls.point_source_id=[10,20,30,40,50];ls.user_data=[9,99,100,123,255]
        if fmt>=6:
            if fmt==8:ls.nir=[0,257,12345,65534,65535]
            ls.overlap=[0,1,0,1,1];ls.scanner_channel=[0,1,2,3,0]
            ls.scan_angle=[-100,40,200,300,-2000]
        else: ls.scan_angle_rank=[-30,0,4,11,21]
        if fmt in (2,3,7,8):
            ls.red=[0,17,2048,63001,65535];ls.green=[65535,0,32768,242,9001];ls.blue=[12345,65534,0,301,9876]
        for ext in ("las","laz"):
            ls.write(root/f"points-{fmt}.{ext}",laz_backend=laspy.LazBackend.Lazrs)
    from laspy.vlrs.vlrlist import VLRList
    from struct import pack_into
    ls=laspy.read(root/"points-8.las")
    ls.evlrs=VLRList(list(ls.vlrs));ls.header.vlrs.clear()
    for ext in ("las","laz"):ls.write(root/("evlr."+ext),laz_backend=laspy.LazBackend.Lazrs)
    plain=(root/"points-3.las").read_bytes();(root/"truncated.las").write_bytes(plain[:-5])
    zipped=(root/"points-8.laz").read_bytes()
    start=int.from_bytes(zipped[96:100],"little")
    (root/"truncated.laz").write_bytes(zipped[:start+6])
    damaged=bytearray(zipped);pack_into("<q",damaged,start,len(zipped)+9);(root/"broken-table.laz").write_bytes(damaged)
    data=bytearray(plain);pack_into("<d",data,131,float("nan"));(root/"bad-scale.las").write_bytes(data)
    ls=laspy.read(root/"points-3.las");ls.add_extra_dim(laspy.ExtraBytesParams(name="confidence",type="f8"));ls.write(root/"extra.las")
    ls=laspy.LasData(laspy.LasHeader(version="1.3",point_format=4));ls.X=np.array([1,2]);ls.write(root/"wave.las")
    ls=laspy.read(root/"points-3.las");ls.vlrs.append(laspy.VLR(user_id="SurveyVendor",record_id=123,record_data=b"keep this field"))
    ls.write(root/"unknown-vlr.las")
    ls.vlrs[-1]=laspy.VLR(user_id="copc",record_id=1,record_data=b"spatial index");ls.write(root/"copc.laz",laz_backend=laspy.LazBackend.Lazrs)
    # ScaleAwarePointRecord captures the header axes at construction. Bind the
    # survey frame first, or laspy will rescale already-assigned raw integers.
    gh=laspy.LasHeader(version="1.4",point_format=7)
    gh.scales=np.array([.001,.001,.001]);gh.offsets=np.array([650000.125,4500000.25,101.5])
    g=laspy.LasData(gh)
    x,y=np.meshgrid(np.arange(41),np.arange(31));x=x.ravel();y=y.ravel()
    g.X=x*64;g.Y=y*64;g.Z=np.zeros(len(x),dtype="i4");g.intensity=x*1200
    g.red=np.full(len(x),60000);g.green=np.full(len(x),6000);g.blue=np.full(len(x),8000)
    g.classification=(x%8).astype("u1");g.return_number=np.ones(len(x),dtype="u1");g.number_of_returns=g.return_number
    g.write(root/"調査_測量.laz",laz_backend=laspy.LazBackend.Lazrs)
    actual=laspy.read(root/"調査_測量.laz",laz_backend=laspy.LazBackend.Lazrs)
    if not (np.array_equal(actual.X,x*64) and np.array_equal(actual.Y,y*64) and np.all(actual.Z==0)
            and np.array_equal(actual.intensity,x*1200) and np.unique(actual.Y).size==31):
        raise ValueError("independently written survey is not the expected 41 by 31 physical grid")
    # Large enough to exercise a real queued click on the import progress dialog.
    c=laspy.LasData(laspy.LasHeader(version="1.2",point_format=0));c.X=np.arange(262144,dtype="i4");c.write(root/"cancel.las")
    if not (root/"plain.ply").exists():
        props="property double x\nproperty double y\nproperty double z\nproperty uchar red\nproperty uchar green\nproperty uchar blue\nproperty ushort intensity\nproperty uchar classification\n"
        rows=["650000.000000001 4500000.00000001 -.125 0 64 255 0 2","650000.25 4500000.5 2.75 128 16 16 2145 3","650001.5 4500001 -.75 255 8 0 65535 205"]
        for name,add in (("plain",""),("unrepresentable","property double survey_error\n")):
            (root/(name+".ply")).write_text("ply\nformat ascii 1.0\nelement vertex 3\n"+props+add+"end_header\n"+"\n".join(row+(" 0.875" if add else "") for row in rows)+"\n",encoding="ascii")
if __name__=="__main__":make(Path(sys.argv[1]))
