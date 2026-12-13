#pragma once
#include <QtCore>
#include <QtNetwork>
#include <functional>
#include <stdexcept>

namespace jl {
[[noreturn]] inline void fail(const QString &s) { throw std::runtime_error(s.toUtf8().constData()); }
inline QString errorText(const std::exception &e) { return QString::fromUtf8(e.what()); }
QByteArray readBytes(const QString &path);
void writeBytes(const QString &path,const QByteArray &data);
QString decode(const QByteArray &bytes);
QByteArray gbk(const QString &text);
QString display(const QVariant &v);
quint64 databaseUnsignedId(const QVariant &value);
QRegularExpression luaPasswordPattern();
QString luaPasswordValue(const QString &text);
QString pathJoin(const QString &base,const QString &relative);
QString checkedPath(const QString &root,const QString &path,bool mustExist=false);
QString backupFile(const QString &root,const QString &path,const QByteArray &replacement);
QString uniqueDirectory(const QString &root,const QString &prefix);
QJsonDocument readJson(const QString &path);
QString settingsDirectory();
void appendOperation(const QString &text);

class IniDoc {
public:
 explicit IniDoc(const QString &path);
 QString get(const QString &section,const QString &key,const QString &fallback={}) const;
 void set(const QString &section,const QString &key,const QString &value);
 void save();
 QByteArray serialized() const;
 QString text;
private:QString path,newline;QByteArray original;bool utf8=false,bom=false,existed=false;
};

struct Environment {
 QString root,mud,www,dbserver,itemlogserver,logingate,gamegate,mir,gs,envir,mysql,logincenter,lcWin,clientConfig;
 QString m2Override,ggOverride;bool ggNoArgs=false;
 explicit Environment(QString root);
 QString cfig() const{return pathJoin(root,"cfig.ini");}
 QString exe(const QString &key)const;
 QString mysqlTool(const QString &name)const;
 QString password()const;
 bool valid()const;
 void ensureConfig();
 QJsonObject config()const;
};

struct CommandResult {int code=-1;QByteArray out,err;};
CommandResult run(const QString &exe,const QStringList &args={},const QString &cwd={},int timeout=30000,const QByteArray &input={},const QProcessEnvironment &env=QProcessEnvironment::systemEnvironment());
bool portOpen(quint16 port,const QString &host="127.0.0.1",int timeout=500);
QStringList localIpv4();

struct SqlResult {QStringList columns;QVector<QVector<QVariant>> rows;quint64 affected=0,insertId=0;};
class DatabaseStatementError : public std::runtime_error {
public:
 const int code;
 DatabaseStatementError(int value,const QString &message):std::runtime_error(message.toUtf8().constData()),code(value){}
};
class Database {
public:
 explicit Database(QString password,QString database={});
 ~Database();
 Database(const Database&)=delete;
 SqlResult query(const QString &sql,const QVariantList &params={});
 SqlResult queryBytes(const QByteArray &sql);
 static QString ident(const QString &s);
 static QString literal(const QVariant &v);
 static QString bind(const QString &sql,const QVariantList &params);
private:
 QTcpSocket socket;quint8 sequence=0;
 QByteArray receive();void send(const QByteArray &payload);
 void exact(int bytes);void checkError(const QByteArray &packet);
};
struct Column {QString name,type,extra;bool nullable=false,primary=false;};
QVector<Column> schema(Database &db,const QString &database,const QString &table);
QString qualified(const QString &database,const QString &table);
QVariant columnValue(const Column &column,const QString &value);
QJsonValue packValue(const QVariant &v);
QVariant unpackValue(const QJsonValue &v);
}
