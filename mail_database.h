#pragma once
#include "core.h"
namespace jl {
quint64 mailRecipientId(Database &db,const QString &name,const QString &database="mir3");
void validateMailItems(Database &db,const QSet<QString> &names,const QString &database="mir3");
class MailReceiptReader {
public:
 MailReceiptReader(Database &db,const QString &database="gamedata");
 quint64 find(quint64 userId,const QString &name,const QString &context,int type,int amount,int attachments);
private:
 Database &db;QString mailTable,attachmentTable;QMap<QString,QByteArray> codecs;
};
QJsonArray mailEncodingFixtureChecks(Database &db,const QString &database);
}
