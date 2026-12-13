#include "engine_process.h"

namespace jl {
QVector<ProcessIdentity> gatewayFamily(const QVector<ProcessIdentity> &snapshot,const QString &executable,const QVector<ProcessIdentity> &remembered){
 auto normalized=[](const QString &path){return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();};
 const auto root=normalized(QFileInfo(executable).absoluteFilePath());
 QMap<DWORD,ProcessIdentity> owned;
 for(const auto &p:snapshot){
  if(!p.pid||!p.created)continue;
  bool known=normalized(p.path)==root;
  for(const auto &old:remembered)known|=p.pid==old.pid&&p.created==old.created&&normalized(p.path)==normalized(old.path);
  if(known)owned.insert(p.pid,p);
 }
 const QRegularExpression name("^(?:[0-9]+)?GGService(?:\\.vmp)?\\.exe$",QRegularExpression::CaseInsensitiveOption);
 bool changed;
 do{
  changed=false;
  for(const auto &p:snapshot){
   if(owned.contains(p.pid)||!p.created||!owned.contains(p.parentPid))continue;
   const auto parent=owned.value(p.parentPid);
   if(p.created<parent.created||!name.match(QFileInfo(p.path).fileName()).hasMatch())continue;
   owned.insert(p.pid,p);changed=true;
  }
 }while(changed);
 return owned.values().toVector();
}
}
