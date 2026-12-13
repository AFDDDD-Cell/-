#pragma once
#include "runtime.h"
namespace jl {
struct CodePatch {quint32 address;QByteArray before,after;};
QPair<QVector<CodePatch>,bool> quantityPlan(const QByteArray &image,quint32 base,const QString &key,bool enabled);
QByteArray heroHookBlob(quint32 memory,quint32 site,quint32 function,const QByteArray &original);
QJsonObject setExtension(Runtime &runtime,const QString &key,bool enabled);
QVector<Player> excessPlayers(const QVector<Player> &rows,int limit);
QStringList enforceLoginLimit(const Environment &env,int limit,const std::function<bool()> &cancelled);
}
