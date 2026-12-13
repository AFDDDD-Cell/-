#pragma once
#include "engine_process.h"
#include <memory>
namespace jl {
quint32 u32(const QByteArray &b,int offset=0);
quint16 u16(const QByteArray &b,int offset=0);
QByteArray le32(quint32 value);
QByteArray readMemory(HANDLE h,quint32 address,int size,bool required=true);
bool delphiInherits(const std::function<QByteArray(quint32,int)> &read,quint32 vmt,const QByteArray &name);
quint32 verifiedHeroActor(HANDLE h,quint32 player);
void writeMemory(HANDLE h,quint32 address,const QByteArray &bytes);
QVector<QRegularExpressionMatch> binaryMatches(const QByteArray &image,const QString &pattern);
QString hexPattern(const QString &pattern);
struct Registration {quint32 function,reference;QString declaration;};
struct EngineImage {quint32 base=0;QByteArray bytes;QMap<QString,QVector<Registration>> registry;quint32 unique(const QString &name)const;};
EngineImage engineImage(HANDLE h);
quint32 actorFunction(const EngineImage &image,const QString &key);
QByteArray callBlob(quint32 memory,quint32 function,const QVariant &eax=0,const QVariant &edx=0,const QVariant &ecx=0,const QVariantList &stack={});
struct Player {ProcessIdentity process;quint32 address=0;QString name;QJsonObject info;};
struct ActorAttribute {QString key;int offset,width;bool pair,hero;};
ActorAttribute actorAttribute(const QString &key,bool hero=false);
QJsonValue parseActorAttribute(const QString &key,const QString &text,bool hero=false);
QString actorAttributeText(const QJsonValue &value);
QByteArray attributeEditBlob(quint32 memory,quint32 player,quint32 actor,const QByteArray &nameBytes,const ActorAttribute &spec,const QByteArray &before,const QByteArray &after,quint32 attributes,quint32 currencyNotify,bool hero,const QByteArray &effectiveBefore={});
QVector<Player> onlinePlayers(const Environment &env);
class Runtime {
public:
 explicit Runtime(Environment env);void bind(const Player &player);void bind(const ProcessIdentity &process);
 quint32 invoke(const QString &name,quint32 player=0,const QVariant &edx=0,const QVariant &ecx=0,const QVariantList &stack={});
 quint32 field(quint32 player,int offset);
 void currency(quint32 player,const QString &kind,qint64 amount,int type=0);
 int readVariable(quint32 player,const QString &kind,int task,int field);
 void writeVariable(quint32 player,const QString &kind,int task,int field,int value);
 void broadcast(const QString &message,int background=253,int foreground=255);
 void disconnect(quint32 player,const QString &reason="管理员断开连接");
 QString home(quint32 player);void nameColor(quint32 player,int color);
 void invisible(quint32 player,bool enabled);void kill(quint32 player);
 quint32 deleteHeroSkill(quint32 player,const QString &skill);
 bool upgradeSkill(quint32 player,const QString &skill,int level,bool hero=false);
 void fullMail(quint32 player,quint64 userId,int amount,int type,const QString &attachments,const QString &context);
 void equipment(quint32 player,const QJsonObject &snapshot,const QVector<int> &addpa,int quantity,bool hero=false);
 void confiscate(quint32 player,const QJsonObject &snapshot,bool hero=false);
 void editAttribute(quint32 player,const QJsonObject &snapshot,const QString &key,const QJsonValue &value,bool hero=false);
 // Shared engine guard for verified reload and extension implementations.
 HANDLE open();void validate(HANDLE h,quint32 player);void drain();
 quint32 execute(HANDLE h,quint32 fn,const QVariant &eax=0,const QVariant &edx=0,const QVariant &ecx=0,const QVariantList &stack={});
 quint32 executeBlob(HANDLE h,const std::function<QByteArray(quint32)> &builder);
 static QMutex mutex;static bool retained(HANDLE h);
 Environment env;ProcessIdentity identity;quint32 boundPlayer=0;QString boundName;
};
QString sendMail(Runtime &runtime,const Player &player,const QString &password,const QString &items,int amount,int moneyType,const QString &recordsDir,int *confirmedCount=nullptr);
}
