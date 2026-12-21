#include "integration.h"
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSaveFile>
#include <QCryptographicHash>
#include <stdexcept>
#include <QDirIterator>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <QTemporaryDir>
#include <optional>
#include <fcntl.h>
#include <sys/file.h>
namespace {
const QString state = ".local/state/devout-integration";
const QString shell = ".config/omarchy/shell.json";
const QString bindings = ".config/hypr/bindings.lua";
const QString plugin = ".config/omarchy/plugins/coak.devout";
const QByteArray begin = "\n-- BEGIN devout-integration (managed)\n";
const QByteArray end = "-- END devout-integration (managed)\n";
const QByteArray block = begin + "o.rebind(\"SUPER + CTRL + SPACE\", \"Devout-aware background switcher\", [[\"$HOME/.local/bin/devout-background\"]])\no.rebind(\"SUPER + CTRL + W\", \"Devout-aware background switcher\", [[\"$HOME/.local/bin/devout-background\"]])\n" + end;
[[noreturn]] void fail(const char *s) { throw std::runtime_error(s); }
bool exists(const QString &p) { struct stat s; if(::lstat(QFile::encodeName(p).constData(),&s)==0) return true; if(errno==ENOENT) return false; fail("Cannot inspect integration path"); }
QString safe(const QString &h,const QString &rel) {
 if(!QDir::isAbsolutePath(h) || QDir::cleanPath(h)!=h || QFileInfo(h).isSymLink() || !QFileInfo(h).isDir()) fail("Invalid integration HOME");
 QString p=h;
 for(const auto &part:rel.split('/')) { if(part.isEmpty() || part==".." || part==".") fail("Unsafe integration target"); p+="/"+part; struct stat s; if(::lstat(QFile::encodeName(p).constData(),&s)==0) { if(S_ISLNK(s.st_mode)) fail("Refusing integration symlink"); } else if(errno!=ENOENT) fail("Cannot inspect integration target"); }
 return p;
}
QByteArray read(const QString &p) { if(!p.startsWith(":")) { struct stat s; if(::lstat(QFile::encodeName(p).constData(),&s)!=0) { if(errno==ENOENT) return {}; fail("Cannot inspect integration file"); } if(!S_ISREG(s.st_mode)) fail("Expected regular integration file"); } QFile f(p); if(!f.open(QIODevice::ReadOnly)) fail("Cannot read integration file"); return f.readAll(); }
QJsonObject manifest(const QString &p);

QByteArray json(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Indented); }
QJsonObject object(const QByteArray &b) { QJsonParseError e; auto d=QJsonDocument::fromJson(b,&e); if(e.error!=QJsonParseError::NoError || !d.isObject()) fail("Invalid integration JSON"); return d.object(); }
QString hash(const QByteArray &b) { return QString::fromLatin1(QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex()); }
void write(const QString &p, const QByteArray &b, mode_t mode) {
 if(!QDir().mkpath(QFileInfo(p).path())) fail("Cannot create integration directory");
 QSaveFile f(p); f.setDirectWriteFallback(false);
 QFile::Permissions perms;
 if(mode&0400) perms|=QFile::ReadOwner;
 if(mode&0200) perms|=QFile::WriteOwner;
 if(mode&0100) perms|=QFile::ExeOwner;
 if(mode&0040) perms|=QFile::ReadGroup;
 if(mode&0020) perms|=QFile::WriteGroup;
 if(mode&0010) perms|=QFile::ExeGroup;
 if(mode&0004) perms|=QFile::ReadOther;
 if(mode&0002) perms|=QFile::WriteOther;
 if(mode&0001) perms|=QFile::ExeOther;
 if(!f.open(QIODevice::WriteOnly) || !f.setPermissions(perms) || f.write(b)!=b.size() || !f.flush() || ::fsync(f.handle())!=0 || !f.commit()) fail("Cannot commit integration file");
 int fd=::open(QFile::encodeName(QFileInfo(p).path()).constData(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
 if(fd<0) fail("Cannot open integration directory");
 int result=::fsync(fd); ::close(fd); if(result!=0) fail("Cannot sync integration directory");
}
void syncDirectory(const QString &p) {
 int fd=::open(QFile::encodeName(p).constData(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
 if(fd<0) fail("Cannot open integration directory");
 int result=::fsync(fd); ::close(fd); if(result!=0) fail("Cannot sync integration directory");
}
// Sync each newly created directory and its parent link, through HOME.
void syncParents(QString p,const QString &home) {
 while(p.startsWith(home+"/")) { syncDirectory(p); p=QFileInfo(p).path(); }
 syncDirectory(home);
}
void removeFile(const QString &p) {
 if(!QFile::remove(p)) fail("Cannot remove integration file");
 syncDirectory(QFileInfo(p).path());
}
[[noreturn]] void recoveryRequired() {
 fail("Integration pending; private backups retained in ~/.local/state/devout-integration/backups. Stop install/uninstall and recover using pending.json and the packaging README; do not delete the fence before restoring every recorded target and ownership manifest.");
}
class IntegrationLock {
 int fd=-1;
public:
 explicit IntegrationLock(const QString &home) {
  auto sr=safe(home,state);
  if(!QDir().mkpath(sr) || ::chmod(QFile::encodeName(sr).constData(),0700)!=0) fail("Cannot create private integration state");
  auto p=safe(home,state+"/lock");
  fd=::open(QFile::encodeName(p).constData(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
  struct stat st;
  if(fd<0) fail("Cannot open integration lock");
  if(::fstat(fd,&st)!=0 || !S_ISREG(st.st_mode) || st.st_uid!=::getuid() || (st.st_mode&0077) || ::flock(fd,LOCK_EX|LOCK_NB)!=0) { ::close(fd); fd=-1; fail("Integration lock unsafe or busy; retry after the other operation exits"); }
  // A stale lock file is harmless: the kernel releases the lease on exit.
 }
 ~IntegrationLock() { if(fd>=0) ::close(fd); }
 IntegrationLock(const IntegrationLock &)=delete;
 IntegrationLock &operator=(const IntegrationLock &)=delete;
};
void checkPending(const QString &h) { if(exists(safe(h,state+"/pending.json"))) recoveryRequired(); }
QMap<QString,QByteArray> assets(bool legacy=false) {
 QMap<QString,QByteArray> a;
 a[".local/bin/devout-open"]=read(":/integration/devout-open");
 a[".local/bin/devout-background"]=read(":/integration/devout-background");
 a[plugin+"/manifest.json"]=read(":/integration/manifest.json");
 a[plugin+"/qml/BarWidget.qml"]=read(":/integration/BarWidget.qml");
 if(legacy) a[".local/bin/devout-wallpaper"]="#!/bin/sh\nexec devout \"$@\"\n";
 return a;
}
QJsonObject manifest(const QString &p) {
 if(!exists(p)) return {{"version",1},{"files",QJsonObject{}}};
 struct stat st; if(::lstat(QFile::encodeName(p).constData(),&st)!=0 || st.st_uid!=::getuid() || (st.st_mode&0077)) fail("Ownership manifest must be private and user-owned");
 auto m=object(read(p)); if(m["version"]!=1 || !m["files"].isObject()) fail("Invalid ownership manifest");
 for(auto k:{"layout_added","block_added"}) if(m.contains(k) && !m[k].isBool()) fail("Invalid ownership manifest flag");
 auto f=m["files"].toObject(); auto allowed=assets(true);
 if(m.contains("mode")) {
  if(m["mode"]!="shortcuts" || f.size()!=1 || !f.contains(".local/bin/devout-background") || m["layout_added"].toBool() || !m["block_added"].isBool() || !m["config_symlinks"].isObject()) fail("Invalid shortcut ownership manifest");
  auto links=m["config_symlinks"].toObject();
  for(auto i=links.begin();i!=links.end();++i) if(i.key()!=bindings) fail("Shortcut receipt cannot own shell configuration");
 }
 for(auto i=f.begin();i!=f.end();++i) {
  auto r=i.value().toObject(); auto digest=r["sha256"].toString();
  if(!allowed.contains(i.key()) || !r["created"].isBool() || digest.size()!=64) fail("Invalid ownership manifest record");
  for(auto c:digest) if(!QString("0123456789abcdef").contains(c)) fail("Invalid ownership manifest hash");
 }
 return m;
}
QJsonObject authorize(const QString &h,const QJsonObject &m,bool allow,const QStringList &scope={shell,bindings}) {
 if(m.contains("config_symlinks") && !m["config_symlinks"].isObject()) fail("Invalid config symlink authorization");
 auto recorded=m["config_symlinks"].toObject(); QJsonObject result;
 for(auto i=recorded.begin();i!=recorded.end();++i) if(i.key()!=shell && i.key()!=bindings) fail("Unknown config symlink authorization");
 for(auto rel:scope) {
  safe(h,QFileInfo(rel).path()); auto p=h+"/"+rel;
  if(!QFileInfo(p).isSymLink()) { if(recorded.contains(rel)) fail("Retargeted config symlink"); continue; }
  if(!recorded.contains(rel) && !allow) fail("Config symlink requires --allow-config-symlinks");
  auto target=QFileInfo(p).canonicalFilePath();
  if(target.isEmpty() || !target.startsWith(h+"/")) fail("Config symlink target must be beneath HOME");
  safe(h,QDir(h).relativeFilePath(target));
  struct stat st; if(::lstat(QFile::encodeName(target).constData(),&st)!=0 || !S_ISREG(st.st_mode) || st.st_uid!=::getuid()) fail("Config symlink requires user-owned regular target");
  QByteArray buf(65536,0); auto n=::readlink(QFile::encodeName(p).constData(),buf.data(),size_t(buf.size())); if(n<0 || n==buf.size()) fail("Cannot read config symlink"); buf.resize(n);
  QJsonObject binding{{"link",QFile::decodeName(buf)},{"target",target}};
  if(recorded.contains(rel) && recorded[rel]!=binding) fail("Retargeted config symlink");
  result[rel]=binding;
 }
 return result;
}
QString path(const QString &h,const QString &rel,const QJsonObject &links,bool shortcuts=false) {
 if(!links.contains(rel)) return safe(h,rel);
 authorize(h,QJsonObject{{"config_symlinks",links}},false,shortcuts?QStringList{bindings}:QStringList{shell,bindings});
 return links[rel].toObject()["target"].toString();
}
void checkShortcutLinks(const QString &h,const QJsonObject &links) {
 auto target=links[bindings].toObject()["target"].toString();
 for(auto rel:{QString(".config/omarchy"),QString(".local/bin"),state}) {
  auto p=h+"/"+rel;
  if(target==p || target.startsWith(p+"/")) fail("Shortcut bindings cannot alias plugin, shell, helpers or ownership state");
 }
}
using Changes=QMap<QString,std::optional<QByteArray>>;
struct Pending { QString rel,p; QByteArray old; std::optional<QByteArray> data; bool had; mode_t oldmode,mode; };
void apply(const QString &h,const Changes &changes,const QJsonObject &links,bool shortcuts=false) {
 QList<Pending> pending;
 for(auto i=changes.begin();i!=changes.end();++i) {
  auto p=path(h,i.key(),links,shortcuts); bool had=exists(p); auto old=read(p); struct stat st;
  mode_t prior=0600; if(had) { if(::lstat(QFile::encodeName(p).constData(),&st)!=0) fail("Cannot inspect integration mode"); prior=st.st_mode&0777; }
  mode_t mode=i.key().startsWith(".local/bin/")?0755:(i.key()==state+"/manifest.json"?0600:prior);
  if((!i.value() && had) || (i.value() && (!had || *i.value()!=old || mode!=prior))) pending.append({i.key(),p,old,i.value(),had,prior,mode});
 }
 if(pending.isEmpty()) return;
 auto sr=safe(h,state); auto br=safe(h,state+"/backups");
 if(!QDir().mkpath(br) || ::chmod(QFile::encodeName(sr).constData(),0700)!=0 || ::chmod(QFile::encodeName(br).constData(),0700)!=0) fail("Cannot create private backup directory");
 QTemporaryDir backup(br+"/change-XXXXXX"); if(!backup.isValid()) fail("Cannot create integration backup"); backup.setAutoRemove(false);
 QJsonArray intent;
 for(const auto &v:pending) {
  auto relative=QDir(h).relativeFilePath(v.p);
  if(v.had) { write(backup.path()+"/"+relative,v.old,0600); syncParents(QFileInfo(backup.path()+"/"+relative).path(),h); }
  intent.append(QJsonObject{{"rel",v.rel},{"target",v.p},{"had",v.had},{"old_mode",int(v.oldmode)},
                           {"old_sha256",hash(v.old)},{"backup",v.had?relative:QString()},
                           {"remove",!v.data.has_value()},{"new_sha256",v.data?hash(*v.data):QString()},{"new_mode",int(v.mode)}});
 }
 syncParents(backup.path(),h);
 auto fence=safe(h,state+"/pending.json");
 // No config/helper/manifest mutation may precede this durable intent.
 try { write(fence,json(QJsonObject{{"version",1},{"backup",backup.path()},{"config_symlinks",links},{"changes",intent}}),0600); }
 catch(...) { if(exists(fence)) recoveryRequired(); throw; }
 QList<Pending> done;
 try {
  for(const auto &v:pending) {
   if(path(h,v.rel,links,shortcuts)!=v.p || exists(v.p)!=v.had || read(v.p)!=v.old) fail("Integration target changed before write");
   // A commit may succeed before the directory fsync reports an error.
   done.append(v);
   if(v.data) { write(v.p,*v.data,v.mode); syncParents(QFileInfo(v.p).path(),h); } else removeFile(v.p);
  }
 } catch(...) {
  try { for(auto i=done.crbegin();i!=done.crend();++i) { if(i->had) { if(!exists(i->p) || read(i->p)!=i->old) write(i->p,i->old,i->oldmode); } else if(exists(i->p) && !QFile::remove(i->p)) fail("Cannot roll back integration file"); } }
  catch(...) { recoveryRequired(); }
  // Even a returned rollback is not an operator-reviewed recovery. Retain intent.
  recoveryRequired();
 }
 // Every target and the ownership manifest are durable before dropping the fence.
 removeFile(fence);
}
bool hasBlock(const QByteArray &b) {
 bool present=b.contains(begin)||b.contains(end);
 if(present && (b.count(begin)!=1 || b.count(end)!=1 || !b.contains(block))) fail("Conflicting managed bindings block");
 return present;
}
void checkPluginOwnership(const QString &h,const QJsonObject &files) {
 auto pd=safe(h,plugin);
 if(!exists(pd)) return;
 if(!QFileInfo(pd).isDir() || exists(pd+"/.git")) fail("Marketplace or ambiguous plugin ownership; preserving all integration files");
 // Matching bytes alone do not authorize adopting a marketplace/archive plugin.
 for(auto rel:{plugin+"/manifest.json",plugin+"/qml/BarWidget.qml"}) {
  auto p=safe(h,rel); if(!exists(p)) continue;
  auto r=files[rel].toObject();
  if(!r["created"].toBool() || hash(read(p))!=r["sha256"].toString()) fail("Ambiguous or modified plugin ownership; preserving all integration files");
 }
}
}
namespace Devout {
void DesktopIntegration::installShortcuts(const QString &home,bool allowConfigSymlinks) {
 IntegrationLock lock(home); checkPending(home);
 auto mp=safe(home,state+"/manifest.json"); auto m=manifest(mp);
 if(exists(mp) && m["mode"]!="shortcuts") fail("Uninstall legacy integration before installing shortcuts; original owned files must remain intact");
 auto links=authorize(home,m,allowConfigSymlinks,{bindings});
 checkShortcutLinks(home,links);
 auto rel=QString(".local/bin/devout-background"); auto p=safe(home,rel); auto data=read(":/integration/devout-background");
 auto prior=m["files"].toObject()[rel].toObject(); auto old=read(p);
 if(exists(p) && old!=data && prior["sha256"].toString()!=hash(old)) fail("Conflicting owned integration file");
 QJsonObject records{{rel,QJsonObject{{"sha256",hash(data)},{"created",prior.isEmpty()?!exists(p):prior["created"].toBool()}}}};
 Changes changes; changes[rel]=data;
 auto b=read(path(home,bindings,links,true)); bool present=hasBlock(b); if(!present) changes[bindings]=b+block;
 changes[state+"/manifest.json"]=json(QJsonObject{{"version",1},{"mode","shortcuts"},{"files",records},{"block_added",m["block_added"].toBool()||!present},{"config_symlinks",links}});
 apply(home,changes,links,true);
}
void DesktopIntegration::install(const QString &home,bool allowConfigSymlinks) {
 IntegrationLock lock(home); checkPending(home);
 auto mp=safe(home,state+"/manifest.json"); auto m=manifest(mp);
 if(m["mode"]=="shortcuts") fail("Uninstall shortcuts before installing legacy integration");
 auto links=authorize(home,m,allowConfigSymlinks);
 auto old=m["files"].toObject(); auto a=assets(old.contains(".local/bin/devout-wallpaper")); QJsonObject records; Changes changes;
 checkPluginOwnership(home,old);
 auto pd=safe(home,plugin);
 if(exists(pd)) {
  if(!QFileInfo(pd).isDir()) fail("Conflicting plugin directory");
  QDirIterator it(pd,QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden,QDirIterator::Subdirectories);
  while(it.hasNext()) { auto p=it.next(); auto f=it.fileInfo(); if(f.isSymLink() || (!f.isDir() && !a.contains(QDir(home).relativeFilePath(p)))) fail("Conflicting plugin file"); }
 }
 for(auto i=a.begin();i!=a.end();++i) {
  auto p=safe(home,i.key()); auto b=read(p); auto prior=old[i.key()].toObject();
  if(exists(p) && b!=i.value() && prior["sha256"].toString()!=hash(b)) fail("Conflicting owned integration file");
  records[i.key()]=QJsonObject{{"sha256",hash(i.value())},{"created",prior.isEmpty()?!exists(p):prior["created"].toBool()}}; changes[i.key()]=i.value();
 }
 auto sp=path(home,shell,links); auto s=object(read(sp)); auto bar=s["bar"].toObject(); auto layout=bar["layout"].toObject();
 if(!layout["left"].isArray()) fail("Unsupported bar left layout");
 auto left=layout["left"].toArray(); int menus=0,total=0,lc=0;
 for(auto i=layout.begin();i!=layout.end();++i) {
  if(!i.value().isArray()) fail("Unsupported bar layout");
  for(auto v:i.value().toArray()) { if(!v.isObject()) fail("Unsupported bar layout item"); auto id=v.toObject()["id"].toString(); if(i.key()=="left" && id=="omarchy.menu") ++menus; if(id=="coak.devout") { ++total; if(i.key()=="left") ++lc; } }
 }
 if(menus!=1 || total>1 || total!=lc) fail("Conflicting Devout bar layout");
 QJsonObject item{{"id","coak.devout"}}; QJsonArray positioned;
 for(auto v:left) { if(v.toObject()["id"]=="coak.devout") item=v.toObject(); else positioned.append(v); }
 int menuIndex=0; for(int i=0;i<positioned.size();++i) if(positioned[i].toObject()["id"]=="omarchy.menu") menuIndex=i;
 positioned.insert(menuIndex+1,item);
 if(left!=positioned) { layout["left"]=positioned; bar["layout"]=layout; s["bar"]=bar; changes[shell]=json(s); }
 auto b=read(path(home,bindings,links)); bool present=hasBlock(b); if(!present) changes[bindings]=b+block;
 changes[state+"/manifest.json"]=json(QJsonObject{{"version",1},{"files",records},{"layout_added",m["layout_added"].toBool()||lc==0},{"block_added",m["block_added"].toBool()||!present},{"config_symlinks",links}});
 apply(home,changes,links);
}
void DesktopIntegration::uninstall(const QString &home) {
 IntegrationLock lock(home); checkPending(home);
 auto mp=safe(home,state+"/manifest.json"); if(!exists(mp)) return; auto m=manifest(mp); bool shortcuts=m["mode"]=="shortcuts";
 auto links=authorize(home,m,false,shortcuts?QStringList{bindings}:QStringList{shell,bindings}); Changes changes;
 if(shortcuts) checkShortcutLinks(home,links);
 auto files=m["files"].toObject();
 if(!shortcuts) checkPluginOwnership(home,files);
 for(auto i=files.begin();i!=files.end();++i) {
  auto p=safe(home,i.key()); auto r=i.value().toObject(); if(!r["created"].toBool()) continue;
  auto b=read(p); if(exists(p)) { if(hash(b)!=r["sha256"].toString()) fail("Modified owned integration file; preserving all files"); changes[i.key()]=std::nullopt; }
 }
 if(m["layout_added"].toBool()) {
  auto s=object(read(path(home,shell,links))); auto bar=s["bar"].toObject(); auto layout=bar["layout"].toObject(); if(layout.isEmpty()) fail("Unsupported bar layout"); bool changed=false;
  for(auto i=layout.begin();i!=layout.end();++i) {
   if(!i.value().isArray()) fail("Unsupported bar layout");
   QJsonArray retained;
   for(auto v:i.value().toArray()) { if(v.toObject()["id"]=="coak.devout") { if(v.toObject()!=QJsonObject{{"id","coak.devout"}}) fail("Modified owned layout item"); changed=true; } else retained.append(v); }
   i.value()=retained;
  }
  if(changed) { bar["layout"]=layout; s["bar"]=bar; changes[shell]=json(s); }
 }
 if(m["block_added"].toBool()) { auto b=read(path(home,bindings,links,shortcuts)); if(hasBlock(b)) { b.replace(block,""); changes[bindings]=b; } }
 changes[state+"/manifest.json"]=std::nullopt; apply(home,changes,links,shortcuts);
 if(!shortcuts) for(auto rel:{plugin+"/qml",plugin}) { auto p=safe(home,rel); QDir().rmdir(p); }
}
}
