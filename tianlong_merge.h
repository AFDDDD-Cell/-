#pragma once
#include "migration.h"
namespace jl {
// TianLong's encrypted E-runtime file format, not a file-integrity mechanism.
QByteArray tianlongMergeCrypt(const QByteArray &bytes);
void normalizeTianlongBlobs(MigrationTables &tables);
void writeTianlongMerge(const QString &directory,const QString &mode,const MigrationTables &tables);
MigrationTables readTianlongMerge(const QString &directory,const QString &mode,const MigrationTables &schema);
QJsonArray tianlongMergeChecks(const QString &directory);
}
