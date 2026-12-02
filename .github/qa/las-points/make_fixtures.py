"""Author external, losslessly compressed fixtures using laspy + lazrs, not LASzip."""
from pathlib import Path
import sys
import laspy
import numpy as np

def make(root):
    root.mkdir(parents=True,exist_ok=True)
    for version,fmt in (("1.2",3),("1.3",1),("1.4",8)):
        h=laspy.LasHeader(version=version,point_format=fmt)
        h.scales=np.array([0.001,0.002,0.00025]);h.offsets=np.array([650000.125,4500000.25,120.5])
        if fmt==8:
            h.global_encoding.wkt=True
            h.vlrs.append(laspy.VLR(user_id="LASF_Projection",record_id=2112,description="known test coordinates",record_data=b'LOCAL_CS["Survey grid",UNIT["metre",1]]\0'))
        elif fmt==3:
            import struct
            h.vlrs.append(laspy.VLR(user_id="LASF_Projection",record_id=34735,record_data=struct.pack("<12H",1,1,0,2,1024,0,1,1,3072,0,1,32654)))
        ls=laspy.LasData(h)
        ls.X=np.array([-201,0,108,2003,99017]);ls.Y=np.array([300,0,-408,19,19999]);ls.Z=np.array([129,-3,497,8000,-1201])
        ls.intensity=np.array([0,1,4096,32768,65535],dtype="u2")
        ls.return_number=[1,2,1,3,10 if fmt==8 else 5];ls.number_of_returns=[1,2,2,4,12 if fmt==8 else 5]
        ls.classification=[0,2,6,17,205 if fmt==8 else 31];ls.gps_time=[0.0,14301.125,0.5,-10.25,123456789.125]
        ls.synthetic=[0,0,1,1,0];ls.key_point=[0,1,0,1,1];ls.withheld=[1,0,0,1,0]
        ls.point_source_id=[10,20,30,40,50];ls.user_data=[9,99,100,123,255]
        if fmt==8:
            ls.nir=[0,257,12345,65534,65535];ls.overlap=[0,1,0,1,1];ls.scanner_channel=[0,1,2,3,0]
            ls.scan_angle=[-100,40,200,300,-2000]
        else: ls.scan_angle_rank=[-30,0,4,11,21]
        if fmt!=1:
            ls.red=[0,17,2048,63001,65535];ls.green=[65535,0,32768,242,9001];ls.blue=[12345,65534,0,301,9876]
        for ext in ("las","laz"):
            ls.write(root/f"points-{fmt}.{ext}",laz_backend=laspy.LazBackend.Lazrs)
if __name__=="__main__":make(Path(sys.argv[1]))
