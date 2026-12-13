#pragma once
#include "core.h"
namespace jl {
struct LogTarget {QString relative,pattern,label;};
QVector<LogTarget> logTargets();
struct LogFile {QString path,title;qint64 size;QDateTime modified;};
QVector<LogFile> logFileCatalog(const Environment &env,int *skipped=nullptr);
struct LogPage {QStringList columns;QVector<QStringList> rows;bool more=false;QString note;};
LogPage queryLogFile(const Environment &env,const QString &path,const QString &word={},int offset=0);
struct LogTable {QString database,table,category;bool keep=true;bool operator==(const LogTable &o)const{return database==o.database&&table==o.table&&category==o.category&&keep==o.keep;}};
QVector<LogTable> logTablePlan(const QString &password,const QDate &today=QDate::currentDate());
LogPage queryLogTable(const QString &password,const QString &database,const QString &table,const QString &word={},int offset=0);
QVector<QPair<QString,QString>> clearPlan(const QString &password,const QStringList &requested={});
QString cleanDatabaseLogs(const Environment &env,const QString &password,const QVector<LogTable> &expected);
QString clearNewZone(const Environment &env,const QString &password,const QVector<QPair<QString,QString>> &expected,const std::function<bool()> &stopped);
QString cleanLogFiles(const Environment &env,const std::function<void(QString)> &log);
QString commitFiles(const Environment &env,const QMap<QString,QByteArray> &files,const QString &prefix);
QByteArray jsonLike(const QString &path,const QJsonDocument &doc);
QPair<int,QString> publishItems(const Environment &env,const QString &password);
QString npcRecharge(const QString &password,const QString &root,const QString &name,int amount,bool write,const QString &gameDatabase="gamedata",const QString &roleDatabase="mir3");
QString backupDatabase(const Environment &env,const QString &password,const QString &directory);
void restoreDatabase(const Environment &env,const QString &password,const QString &file,const std::function<bool()> &stopped);
}
