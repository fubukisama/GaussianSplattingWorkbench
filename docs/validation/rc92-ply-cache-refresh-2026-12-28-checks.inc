// SPDX-License-Identifier: MIT
// Include in the companion native probe with RC92_CHECKS.
#include <QProcess>

namespace {
bool command(const QString &program,const QStringList &args,int code,
             const QString &expected,QJsonObject &reply) {
    QProcess process;
    process.start(program,QStringList{"--rebuild-point-cache"}+args);
    CHECK(process.waitForStarted() && process.waitForFinished(-1));
    CHECK(process.exitStatus()==QProcess::NormalExit && process.exitCode()==code);
    reply=QJsonDocument::fromJson(process.readAllStandardOutput()).object();
    CHECK(reply["status"].toString()==expected);
    return true;
}

bool refresh(const QDir &src,const QString &program,bool binary,QJsonObject &record) {
    QTemporaryDir td;
    CHECK(td.isValid());
    QDir d(td.path());
    CHECK(d.mkdir("alias"));
    const auto p=d.filePath("測量 Case.ply"),old=p+".first",ref=d.filePath("control.ply");
    const auto alias=d.filePath("alias/.././測量 Case.ply");
    const auto stop=d.filePath("cancel.request");
    QByteArray a,b;
    CHECK(inputs(src,binary,a,b) && put(p,a) && put(ref,b) && put(stop,"cancel"));
    const auto ha=hashFile(p),hb=hashFile(ref);
    CHECK(!ha.isEmpty() && !hb.isEmpty() && ha!=hb);
    const auto first=paged(p),truth=paged(ref);
    CHECK(first.isValid() && truth.isValid());
    const auto idx=first.pointCache.indexPath,data=first.pointCache.dataPath;
    CHECK(idx==PointCloudCache::indexPathForSource(alias) && paged(alias).pointCache.dataPath==data);
    LoaderResourcePolicy edits;
    edits.savedPointDeletion.resize(first.sourceVertexCount);
    edits.savedPointDeletion.setBit(0);
    const auto edited=paged(p,edits);
    CHECK(edited.isValid() && edited.pointCache.fullPointCount==first.sourceVertexCount-1);
    const auto maskIndex=hashFile(edited.pointCache.indexPath),maskData=hashFile(edited.pointCache.dataPath);
    const auto hi=hashFile(idx),hd=hashFile(data);
    CHECK(!hi.isEmpty() && !hd.isEmpty() && !maskIndex.isEmpty() && !maskData.isEmpty());
    QDir cache(PointCloudCache::cacheDirectoryForSource(p));
    const auto files=[&](){return cache.entryList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);};
    const auto names=files();
    const auto masksKept=[&](){
        return hashFile(edited.pointCache.indexPath)==maskIndex && hashFile(edited.pointCache.dataPath)==maskData;
    };
    const auto unchanged=[&](){
        return hi==hashFile(idx) && hd==hashFile(data) && masksKept() && files()==names && ha==hashFile(old);
    };
    CHECK(QFile::rename(p,old) && put(p,b));
    CHECK(paged(p).pointCache.dataPath==data && unchanged());

    QJsonObject reply;
    CHECK(command(program,{p,"--cancel-file",stop},3,"cancelled",reply));
    CHECK(unchanged() && hashFile(p)==hb);
    edits.pointCacheRefresh.emplace();
    const auto blocked=paged(p,edits);
    CHECK(!blocked.isValid() && blocked.error=="point_cache_refresh_requires_standalone_source");
    LoaderResourcePolicy active;
    active.pointCacheRefresh.emplace();
    active.observation={QByteArray(32,'q'),2,14};
    CHECK(paged(p,active).error==blocked.error);
    active.observation={};
    ResourceBudgetController budget;
    ResourceBudgetPolicy manual;
    manual.mode=ResourceBudgetPolicy::Mode::Manual;
    manual.ramLimitMiB=64;
    manual.gpuLimitMiB=32;
    budget.setPolicy(manual);
    active.reservation=budget.createReservation();
    CHECK(active.reservation->tryResize(1024*1024,0));
    CHECK(!active.reservation->tryResize(128LL*1024*1024,0));
    CHECK(paged(p,active).error==blocked.error && budget.status().reservedRamBytes==1024*1024);
    active.reservation.reset();
    CHECK(!budget.status().reservedRamBytes && unchanged());
    CHECK(!Loader::load(p,0,1).isValid() && !Loader::load(p,1,0).isValid());

    const auto countData=[&](){return cache.entryList({"*.bin"},QDir::Files).size();};
    const auto originalCount=countData();
    for (bool late:{false,true}) {
        bool fired=false;
        active.pointCacheRefresh->cancelled=[&](){
            fired=late?countData()>originalCount:!cache.entryList({"*-build-*"},QDir::Dirs).isEmpty();
            return fired;
        };
        const auto cancelled=paged(p,active);
        CHECK(fired && !cancelled.isValid() && !cancelled.pointCache.isValid());
        CHECK(cancelled.error=="point_cache_refresh_cancelled" && unchanged() && hb==hashFile(p));
    }

