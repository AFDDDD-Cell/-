#pragma once
#include "engine_process.h"
namespace jl {
void closeEngineProcesses(const QVector<ProcessIdentity> &targets,const std::function<void(QString)> &status,int timeoutMs=60000);
void stopEngineSequence(const std::function<void(const QString&)> &stop,const std::function<bool(const QString&)> &running);
bool requestProcessTermination(HANDLE process,const std::function<bool()> &request,DWORD timeoutMs);
QJsonObject shutdownFixtureChecks(const QString &directory);
int shutdownFixtureChild(const QStringList &args);
}
