#pragma once
#include "runtime.h"
namespace jl {
quint32 classVmt(const EngineImage &image,const QString &name);
QPair<quint32,quint32> singleton(HANDLE process,const EngineImage &image,const QString &name);
struct MonsterReloadSite {quint32 function,managerGlobal,managerSlot;};
MonsterReloadSite monsterReloadSite(const EngineImage &image);
QString reloadNative(Runtime &runtime,const QString &action,const QString &map={},const QString &npc={},const QString &monsters={});
QString invokeMenu(ProcessManager &manager,const QString &action);
QString monsterFiles(const Environment &env);
}
