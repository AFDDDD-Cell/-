#pragma once
#include "data.h"
namespace jl {
TableData roleForEdit(Database &db,const QString &name,const QVariant &userId,const QVariant &ptid,const QString &database="mir3");
// Preserve the role's storage convention when creating a linked name in another table.
QByteArray linkedRoleName(Database &db,const QString &name,const QVariant &raw,const QByteArray &sourceCodec,const QByteArray &targetCodec);
class YuanbaoEdit {
public:
 YuanbaoEdit(Database &db,const QString &name,quint64 userId,qint64 before,const QString &gameDatabase="gamedata",const QString &roleDatabase="mir3");
 ~YuanbaoEdit();
 YuanbaoEdit(const YuanbaoEdit&)=delete;
 YuanbaoEdit& operator=(const YuanbaoEdit&)=delete;
 QJsonArray originalRows()const;
 void commit(qint64 after);
private:
 Database &db;QString table;quint64 userId;QVariant ptid;QByteArray storedName;QVector<QVector<QVariant>> existing;bool locked=false;
};
}
