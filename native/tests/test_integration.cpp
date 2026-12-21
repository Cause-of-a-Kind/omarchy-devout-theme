#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include "../integration.h"
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
using Devout::DesktopIntegration;
static QByteArray failSyncDirectory;
static QByteArray childSyncTarget, childFault;
static int childFaultHits=0;
extern "C" int __real_fsync(int fd);
extern "C" int __wrap_fsync(int fd) {
 char buf[4096]; auto link=QByteArray("/proc/self/fd/")+QByteArray::number(fd);
 auto n=::readlink(link.constData(),buf,sizeof buf);
 if(n>0 && childFault.startsWith("intent-")) {
  auto target=QByteArray(buf,n); auto root=qgetenv("HOME")+"/.local/state/devout-integration";
  bool file=false, visible=false;
  struct stat st;
  if(QFileInfo(QString::fromLocal8Bit(target)).path()==QString::fromLocal8Bit(root) && ::fstat(fd,&st)==0 && S_ISREG(st.st_mode)) {
   file=true; QFile f(QString::fromLatin1(link)); if(f.open(QIODevice::ReadOnly)) visible=QJsonDocument::fromJson(f.readAll()).object().contains("changes");
  }
  if(file && childFault=="intent-visible") ::_exit(visible?77:78);
  bool directory=target==root && QFile::exists(QString::fromLocal8Bit(root+"/pending.json"));
  if((file && (childFault=="intent-file-eio" || childFault=="intent-rename")) || (directory && childFault=="intent-directory-eio")) {
   if(childFaultHits++==0) {
    if(childFault=="intent-rename") ::chmod(root.constData(),0500);
    else { errno=EIO; return -1; }
   }
  }
 }
 if(n>0 && !childSyncTarget.isEmpty() && !childFault.startsWith("intent-") && QByteArray(buf,n)==childSyncTarget) {
  if(childFault=="exit") ::_exit(77);
  if(childFaultHits++==0) { errno=EIO; return -1; }
 }
 if(!failSyncDirectory.isEmpty() && n>0 && QByteArray(buf,n)==failSyncDirectory) { failSyncDirectory.clear(); errno=EIO; return -1; }
 return __real_fsync(fd);
}
static void put(QString p, QByteArray b) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); if(!f.open(QIODevice::WriteOnly)) qFatal("fixture write"); f.write(b); }
static QByteArray get(QString p) { QFile f(p); if(!f.open(QIODevice::ReadOnly)) return {}; return f.readAll(); }
static void fixture(QString h) { put(h+"/.config/omarchy/shell.json", R"({"customShellConfig":{"apps":[1,2]},"bar":{"layout":{"left":[{"id":"omarchy.menu"},{"id":"apps"}],"right":[]}}})"); put(h+"/.config/hypr/bindings.lua", "-- personal binds\n"); }
class IntegrationTests: public QObject {
 Q_OBJECT
private slots:
 void shortcutsDoNotAdoptExistingIdenticalContributions() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-adopt-XXXXXX"); auto h=t.path(); fixture(h);
  DesktopIntegration::installShortcuts(h); auto helper=get(h+"/.local/bin/devout-background"), b=get(h+"/.config/hypr/bindings.lua"); DesktopIntegration::uninstall(h);
  put(h+"/.local/bin/devout-background",helper); put(h+"/.config/hypr/bindings.lua",b);
  DesktopIntegration::installShortcuts(h); auto mp=h+"/.local/state/devout-integration/manifest.json"; auto receipt=get(mp); auto when=QFileInfo(mp).lastModified(); auto backups=QDir(h+"/.local/state/devout-integration/backups").entryList(QDir::Dirs|QDir::NoDotAndDotDot);
  auto m=QJsonDocument::fromJson(receipt).object(); QVERIFY(!m["files"].toObject()[".local/bin/devout-background"].toObject()["created"].toBool()); QVERIFY(!m["block_added"].toBool());
  DesktopIntegration::installShortcuts(h); QCOMPARE(get(mp),receipt); QCOMPARE(QFileInfo(mp).lastModified(),when); QCOMPARE(QDir(h+"/.local/state/devout-integration/backups").entryList(QDir::Dirs|QDir::NoDotAndDotDot),backups);
  DesktopIntegration::uninstall(h); QCOMPARE(get(h+"/.local/bin/devout-background"),helper); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b);
 }
 void shortcutMigrationIsExplicitAndLossless() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-migrate-XXXXXX"); auto h=t.path(); fixture(h); DesktopIntegration::install(h);
  auto mp=h+"/.local/state/devout-integration/manifest.json"; auto m=get(mp), s=get(h+"/.config/omarchy/shell.json"), b=get(h+"/.config/hypr/bindings.lua");
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::installShortcuts(h));
  QCOMPARE(get(mp),m); QCOMPARE(get(h+"/.config/omarchy/shell.json"),s); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b);
  DesktopIntegration::uninstall(h); auto pd=h+"/.config/omarchy/plugins/coak.devout"; put(pd+"/.git","marketplace marker"); put(pd+"/personal","keep");
  DesktopIntegration::installShortcuts(h); auto receipt=get(mp);
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h)); QCOMPARE(get(mp),receipt);
  DesktopIntegration::uninstall(h); QCOMPARE(get(pd+"/personal"),QByteArray("keep")); QCOMPARE(get(pd+"/.git"),QByteArray("marketplace marker"));
 }
 void shortcutPreservesEditsAndPinsLinks_data() {
  QTest::addColumn<QString>("kind"); for(auto k:{"helper","block","link","pending","sync"}) QTest::newRow(k)<<QString(k);
 }
 void shortcutPreservesEditsAndPinsLinks() {
  QFETCH(QString,kind); QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-shortcuts-XXXXXX"); auto h=t.path(); fixture(h);
  if(kind=="link") { QFile::rename(h+"/.config/hypr/bindings.lua",h+"/target"); QVERIFY(QFile::link(h+"/target",h+"/.config/hypr/bindings.lua")); QFile::remove(h+"/.config/omarchy/shell.json"); QVERIFY(QFile::link(h+"/missing-shell",h+"/.config/omarchy/shell.json")); }
  if(kind=="sync") { failSyncDirectory=QFile::encodeName(h+"/.config/hypr"); QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::installShortcuts(h)); failSyncDirectory.clear(); }
  else DesktopIntegration::installShortcuts(h,kind=="link");
  if(kind=="helper") put(h+"/.local/bin/devout-background","personal edit");
  if(kind=="block") put(h+"/.config/hypr/bindings.lua",get(h+"/.config/hypr/bindings.lua").replace("Devout-aware","Changed-aware"));
  if(kind=="link") { DesktopIntegration::installShortcuts(h); QFile::remove(h+"/.config/hypr/bindings.lua"); put(h+"/different","keep"); QVERIFY(QFile::link(h+"/different",h+"/.config/hypr/bindings.lua")); }
  if(kind=="pending") put(h+"/.local/state/devout-integration/pending.json","retained intent");
  auto mp=h+"/.local/state/devout-integration/manifest.json", fence=h+"/.local/state/devout-integration/pending.json"; auto m=get(mp), b=get(h+"/.config/hypr/bindings.lua"), helper=get(h+"/.local/bin/devout-background"), intent=get(fence);
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::installShortcuts(h,true)); QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h));
  QCOMPARE(get(mp),m); QCOMPARE(get(fence),intent); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b); QCOMPARE(get(h+"/.local/bin/devout-background"),helper);
 }
 void shortcutLinkCannotAliasMarketplace_data() {
  QTest::addColumn<QString>("relative");
  for(auto p:{".config/omarchy/plugins/coak.devout/qml/BarWidget.qml",".config/omarchy/shell.json",".local/bin/devout-open",".local/bin/devout-background"}) QTest::newRow(p)<<QString(p);
 }
 void shortcutLinkCannotAliasMarketplace() {
  QFETCH(QString,relative);
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-alias-XXXXXX"); auto h=t.path(); fixture(h);
  auto target=h+"/"+relative; auto original=relative==".local/bin/devout-background"?get(":/integration/devout-background"):QByteArray("marketplace-owned"); put(target,original);
  QFile::remove(h+"/.config/hypr/bindings.lua"); QVERIFY(QFile::link(target,h+"/.config/hypr/bindings.lua"));
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::installShortcuts(h,true));
  QCOMPARE(get(target),original); QVERIFY(!QFile::exists(h+"/.local/state/devout-integration/pending.json"));
 }
 void shortcutReceiptRejectsForeignOwnership_data() {
  QTest::addColumn<QString>("kind"); for(auto k:{"file","layout","shell-link","unknown-mode"}) QTest::newRow(k)<<QString(k);
 }
 void shortcutReceiptRejectsForeignOwnership() {
  QFETCH(QString,kind); QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-receipt-XXXXXX"); auto h=t.path(); fixture(h); DesktopIntegration::installShortcuts(h);
  auto mp=h+"/.local/state/devout-integration/manifest.json"; auto m=QJsonDocument::fromJson(get(mp)).object();
  if(kind=="file") { auto files=m["files"].toObject(); files[".local/bin/devout-open"]=files[".local/bin/devout-background"]; m["files"]=files; }
  if(kind=="layout") m["layout_added"]=true;
  if(kind=="shell-link") m["config_symlinks"]=QJsonObject{{".config/omarchy/shell.json",QJsonObject{}}};
  if(kind=="unknown-mode") m["mode"]="unknown";
  put(mp,QJsonDocument(m).toJson()); auto before=get(mp), b=get(h+"/.config/hypr/bindings.lua");
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h));
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::installShortcuts(h));
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h));
  QCOMPARE(get(mp),before); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b);
 }
 void marketplaceTakeoverRefuses_data() {
  QTest::addColumn<QString>("kind");
  for(auto k:{"git-directory","git-file","unowned-identical"}) QTest::newRow(k)<<QString(k);
 }
 void marketplaceTakeoverRefuses() {
  QFETCH(QString,kind); QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-market-XXXXXX"); auto h=t.path(); fixture(h);
  auto pd=h+"/.config/omarchy/plugins/coak.devout";
  if(kind=="unowned-identical") { put(pd+"/manifest.json",get(":/integration/manifest.json")); put(pd+"/qml/BarWidget.qml",get(":/integration/BarWidget.qml")); }
  else { DesktopIntegration::install(h); if(kind=="git-directory") QDir().mkpath(pd+"/.git"); else put(pd+"/.git","gitdir: elsewhere\n"); }
  auto s=get(h+"/.config/omarchy/shell.json"), b=get(h+"/.config/hypr/bindings.lua"), m=get(h+"/.local/state/devout-integration/manifest.json"), widget=get(pd+"/qml/BarWidget.qml");
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h));
  if(kind!="unowned-identical") QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h));
  QCOMPARE(get(h+"/.config/omarchy/shell.json"),s); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b); QCOMPARE(get(h+"/.local/state/devout-integration/manifest.json"),m); QCOMPARE(get(pd+"/qml/BarWidget.qml"),widget);
 }
 void shortcutOnlyRoundTrip_data() {
  QTest::addColumn<QString>("pluginKind"); QTest::addColumn<QString>("shellKind");
  for(auto p:{"dangling-link","file","directory","unreadable-directory","parent-link","absent"}) for(auto s:{"invalid","absent","dangling-link"})
   QTest::newRow(qPrintable(QString(p)+"-shell-"+s))<<QString(p)<<QString(s);
 }
 void shortcutOnlyRoundTrip() {
  QFETCH(QString,pluginKind); QFETCH(QString,shellKind);
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-shortcuts-XXXXXX"); QVERIFY(t.isValid()); auto h=t.path(); fixture(h);
  auto sp=h+"/.config/omarchy/shell.json"; QFile::remove(sp);
  if(shellKind=="invalid") put(sp,"invalid untouched shell");
  if(shellKind=="dangling-link") QVERIFY(QFile::link(h+"/missing-shell",sp));
  auto pd=h+"/.config/omarchy/plugins/coak.devout";
  if(pluginKind=="parent-link") QVERIFY(QFile::link(h+"/missing-marketplace",QFileInfo(pd).path()));
  else QDir().mkpath(QFileInfo(pd).path());
  if(pluginKind=="dangling-link") QVERIFY(QFile::link(h+"/missing-marketplace",pd));
  if(pluginKind=="file") put(pd,"arbitrary plugin path");
  if(pluginKind=="directory" || pluginKind=="unreadable-directory") { put(pd+"/.git","marketplace"); put(pd+"/personal","keep"); QVERIFY(QFile::link(h+"/missing-widget",pd+"/widget")); }
  if(pluginKind=="unreadable-directory") QVERIFY(::chmod(QFile::encodeName(pd).constData(),0000)==0);
  auto restore=qScopeGuard([&]{if(pluginKind=="unreadable-directory") ::chmod(QFile::encodeName(pd).constData(),0700);});
  put(h+"/.local/bin/devout-open","marketplace-independent launcher");
  QProcess p; auto env=QProcessEnvironment::systemEnvironment(); env.insert("HOME",h); p.setProcessEnvironment(env);
  auto run=[&](QString op) { p.start(QCoreApplication::applicationFilePath(),{"--fixture-integration",op,h}); return p.waitForFinished(15000) && p.exitCode()==0; };
  QVERIFY2(run("shortcuts"),p.readAllStandardError().constData());
  auto mp=h+"/.local/state/devout-integration/manifest.json"; auto receipt=get(mp);
  auto m=QJsonDocument::fromJson(receipt).object(); QCOMPARE(m["mode"].toString(),QString("shortcuts")); QCOMPARE(m["files"].toObject().size(),1);
  QVERIFY(!m["layout_added"].toBool()); QCOMPARE(get(h+"/.local/bin/devout-open"),QByteArray("marketplace-independent launcher"));
  QCOMPARE(get(h+"/.local/bin/devout-background"),get(":/integration/devout-background"));
  QVERIFY(run("shortcuts")); QCOMPARE(get(mp),receipt);
  QVERIFY(run("uninstall")); QVERIFY(run("uninstall"));
  QVERIFY(!QFile::exists(h+"/.local/bin/devout-background")); QVERIFY(!QFile::exists(mp));
  QCOMPARE(get(h+"/.config/hypr/bindings.lua"),QByteArray("-- personal binds\n"));
  QCOMPARE(get(h+"/.local/bin/devout-open"),QByteArray("marketplace-independent launcher"));
  if(shellKind=="invalid") QCOMPARE(get(sp),QByteArray("invalid untouched shell"));
  if(shellKind=="absent") QVERIFY(!QFileInfo::exists(sp));
  if(shellKind=="dangling-link") QVERIFY(QFileInfo(sp).isSymLink());
  if(pluginKind=="dangling-link") QVERIFY(QFileInfo(pd).isSymLink());
  if(pluginKind=="parent-link") QVERIFY(QFileInfo(QFileInfo(pd).path()).isSymLink());
  if(pluginKind=="file") QCOMPARE(get(pd),QByteArray("arbitrary plugin path"));
  if(pluginKind=="unreadable-directory") { struct stat st; QVERIFY(::lstat(QFile::encodeName(pd).constData(),&st)==0); QCOMPARE(st.st_mode&0777,mode_t(0000)); QVERIFY(::chmod(QFile::encodeName(pd).constData(),0700)==0); }
  if(pluginKind=="directory" || pluginKind=="unreadable-directory") { QCOMPARE(get(pd+"/.git"),QByteArray("marketplace")); QCOMPARE(get(pd+"/personal"),QByteArray("keep")); QVERIFY(QFileInfo(pd+"/widget").isSymLink()); }
  if(pluginKind=="absent") QVERIFY(!QFileInfo::exists(pd));
 }
 void conflictsRefuseBeforeWrites_data() {
  QTest::addColumn<QString>("kind");
  for(auto k:{"helper","plugin-extra","shell-json","layout","duplicate","block","manifest","ancestor-link","leaf-link","fifo"}) QTest::newRow(k)<<QString(k);
 }
 void conflictsRefuseBeforeWrites() {
  QFETCH(QString,kind);
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h);
  if(kind=="helper") put(h+"/.local/bin/devout-open","personal");
  if(kind=="plugin-extra") put(h+"/.config/omarchy/plugins/coak.devout/personal","x");
  if(kind=="shell-json") put(h+"/.config/omarchy/shell.json","not JSON");
  if(kind=="layout") put(h+"/.config/omarchy/shell.json",R"({"bar":{"layout":{"left":[]}}})");
  if(kind=="duplicate") put(h+"/.config/omarchy/shell.json",R"({"bar":{"layout":{"left":[{"id":"omarchy.menu"},{"id":"coak.devout"}],"right":[{"id":"coak.devout"}]}}})");
  if(kind=="block") put(h+"/.config/hypr/bindings.lua","\n-- BEGIN devout-integration (managed)\nchanged\n");
  if(kind=="manifest") put(h+"/.local/state/devout-integration/manifest.json",R"({"version":1,"files":{"../../escape":{}}})");
  if(kind=="ancestor-link") { QDir(h+"/.config/hypr").rename("bindings.lua","old"); QDir().mkpath(h+"/elsewhere"); QFile::remove(h+"/.config/hypr/old"); QDir().rmdir(h+"/.config/hypr"); QVERIFY(QFile::link(h+"/elsewhere",h+"/.config/hypr")); }
  if(kind=="leaf-link") { QFile::rename(h+"/.config/hypr/bindings.lua",h+"/target"); QVERIFY(QFile::link(h+"/target",h+"/.config/hypr/bindings.lua")); }
  if(kind=="fifo") { QFile::remove(h+"/.config/hypr/bindings.lua"); QVERIFY(::mkfifo(QFile::encodeName(h+"/.config/hypr/bindings.lua").constData(),0600)==0); }
  auto before=get(h+"/.config/omarchy/shell.json");
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h));
  QCOMPARE(get(h+"/.config/omarchy/shell.json"),before);
  if(kind!="helper") QVERIFY(!QFile::exists(h+"/.local/bin/devout-open"));
 }
 void uninstallPreservesLaterEdits_data() {
  QTest::addColumn<QString>("kind"); for(auto k:{"helper","block","layout"}) QTest::newRow(k)<<QString(k);
 }
 void uninstallPreservesLaterEdits() {
  QFETCH(QString,kind); QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h); DesktopIntegration::install(h);
  if(kind=="helper") put(h+"/.local/bin/devout-open","personal edit");
  if(kind=="block") put(h+"/.config/hypr/bindings.lua",get(h+"/.config/hypr/bindings.lua").replace("Devout-aware","Changed-aware"));
  if(kind=="layout") { auto d=QJsonDocument::fromJson(get(h+"/.config/omarchy/shell.json")).object(); auto b=d["bar"].toObject(); auto l=b["layout"].toObject(); auto a=l["left"].toArray(); a[1]=QJsonObject{{"id","coak.devout"},{"personal",true}}; l["left"]=a; b["layout"]=l; d["bar"]=b; put(h+"/.config/omarchy/shell.json",QJsonDocument(d).toJson()); }
  auto s=get(h+"/.config/omarchy/shell.json"), b=get(h+"/.config/hypr/bindings.lua"), o=get(h+"/.local/bin/devout-open");
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h));
  QCOMPARE(get(h+"/.local/bin/devout-open"),o); QCOMPARE(get(h+"/.config/omarchy/shell.json"),s); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b);
  QVERIFY(QFile::exists(h+"/.local/state/devout-integration/manifest.json"));
 }
 void authorizedConfigLinkPreservedAndPinned() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h);
  QFile::rename(h+"/.config/hypr/bindings.lua",h+"/target"); QVERIFY(QFile::link(h+"/target",h+"/.config/hypr/bindings.lua"));
  DesktopIntegration::install(h,true); QVERIFY(QFileInfo(h+"/.config/hypr/bindings.lua").isSymLink()); QVERIFY(get(h+"/target").contains("BEGIN devout"));
  DesktopIntegration::install(h); DesktopIntegration::uninstall(h); QVERIFY(QFileInfo(h+"/.config/hypr/bindings.lua").isSymLink()); QCOMPARE(get(h+"/target"),QByteArray("-- personal binds\n"));
  DesktopIntegration::install(h,true); QFile::remove(h+"/.config/hypr/bindings.lua"); put(h+"/different","different"); QVERIFY(QFile::link(h+"/different",h+"/.config/hypr/bindings.lua"));
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h,true)); QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h)); QCOMPARE(get(h+"/different"),QByteArray("different"));
 }
 void backupPrivateAndIdempotent() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h); auto s=get(h+"/.config/omarchy/shell.json");
  DesktopIntegration::install(h); auto mp=h+"/.local/state/devout-integration/manifest.json"; auto m=get(mp); auto when=QFileInfo(mp).lastModified();
  auto backups=QDir(h+"/.local/state/devout-integration/backups").entryList(QDir::Dirs|QDir::NoDotAndDotDot); QVERIFY(!backups.isEmpty());
  auto root=h+"/.local/state/devout-integration/backups/"+backups[0]; QCOMPARE(get(root+"/.config/omarchy/shell.json"),s);
  struct stat st; QVERIFY(::stat(QFile::encodeName(mp).constData(),&st)==0); QCOMPARE(st.st_mode&0777,mode_t(0600)); QVERIFY(::stat(QFile::encodeName(root).constData(),&st)==0); QCOMPARE(st.st_mode&0777,mode_t(0700));
  DesktopIntegration::install(h); QCOMPARE(get(mp),m); QCOMPARE(QFileInfo(mp).lastModified(),when); QCOMPARE(QDir(h+"/.local/state/devout-integration/backups").entryList(QDir::Dirs|QDir::NoDotAndDotDot),backups);
  put(h+"/.config/omarchy/plugins/coak.devout/personal","keep"); put(h+"/.local/share/devout/generated/personal","keep");
  put(h+"/.config/hypr/bindings.lua",get(h+"/.config/hypr/bindings.lua")+"-- later edit\n"); DesktopIntegration::uninstall(h);
  QCOMPARE(get(h+"/.config/hypr/bindings.lua"),QByteArray("-- personal binds\n-- later edit\n")); QCOMPARE(get(h+"/.config/omarchy/plugins/coak.devout/personal"),QByteArray("keep")); QCOMPARE(get(h+"/.local/share/devout/generated/personal"),QByteArray("keep")); DesktopIntegration::uninstall(h);
 }
 void helperRoutesFixedArgv_data() {
  QTest::addColumn<QString>("mode"); QTest::addColumn<QByteArray>("output"); QTest::addColumn<int>("exitCode"); QTest::addColumn<QByteArray>("expected");
  for(auto mode:{"legacy","clean-shortcuts","migrated-shortcuts"}) {
   QTest::newRow(qPrintable(QString(mode)+"-devout"))<<QString(mode)<<QByteArray("Devout\n")<<0<<QByteArray("focus:<org[.]coak[.]Devout><devout>\n");
   QTest::newRow(qPrintable(QString(mode)+"-stock"))<<QString(mode)<<QByteArray("Other\n")<<0<<QByteArray("omarchy:<menu><toggle><background>\n");
   QTest::newRow(qPrintable(QString(mode)+"-ambiguous"))<<QString(mode)<<QByteArray("Devout\nOther\n")<<1<<QByteArray();
   QTest::newRow(qPrintable(QString(mode)+"-empty"))<<QString(mode)<<QByteArray()<<1<<QByteArray();
   QTest::newRow(qPrintable(QString(mode)+"-double-newline"))<<QString(mode)<<QByteArray("Devout\n\n")<<1<<QByteArray();
   QTest::newRow(qPrintable(QString(mode)+"-crlf"))<<QString(mode)<<QByteArray("Devout\r\n")<<1<<QByteArray();
  }
 }
 void helperRoutesFixedArgv() {
  QFETCH(QString,mode); QFETCH(QByteArray,output); QFETCH(int,exitCode); QFETCH(QByteArray,expected);
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); QVERIFY(t.isValid()); auto h=t.path(); fixture(h);
  QVERIFY(!QFileInfo::exists(h+"/.local/bin/devout-open"));
  if(mode=="legacy" || mode=="migrated-shortcuts") {
   DesktopIntegration::install(h); QVERIFY(QFile::exists(h+"/.local/bin/devout-open"));
   if(mode=="migrated-shortcuts") { DesktopIntegration::uninstall(h); QVERIFY(!QFileInfo::exists(h+"/.local/bin/devout-open")); }
  }
  if(mode!="legacy") {
   DesktopIntegration::installShortcuts(h);
   QVERIFY(!QFileInfo::exists(h+"/.local/bin/devout-open"));
   auto m=QJsonDocument::fromJson(get(h+"/.local/state/devout-integration/manifest.json")).object();
   QCOMPARE(m["mode"].toString(),QString("shortcuts"));
   QCOMPARE(m["files"].toObject().keys(),QStringList{".local/bin/devout-background"});
  }
  put(h+"/theme",output);
  put(h+"/bin/omarchy","#!/bin/sh\nif [ \"$1\" = theme ]; then cat \"$HOME/theme\"; exit 0; fi\nprintf 'omarchy:' >> \"$HOME/calls\"\nfor arg; do printf '<%s>' \"$arg\" >> \"$HOME/calls\"; done\nprintf '\\n' >> \"$HOME/calls\"\n");
  put(h+"/bin/omarchy-launch-or-focus","#!/bin/sh\nprintf 'focus:' >> \"$HOME/calls\"\nfor arg; do printf '<%s>' \"$arg\" >> \"$HOME/calls\"; done\nprintf '\\n' >> \"$HOME/calls\"\n");
  QFile::setPermissions(h+"/bin/omarchy",QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner); QFile::setPermissions(h+"/bin/omarchy-launch-or-focus",QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
  QProcess p; auto env=QProcessEnvironment::systemEnvironment(); env.insert("HOME",h); env.insert("PATH",h+"/bin:/usr/bin"); p.setProcessEnvironment(env); p.start(h+"/.local/bin/devout-background",{}); QVERIFY(p.waitForFinished(15000));
  QCOMPARE(p.exitStatus(),QProcess::NormalExit);
  auto error=p.readAllStandardError();
  QVERIFY2(p.exitCode()==exitCode,qPrintable(QString("helper exit %1, expected %2: %3").arg(p.exitCode()).arg(exitCode).arg(QString::fromLocal8Bit(error))));
  QCOMPARE(get(h+"/calls"),expected);
  if(mode!="legacy") QVERIFY(!QFileInfo::exists(h+"/.local/bin/devout-open"));
 }
 void managedPythonManifestUpgrades() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h);
  auto rel=QString(".local/bin/devout-wallpaper"); QByteArray legacy("#!/usr/bin/python3\n# generated legacy fixture\n"); put(h+"/"+rel,legacy);
  QJsonObject files{{rel,QJsonObject{{"sha256",QString::fromLatin1(QCryptographicHash::hash(legacy,QCryptographicHash::Sha256).toHex())},{"created",true}}}};
  auto mp=h+"/.local/state/devout-integration/manifest.json"; put(mp,QJsonDocument(QJsonObject{{"version",1},{"files",files},{"config_symlinks",QJsonObject{}}}).toJson()); QFile::setPermissions(mp,QFile::ReadOwner|QFile::WriteOwner);
  DesktopIntegration::install(h); QVERIFY(get(h+"/"+rel).startsWith("#!/bin/sh")); QVERIFY(!get(h+"/"+rel).contains("python")); DesktopIntegration::uninstall(h); QVERIFY(!QFile::exists(h+"/"+rel));
 }
 void existingIdenticalFilesAreNotAdopted() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h); put(h+"/.local/bin/devout-open",get(":/integration/devout-open"));
  DesktopIntegration::install(h); DesktopIntegration::uninstall(h); QCOMPARE(get(h+"/.local/bin/devout-open"),get(":/integration/devout-open"));
 }
 void unsafeAuthorizedLinks_data() {
  QTest::addColumn<QString>("kind"); for(auto k:{"outside","dangling","directory","ancestor","removed"}) QTest::newRow(k)<<QString(k);
 }
 void unsafeAuthorizedLinks() {
  QFETCH(QString,kind); QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h);
  auto leaf=h+"/.config/hypr/bindings.lua"; QFile::remove(leaf);
  if(kind=="outside") { QTemporaryDir outside(qEnvironmentVariable("TMPDIR")+"/devout-out-XXXXXX"); put(outside.path()+"/target","keep"); QVERIFY(QFile::link(outside.path()+"/target",leaf)); QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h,true)); QCOMPARE(get(outside.path()+"/target"),QByteArray("keep")); return; }
  if(kind=="dangling") QVERIFY(QFile::link(h+"/missing",leaf));
  if(kind=="directory") QVERIFY(QFile::link(h,leaf));
  if(kind=="ancestor") { QDir().rmdir(h+"/.config/hypr"); QDir().mkpath(h+"/elsewhere"); put(h+"/elsewhere/bindings.lua","keep"); QVERIFY(QFile::link(h+"/elsewhere",h+"/.config/hypr")); }
  if(kind=="removed") { put(h+"/target","keep"); QVERIFY(QFile::link(h+"/target",leaf)); DesktopIntegration::install(h,true); QFile::remove(leaf); put(leaf,"replacement"); }
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h,true)); if(kind=="removed") QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h));
 }
 void batchWriteFailureRollsBack() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h); QDir().mkpath(h+"/.config/omarchy/plugins/coak.devout");
  auto s=get(h+"/.config/omarchy/shell.json"), b=get(h+"/.config/hypr/bindings.lua");
  QVERIFY(::chmod(QFile::encodeName(h+"/.config/omarchy/plugins/coak.devout").constData(),0500)==0);
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h));
  QVERIFY(::chmod(QFile::encodeName(h+"/.config/omarchy/plugins/coak.devout").constData(),0700)==0);
  QCOMPARE(get(h+"/.config/omarchy/shell.json"),s); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b); QVERIFY(!QFile::exists(h+"/.local/bin/devout-open"));
 }
 void noImplicitDesktopEffects() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h); auto original=qgetenv("PATH"), originalHome=qgetenv("HOME"); qputenv("HOME",QFile::encodeName(h)); auto restore=qScopeGuard([&]{qputenv("PATH",original);qputenv("HOME",originalHome);});
  for(auto cmd:{"omarchy","hyprctl","quickshell","devout","devout-open"}) { auto p=h+"/bin/"+cmd; put(p,"#!/bin/sh\nprintf called >> \"$HOME/forbidden\"\nexit 99\n"); QFile::setPermissions(p,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner); }
  qputenv("PATH",QFile::encodeName(h+"/bin")); DesktopIntegration::install(h); DesktopIntegration::uninstall(h); qputenv("PATH",original); QVERIFY(!QFile::exists(h+"/forbidden"));
 }
 void postCommitSyncFailureRollsBackCurrentFile() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); auto h=t.path(); fixture(h); auto before=get(h+"/.config/hypr/bindings.lua");
  failSyncDirectory=QFile::encodeName(h+"/.config/hypr"); auto reset=qScopeGuard([]{failSyncDirectory.clear();});
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h));
  QCOMPARE(get(h+"/.config/hypr/bindings.lua"),before); QVERIFY(!QFile::exists(h+"/.local/bin/devout-open"));
 }
 void intentBytesReachFileBeforeFsync() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-flush-XXXXXX"); auto h=t.path(); fixture(h);
  QProcess p; auto env=QProcessEnvironment::systemEnvironment(); env.insert("HOME",h); p.setProcessEnvironment(env);
  p.start(QCoreApplication::applicationFilePath(),{"--fixture-integration","install",h,h,"intent-visible"}); QVERIFY(p.waitForFinished(15000)); QCOMPARE(p.exitCode(),77);
 }
 void intentPublicationFailure_data() {
  QTest::addColumn<QString>("fault"); QTest::addColumn<bool>("shortcuts");
  for(bool shortcuts:{false,true}) for(auto mode:{"intent-file-eio","intent-rename","intent-directory-eio"}) QTest::newRow(qPrintable(QString(mode)+(shortcuts?"-shortcuts":"-legacy")))<<QString(mode)<<shortcuts;
 }
 void intentPublicationFailure() {
  QFETCH(QString,fault); QFETCH(bool,shortcuts); QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-failure-XXXXXX"); QVERIFY(t.isValid()); auto h=t.path(); fixture(h);
  auto s=get(h+"/.config/omarchy/shell.json"), b=get(h+"/.config/hypr/bindings.lua");
  QProcess p; auto env=QProcessEnvironment::systemEnvironment(); env.insert("HOME",h); p.setProcessEnvironment(env);
  p.start(QCoreApplication::applicationFilePath(),{"--fixture-integration",shortcuts?"shortcuts":"install",h,h,fault}); QVERIFY(p.waitForFinished(15000));
  QVERIFY(::chmod(QFile::encodeName(h+"/.local/state/devout-integration").constData(),0700)==0);
  QCOMPARE(p.exitCode(),1); QCOMPARE(get(h+"/.config/omarchy/shell.json"),s); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b); QVERIFY(!QFile::exists(h+"/.local/bin/devout-background")); QVERIFY(!QFile::exists(h+"/.local/state/devout-integration/manifest.json"));
  auto fence=h+"/.local/state/devout-integration/pending.json";
  if(fault=="intent-directory-eio") {
   QVERIFY(QFile::exists(fence)); QVERIFY(p.readAllStandardError().contains("recover"));
   QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h)); QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h));
   QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::installShortcuts(h));
  } else { QVERIFY(!QFile::exists(fence)); if(shortcuts) DesktopIntegration::installShortcuts(h); else DesktopIntegration::install(h); DesktopIntegration::uninstall(h); }
 }
 void returnedSyncFailureRetainsFence() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-failure-XXXXXX"); auto h=t.path(); fixture(h);
  failSyncDirectory=QFile::encodeName(h+"/.config/hypr"); auto reset=qScopeGuard([]{failSyncDirectory.clear();});
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h));
  auto p=h+"/.local/state/devout-integration/pending.json"; QVERIFY(QFile::exists(p)); auto before=get(p);
  QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::install(h)); QVERIFY_THROWS_EXCEPTION(std::runtime_error,DesktopIntegration::uninstall(h)); QCOMPARE(get(p),before);
 }
 void concurrentOperationRefuses() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-lock-XXXXXX"); auto h=t.path(); fixture(h);
  auto lock=h+"/.local/state/devout-integration/lock"; put(lock,{}); QVERIFY(::chmod(QFile::encodeName(lock).constData(),0600)==0);
  int fd=::open(QFile::encodeName(lock).constData(),O_RDWR|O_CLOEXEC); QVERIFY(fd>=0); auto close=qScopeGuard([&]{::close(fd);}); QVERIFY(::flock(fd,LOCK_EX|LOCK_NB)==0);
  QProcess p; auto env=QProcessEnvironment::systemEnvironment(); env.insert("HOME",h); p.setProcessEnvironment(env);
  for(auto op:{"install","uninstall","shortcuts"}) { p.start(QCoreApplication::applicationFilePath(),{"--fixture-integration",op,h}); QVERIFY(p.waitForFinished(15000)); QCOMPARE(p.exitCode(),1); QVERIFY(p.readAllStandardError().contains("busy")); }
  QVERIFY(!QFile::exists(h+"/.local/bin/devout-background")); QVERIFY(::flock(fd,LOCK_UN)==0); DesktopIntegration::install(h); DesktopIntegration::uninstall(h);
 }
 void processExitRetainsOwnershipFence_data() {
  QTest::addColumn<bool>("removing"); QTest::addColumn<QString>("directory"); QTest::addColumn<bool>("shortcuts");
  for(bool shortcuts:{false,true}) for(bool removing:{false,true}) for(auto directory:{".config/hypr",".local/bin"})
   QTest::newRow(qPrintable(QString(shortcuts?"shortcuts-":"legacy-")+(removing?"uninstall-":"install-")+directory))<<removing<<QString(directory)<<shortcuts;
 }
 void processExitRetainsOwnershipFence() {
  QFETCH(bool,removing); QFETCH(QString,directory); QFETCH(bool,shortcuts);
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-crash-XXXXXX"); QVERIFY(t.isValid()); auto h=t.path(); fixture(h);
  if(removing) { if(shortcuts) DesktopIntegration::installShortcuts(h); else DesktopIntegration::install(h); }
  QProcess p; auto env=QProcessEnvironment::systemEnvironment(); env.insert("HOME",h); p.setProcessEnvironment(env);
  p.start(QCoreApplication::applicationFilePath(),{"--fixture-integration",removing?"uninstall":(shortcuts?"shortcuts":"install"),h,h+"/"+directory,"exit"});
  QVERIFY(p.waitForFinished(15000)); QCOMPARE(p.exitStatus(),QProcess::NormalExit); QCOMPARE(p.exitCode(),77);
  auto pending=h+"/.local/state/devout-integration/pending.json"; QVERIFY2(QFile::exists(pending),"process exit must retain durable ownership intent");
  auto intent=get(pending); auto doc=QJsonDocument::fromJson(intent).object(); QVERIFY(doc["changes"].isArray());
  auto backup=doc["backup"].toString(); QVERIFY(backup.startsWith(h+"/.local/state/devout-integration/backups/")); QVERIFY(QFileInfo(backup).isDir());
  struct stat st; QVERIFY(::stat(QFile::encodeName(pending).constData(),&st)==0); QCOMPARE(st.st_mode&0777,mode_t(0600));
  bool recordsManifest=false;
  for(auto value:doc["changes"].toArray()) {
   auto record=value.toObject(); QVERIFY(record["target"].toString().startsWith(h+"/")); QVERIFY(record["had"].isBool()); QVERIFY(record["old_mode"].isDouble());
   if(shortcuts) QVERIFY((QStringList{".config/hypr/bindings.lua",".local/bin/devout-background",".local/state/devout-integration/manifest.json"}.contains(record["rel"].toString())));
   if(record["rel"]==".local/state/devout-integration/manifest.json") { recordsManifest=true; QCOMPARE(record["had"].toBool(),removing); }
   if(record["had"].toBool()) {
    auto saved=backup+"/"+record["backup"].toString(); QVERIFY(QFile::exists(saved));
    QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(get(saved),QCryptographicHash::Sha256).toHex()),record["old_sha256"].toString());
   }
  }
  QVERIFY(recordsManifest);
  if(directory==".config/hypr") QCOMPARE(get(h+"/.config/hypr/bindings.lua").contains("BEGIN devout-integration"),!removing);
  else QCOMPARE(QFile::exists(h+"/.local/bin/devout-background"),!removing);
  auto s=get(h+"/.config/omarchy/shell.json"), b=get(h+"/.config/hypr/bindings.lua"), helper=get(h+"/.local/bin/devout-background"), m=get(h+"/.local/state/devout-integration/manifest.json");
  for(auto op:{"install","uninstall","shortcuts"}) {
   p.start(QCoreApplication::applicationFilePath(),{"--fixture-integration",op,h}); QVERIFY(p.waitForFinished(15000)); QCOMPARE(p.exitCode(),1);
   auto error=p.readAllStandardError(); QVERIFY(error.contains("pending")); QVERIFY(error.contains("backups")); QVERIFY(error.contains("recover"));
   QCOMPARE(get(pending),intent); QCOMPARE(get(h+"/.config/omarchy/shell.json"),s); QCOMPARE(get(h+"/.config/hypr/bindings.lua"),b); QCOMPARE(get(h+"/.local/bin/devout-background"),helper); QCOMPARE(get(h+"/.local/state/devout-integration/manifest.json"),m);
  }
 }
 void freshInstallReversible() {
  QTemporaryDir t(qEnvironmentVariable("TMPDIR")+"/devout-int-XXXXXX"); QVERIFY(t.isValid()); auto h=t.path(); fixture(h);
  auto before=get(h+"/.config/omarchy/shell.json");
  DesktopIntegration::install(h);
  QVERIFY(QFile::exists(h+"/.local/bin/devout-open"));
  QVERIFY(get(h+"/.config/hypr/bindings.lua").contains("BEGIN devout-integration"));
  QVERIFY(get(h+"/.local/bin/devout-open").startsWith("#!/bin/sh"));
  DesktopIntegration::uninstall(h);
  QVERIFY(!QFile::exists(h+"/.local/bin/devout-open"));
  QCOMPARE(get(h+"/.config/hypr/bindings.lua"), QByteArray("-- personal binds\n"));
  QCOMPARE(QJsonDocument::fromJson(get(h+"/.config/omarchy/shell.json")), QJsonDocument::fromJson(before));
 }
};
int main(int argc,char **argv) {
 QCoreApplication app(argc,argv); auto args=app.arguments();
 if(args.size()>=4 && args[1]=="--fixture-integration") {
  auto h=args[3];
  if(!h.startsWith(qEnvironmentVariable("TMPDIR")+"/devout-") || qEnvironmentVariable("HOME")!=h) return 98;
  if(args.size()==6) { childSyncTarget=QFile::encodeName(args[4]); childFault=args[5].toLatin1(); }
  try { if(args[2]=="install") DesktopIntegration::install(h); else if(args[2]=="shortcuts") DesktopIntegration::installShortcuts(h); else if(args[2]=="uninstall") DesktopIntegration::uninstall(h); else return 98; }
  catch(const std::exception &e) { fprintf(stderr,"%s\n",e.what()); return 1; }
  return 0;
 }
 IntegrationTests tests; return QTest::qExec(&tests,argc,argv);
}
#include "test_integration.moc"
