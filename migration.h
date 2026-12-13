#pragma once
#include "core.h"
namespace jl {
using Record=QMap<QString,QVariant>;
struct MigrationTable {QJsonArray columns;QVector<Record> rows;};
using MigrationTables=QMap<QString,MigrationTable>;
struct MigrationPlan {
 QString bundleId,mode,coverage;MigrationTables baseline,source;
 QMap<QString,QVector<Record>> incoming;QJsonArray mappings,conflicts;QStringList skipped;
 QJsonObject counts()const;
};
QStringList mergeTables();
QVariant recordGet(const Record &row,const QString &field);
void recordSet(Record &row,const QString &field,const QVariant &value);
QJsonValue migrationValue(const QVariant &value);
QVariant migrationDecode(const QJsonValue &value);
MigrationTables migrationSnapshot(Database &db,const QStringList &tables,const QMap<QString,QString> &databases={});
void validateLinks(const MigrationTables &tables,const QString &mode);
QString exportMerge(const QString &password,const QString &directory,const QString &mode,int minimumLevel,const std::function<bool()> &stopped,const QMap<QString,QString> &databases={});
// The optional generator makes random-candidate exhaustion reproducible in
// isolated fixtures. Normal callers always use QRandomGenerator.
MigrationPlan prepareMerge(const QString &password,const QString &path,const QString &mode,const std::function<bool()> &stopped,const QMap<QString,QString> &databases={},const std::function<int(int)> &random={});
QString applyMigration(const QString &password,const QString &root,const MigrationPlan &plan,const std::function<bool()> &stopped,const QMap<QString,QString> &databases={});
QString migrationOutcome(const QString &folder);
QVector<Record> parseMongoAccounts(const QString &path);
QJsonObject databasePaths();
QString exportMongo(const QString &tool,int port,const QString &directory,const std::function<bool()> &stopped);
MigrationPlan prepareMongo(const QString &password,const QString &path,const std::function<bool()> &stopped,const QMap<QString,QString> &databases={});
QJsonDocument strictJson(const QByteArray &data);
}