    // Replace a synthetic file once, after writing data and before publishing
    // the new index. Size + mtime alone would accept this replacement.
    const auto saved=p+".second", other=p+".third";
    bool switched=false,ok=false;
    active.pointCacheRefresh->cancelled=[&](){
        if(!switched && countData()>originalCount) {
            switched=true;
            ok=QFile::rename(p,saved) && put(p,a);
        }
        return false;
    };
    const auto changed=paged(p,active);
    CHECK(switched && ok && !changed.isValid() && !changed.pointCache.isValid());
    CHECK(changed.error=="point_cache_refresh_source_changed" && unchanged());
    CHECK(ha==hashFile(p) && hb==hashFile(saved));
    CHECK(QFile::rename(p,other) && put(p,b.left(b.size()-16)));
    CHECK(command(program,{p},1,"failed",reply));
    const auto incomplete=reply["error"].toString();
    CHECK(!incomplete.isEmpty() && unchanged());
    CHECK(QFile::rename(p,p+".incomplete") && QFile::rename(saved,p));
    CHECK(command(program,{alias,"--cancel-file",stop+".unused"},0,"rebuilt",reply));
    const auto expected=snapshot(truth);
    const auto current=paged(p);
    CHECK(!expected.isEmpty() && snapshot(current)==expected && current.pointCache.dataPath!=data);
    CHECK(reply["source"]==p && reply["points"]==expected["points"] && reply["coordinates"]==expected["frame"]);
    CHECK(current.pointCache.indexPath==idx && hi!=hashFile(idx));
    CHECK(paged(alias).pointCache.dataPath==current.pointCache.dataPath);
    CHECK(PointCloudCache::loadForSource(p).dataPath==current.pointCache.dataPath);
    CHECK(hd==hashFile(data) && masksKept() && ha==hashFile(old) && ha==hashFile(other));
    CHECK(hb==hashFile(ref) && hb==hashFile(p) && QFileInfo::exists(stop));
    record={{"new_source",hb},{"old_source",ha},{"refresh",expected},
        {"old_mask_index_and_payload_unchanged",true},{"reused_after_refresh",true},
        {"cancelled",QJsonArray{"requested_before_start","during_build","before_index_publication"}},
        {"protected_contexts",QJsonArray{"saved_deletions","observation","reservation"}},
        {"incomplete",incomplete},{"replacement_before_publication",changed.error}};
    return true;
}

bool controls(const QDir &src,const QString &program,QJsonObject &out) {
    QTemporaryDir td;
    CHECK(td.isValid());
    QDir d(td.path());
    QJsonObject receipt;
    CHECK(command(program,{},2,"invalid_arguments",receipt));
    CHECK(command(program,{d.filePath("missing.ply")},2,"expected_ply_file",receipt));
    const QByteArray prefix="ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\n";
    const auto mesh=d.filePath("mesh.ply"),gs=d.filePath("gs.ply");
    CHECK(put(mesh,prefix+"element face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n"));
    QByteArray blob=prefix;
    for(const auto *name:{"opacity","scale_0","scale_1","scale_2","rot_0","rot_1","rot_2","rot_3"})
        blob+="property float "+QByteArray(name)+"\n";
    blob+="end_header\n";
    for(int i=0;i<3;++i)blob+=QByteArray::number(i)+" 0 0 0 0 0 0 1 0 0 0\n";
    CHECK(put(gs,blob));
    for(const auto &p:{mesh,gs}) {
        const auto h=hashFile(p);
        CHECK(command(program,{p},1,"failed",receipt));
        CHECK(receipt["error"]=="point_cache_refresh_requires_plain_points");
        CHECK(!QFile::exists(PointCloudCache::indexPathForSource(p)) && hashFile(p)==h);
    }
    for(const auto kind:{"plain","text","station"}) {
        const auto path=d.filePath(QString(kind)+".ply");
        CHECK(QFile::copy(src.filePath(QString(kind)+".ply"),path));
        const auto hash=hashFile(path);
        const auto first=paged(path);
        const auto expected=snapshot(first);
        CHECK(!expected.isEmpty() && expected["points"].toInteger()==262147);
        CHECK(command(program,{path},0,"rebuilt",receipt));
        const auto hit=paged(path);
        CHECK(hit.pointCache.dataPath!=first.pointCache.dataPath && snapshot(hit)==expected);
        CHECK(receipt["coordinates"]==expected["frame"]);
        CHECK(hashFile(path)==hash && paged(path).pointCache.dataPath==hit.pointCache.dataPath);
        const auto resident=Loader::load(path);
        CHECK(!resident.previewOnly && resident.isValid() && !resident.pointCache.isValid());
        out[kind]=expected;
    }
    return true;
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(argc!=3)return 2;
    QDir src(app.arguments()[1]);
    const auto tool=QFileInfo(app.arguments()[2]).absoluteFilePath();
    QJsonObject ascii,binary,larger;
    if(!refresh(QDir(src.filePath("8192")),tool,false,ascii) ||
       !refresh(QDir(src.filePath("8192")),tool,true,binary) ||
       !controls(QDir(src.filePath("262147")),tool,larger))return 1;
    std::puts(QJsonDocument(QJsonObject{{"ascii",ascii},{"binary",binary},{"larger",larger}})
              .toJson(QJsonDocument::Compact).constData());
}
