#pragma once
#include "maintenance.h"
namespace jl {
QString publishConfigPackage(const Environment &env);
QString applyConfiguration(const Environment &env,const QJsonObject &values);
QMap<QString,QByteArray> passwordConfiguration(const Environment &env,const QString &password);
void changeDatabasePassword(const Environment &env,const QString &oldPassword,const QString &newPassword);
QJsonObject previewManifest(const Environment &env,const QString &version);
QString saveManifest(const Environment &env,const QJsonObject &manifest);
}
