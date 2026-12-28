// Append to the benchmark up to (but excluding) its original main().
bool crossCheck(const QDir &dir, QJsonObject &out) {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QDir d(tmp.path());
    REQUIRE(init(d));
    const auto names=dir.entryList({"*.gsw"},QDir::Files,QDir::Name);
    REQUIRE(names.size()==7);
    int layers=0,bound=0;
    for (const auto &name:names) {
        const auto package=dir.filePath(name), before=sum(package);
        WorkspaceDocument doc;
        const bool hasBinding=!name.startsWith("legacy-");
        REQUIRE(!before.isEmpty() && doc.load(package,&error) && intact(doc,hasBinding));
        layers+=doc.sceneObjects().size();
        if (hasBinding) bound+=doc.sceneObjects().size();
        REQUIRE(sum(package)==before);
    }
    REQUIRE(layers==24 && bound==15);

    const auto source=d.filePath("scan.e57"), target=d.filePath("capture.gsw");
    REQUIRE(writeScan(source,24577,false,5));
    const auto original=sum(source);
    WorkspaceDocument doc;
    REQUIRE(!original.isEmpty() && doc.create(d.filePath("linked/work"),&error));
    auto r=readE57Stations(source,doc.rootPath());
    REQUIRE(r.stage && r.layers.size()==5 && doc.adoptE57Stations(r.layers,false,true,&error));
    r.stage->setAutoRemove(false);
    REQUIRE(doc.save(target,&error) && intact(doc,true));
    const auto active=doc.sceneCollectionJson();
    const auto old=sum(target);
    qint64 atSave=-1, atOpen=-1;
    auto interrupt=[](qint64 &when,qint64 done,qint64 total) {
        if (done>=256*1024 && done<total) {when=done;return false;}
        return true;
    };
    doc.setPackageProgress([&](qint64 n,qint64 total){return interrupt(atSave,n,total);});
    REQUIRE(!doc.save({},&error) && atSave>=256*1024 && atSave<QFileInfo(r.layers[0].path).size());
    REQUIRE(!old.isEmpty() && sum(target)==old && active==doc.sceneCollectionJson());
    doc.setPackageProgress({});
    REQUIRE(doc.save({},&error) && intact(doc,true));
    const auto published=sum(target);
    const auto state=doc.sceneCollectionJson();
    doc.setPackageProgress([&](qint64 n,qint64 total){return interrupt(atOpen,n,total);});
    REQUIRE(!doc.load(target,&error) && atOpen>=256*1024 && atOpen<QFileInfo(r.layers[0].path).size());
    REQUIRE(!published.isEmpty() && sum(target)==published && state==doc.sceneCollectionJson());
    doc.setPackageProgress({});
    REQUIRE(doc.load(target,&error) && intact(doc,true));
    for (int i=0;i<5;++i) REQUIRE(sum(r.layers[i].path)==sum(doc.sceneObjects()[i].path));
    REQUIRE(sum(source)==original);
    out={{"cross_read_files",names.size()},{"layers",layers},{"bound",bound},
         {"cancel_save_bytes",atSave},{"cancel_open_bytes",atOpen},{"retried",true},
         {"source_sha256",original}};
    return true;
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(argc!=2) return 2;
    QJsonObject report;
    if (!crossCheck(QDir(app.arguments()[1]),report)) return 1;
    std::puts(QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
}
