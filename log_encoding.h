#pragma once
#include "core.h"
namespace jl {
QMap<QString,QByteArray> logColumnCodecs(Database &db,const QString &qualifiedTable);
QByteArray logKeywordBytes(const QString &word,const QByteArray &codec);
QString logValueText(const QVariant &value,const QByteArray &codec);
// Exact storage-aware comparison; callers must still reject ambiguous rows.
QString encodedTextEquals(const QString &column,const QString &text,const QByteArray &codec,QVariantList &params);
struct LogPage;
// The caller validates the selectable log catalog before entering this reader.
LogPage readLogTablePage(Database &db,const QString &database,const QString &table,const QString &word,int offset);
}
