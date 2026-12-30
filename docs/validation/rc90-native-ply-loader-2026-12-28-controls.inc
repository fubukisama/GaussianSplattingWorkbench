// SPDX-License-Identifier: MIT
// Include via RC90_CHECKS in the companion probe (see the report).
namespace {
const QByteArray head="ply\nformat ascii 1.0\ncomment unit m\nelement vertex 2\n"
    "property double x\nproperty double y\nproperty double z\nproperty uchar red\n"
    "property uchar green\nproperty uchar blue\nend_header\n";
const auto red=head+"1 0 0 255 0 0\n2 0 0 255 0 0\n";
const auto blue=head+"8 0 0 0 0 255\n9 0 0 0 0 255\n";
const auto stamp=1700000000000LL;

bool oldIndex(const QDir &root,bool seed) {
    // Ensure the folded legacy key and the new all-lowercase key really coincide.
    CHECK(root.absolutePath().toCaseFolded()==root.absolutePath());
    const auto a=root.filePath("Scan.ply"), b=root.filePath("scan.ply");
    if(seed) {
        CHECK(root.isEmpty() && red.size()==blue.size());
        CHECK(writeNew(a,red,stamp) && writeNew(b,blue,stamp));
        const auto first=Loader::load(a,10,1);
        CHECK(first.isValid() && first.pointCache.sourcePath==a && first.coordinates.globalMinimum.x==1);
        CHECK(first.pointCache.indexPath==PointCloudCache::indexPathForSource(b));
        // RC82 reproduces the wrong lookup even before loading the other source.
        CHECK(PointCloudCache::loadForSource(b).sourcePath==a);
        return true;
    }
    const auto ha=digest(a), hb=digest(b);
    CHECK(!ha.isEmpty() && !hb.isEmpty() && ha!=hb);
    QFile prior(PointCloudCache::indexPathForSource(b));
    CHECK(prior.open(QIODevice::ReadOnly));
    CHECK(QJsonDocument::fromJson(prior.readAll()).object()["sourcePath"].toString()==a);
    prior.close();
    CHECK(!PointCloudCache::loadForSource(b).isValid());
    const auto y=Loader::load(b,10,1), x=Loader::load(a,10,1);
    CHECK(x.isValid() && y.isValid() && x.pointCache.dataPath!=y.pointCache.dataPath);
    CHECK(x.coordinates.globalMinimum.x==1 && y.coordinates.globalMinimum.x==8);
    CHECK(PointCloudCache::loadForSource(a).dataPath==x.pointCache.dataPath);
    CHECK(PointCloudCache::loadForSource(b).dataPath==y.pointCache.dataPath);
    CHECK(ha==digest(a) && hb==digest(b));
    return true;
}

bool binaryPair(const QDir &src,QJsonObject &out) {
    // Generated small fixtures only. A comment makes both copies the same size.
    QFile a(src.filePath("station.ply")), b(src.filePath("text.ply"));
    CHECK(a.size()>b.size()+12 && a.size()<600000 && b.size()>500000);
    CHECK(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
    auto station=a.readAll(), text=b.readAll();
    const auto pos=text.indexOf("end_header\n");
    CHECK(pos>0 && pos<4096);
    text.insert(pos,"comment "+QByteArray(station.size()-text.size()-9,'p')+"\n");
    CHECK(station.size()==text.size());
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    QDir d(tmp.path());
    const auto upper=d.filePath("Station.ply"), lower=d.filePath("station.ply"), ref=d.filePath("control.ply");
    CHECK(writeNew(upper,station,stamp) && writeNew(lower,text,stamp) && writeNew(ref,text,stamp));
    const auto ha=digest(upper), hb=digest(lower);
    CHECK(!ha.isEmpty() && !hb.isEmpty() && digest(ref)==hb && ha!=hb);
    for(bool cut : {false,true}) {
        LoaderResourcePolicy policy;
        if (cut) {
            policy.savedPointDeletion=QBitArray(8192);
            policy.savedPointDeletion.setBit(0);
            policy.savedPointDeletion.setBit(5);
        }
        auto page=[&](const QString &p) {
            return Loader::load(p,Loader::DefaultMaximumPreviewPoints,1,Loader::DefaultMaximumResidentMeshVertices,
                Loader::DefaultMaximumResidentMeshFaces,Loader::DefaultMaximumResidentMeshBytes,policy);
        };
        const auto x=page(upper), base=page(ref), y=page(lower);
        CHECK(x.isValid() && base.isValid() && y.isValid());
        const auto first=digest(x.pointCache.dataPath),expected=digest(base.pointCache.dataPath),actual=digest(y.pointCache.dataPath);
        CHECK(!first.isEmpty() && !expected.isEmpty() && first!=expected);
        CHECK(y.pointCache.fullPointCount==(cut?8190:8192));
        CHECK(page(upper).pointCache.dataPath==x.pointCache.dataPath && page(lower).pointCache.dataPath==y.pointCache.dataPath);
        out[cut?"with_deletion":"all"]=QJsonObject{
            {"first",first},{"expected_second",expected},{"actual_second",actual},
            {"selected_correct_path",y.pointCache.sourcePath==lower},
            {"frame_matches_control",coordinates(y)==coordinates(base)},
            {"actual_x",y.coordinates.globalMinimum.x},{"expected_x",base.coordinates.globalMinimum.x},
            {"points",y.pointCache.fullPointCount}};
    }
    CHECK(ha==digest(upper) && hb==digest(lower) && hb==digest(ref));
    return true;
}

bool invalidation(QJsonObject &out) {
    QTemporaryDir work;
    CHECK(work.isValid());
    const auto p=QDir(work.path()).filePath("測量 雲.ply");
    const auto old=p+".first", second=p+".second", third=p+".third";
    CHECK(writeNew(p,red,stamp));
    const auto h1=digest(p);
    const auto x=Loader::load(p,10,1);
    CHECK(x.isValid() && x.coordinates.globalMinimum.x==1);
    CHECK(QFile::rename(p,old) && writeNew(p,blue,stamp+1000));
    const auto h2=digest(p);
    CHECK(!PointCloudCache::loadForSource(p).isValid());
    const auto y=Loader::load(p,10,1);
    CHECK(y.isValid() && y.coordinates.globalMinimum.x==8);
    CHECK(QFile::rename(p,second) && writeNew(p,red+"\n",stamp+1000));
    const auto h3=digest(p);
    CHECK(!PointCloudCache::loadForSource(p).isValid());
    const auto z=Loader::load(p,10,1);
    CHECK(z.isValid() && z.coordinates.globalMinimum.x==1);
    auto masked=[&](const QBitArray &bits) {
        LoaderResourcePolicy r;
        r.savedPointDeletion=bits;
        return Loader::load(p,10,1,Loader::DefaultMaximumResidentMeshVertices,
            Loader::DefaultMaximumResidentMeshFaces,Loader::DefaultMaximumResidentMeshBytes,r);
    };
    QBitArray first(2), last(2);
    first.setBit(0);last.setBit(1);
    const auto left=masked(first),right=masked(last);
    CHECK(left.isValid() && right.isValid() && left.appliedPagedDeletion==first && right.appliedPagedDeletion==last);
    CHECK(left.pointCache.fullPointCount==1 && right.pointCache.fullPointCount==1);
    CHECK(left.pointCache.dataPath!=right.pointCache.dataPath && left.pointCache.dataPath!=z.pointCache.dataPath);
    // The frame tracks the original rows, even when one point was deleted.
    CHECK(coordinates(left)==coordinates(z) && coordinates(right)==coordinates(z));
    const auto pageX=[](const PointCloudData &d) {
        auto page=PointCloudCache::readNode(d.pointCache,d.pointCache.rootNode);
        if (!page.isValid() || page.vertices.size()!=1) return -1.;
        auto &v=page.vertices.at(0);
        return d.coordinates.globalFromLocal({v.x,v.y,v.z}).x;
    };
    CHECK(pageX(left)==2 && pageX(right)==1);
    out["kept_x"]=QJsonArray{pageX(left),pageX(right)};
    const auto bad=masked(QBitArray(3,true));
    CHECK(!bad.isValid() && !bad.error.isEmpty() && !bad.pointCache.isValid());
    CHECK(masked(first).pointCache.dataPath==left.pointCache.dataPath);
    CHECK(Loader::load(p,10,1).pointCache.dataPath==z.pointCache.dataPath);
    CHECK(QFile::rename(p,third) && writeNew(p,head+"1 0 0 255 0 0\n",stamp+2000));
    const auto partial=Loader::load(p,10,1);
    CHECK(!partial.isValid() && !partial.pointCache.isValid() && !partial.error.isEmpty());
    CHECK(!PointCloudCache::loadForSource(p).isValid());
    CHECK(QFile::rename(p,p+".short") && writeNew(p,blue,stamp+3000));
    const auto retry=Loader::load(p,10,1);
    CHECK(retry.isValid() && retry.coordinates.globalMinimum.x==8 && retry.pointCache.sourcePath==p);
    CHECK(!h1.isEmpty() && !h2.isEmpty() && !h3.isEmpty());
    CHECK(h1==digest(old) && h2==digest(second) && h3==digest(third) && h2==digest(p));
    out["mask_error"]=bad.error;
    out["incomplete_error"]=partial.error;
    out["retained"]=QJsonArray{h1,h2,h3};
    return true;
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    QJsonObject out;
    if(argc==2 && args[1]=="invalidation") {
        if(!invalidation(out))return 1;
    } else if(argc==3 && args[1]=="binary") {
        if(!binaryPair(QDir(args[2]),out))return 1;
    } else if(argc==3 && (args[1]=="seed" || args[1]=="check")) {
        QDir dir(args[2]);
        if(!dir.isAbsolute() || !dir.exists() || !oldIndex(dir,args[1]=="seed"))return 1;
        out[args[1]]=true;
    } else return 2;
    std::puts(QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
}
