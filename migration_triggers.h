#pragma once
#include "migration.h"

namespace jl {
struct MergeInsertTarget {QString schema,table;int offset=0,length=0;};
struct MergeTrigger {
 QString schema,name,event,timing,charset,collation,sqlMode;
 QByteArray body,definer;
 QStringList insertColumns,insertKey;
 QVector<MergeInsertTarget> insertTargets;
};
QVector<MergeTrigger> mergeTriggers(Database &db,const QString &schema,const QString &table);
void cloneMergeTriggers(Database &db,const QVector<MergeTrigger> &triggers,const QString &table,const QString &prefix,const QMap<QString,QString> &redirect={});
QJsonArray mergeTriggerRecord(const QVector<MergeTrigger> &triggers);
}
