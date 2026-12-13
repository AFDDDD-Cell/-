#include "runtime.h"
#include "role_database.h"
#include <QScopeGuard>

namespace jl {
ActorAttribute actorAttribute(const QString &key,bool hero){
 const QVector<ActorAttribute> fields{
  {"level",0x278,4,false,true},{"hp",0x230,4,true,true},{"mp",0x238,4,true,true},
  {"ac",0x27c,4,true,true},{"mac",0x284,4,true,true},{"dc",0x28c,4,true,true},
  {"mc",0x294,4,true,true},{"sc",0x29c,4,true,true},{"acc",0x264,2,false,true},
  {"agil",0x266,2,false,true},{"luck",0x84,4,false,true},{"pk",0x160,4,false,false},
  {"gold",0x15c,4,false,false},{"honor",0x4f0,4,false,false},
  {"yuanbao",0x760,4,false,false},{"lingfu",0xbd8,4,false,false},{"gm_level",0x675,2,false,false}};
 for(const auto &field:fields)if(field.key==key&&(!hero||field.hero))return field;
 fail("该属性不能修改");
}
QString actorAttributeText(const QJsonValue &value){
 if(value.isArray()){QStringList parts;for(const auto &v:value.toArray())parts<<QString::number(v.toDouble(),'f',0);return parts.join('/');}
 return value.isDouble()?QString::number(value.toDouble(),'f',0):QString();
}
QJsonValue parseActorAttribute(const QString &key,const QString &text,bool hero){
 const auto spec=actorAttribute(key,hero);const auto parts=text.trimmed().split('/');
 if(parts.size()!=(spec.pair?2:1))fail(spec.pair?"数据格式不正确\r\n格式例子:  100/100":"请输入整数");
 QJsonArray result;
 for(auto part:parts){
  bool ok=false;const auto n=part.trimmed().toLongLong(&ok);
  const qint64 minimum=key=="luck"?-2147483648LL:0,maximum=spec.width==2||key=="level"?65535:2147483647;
  if(!ok||!QRegularExpression("^[+-]?[0-9]+$").match(part.trimmed()).hasMatch()||n<minimum||n>maximum)fail(QString("属性数值必须是 %1 至 %2 的整数").arg(minimum).arg(maximum));
  result.append(double(n));
 }
 return spec.pair?QJsonValue(result):result[0];
}

namespace {
quint32 attributeActor(HANDLE h,quint32 player,bool hero){
 return hero?verifiedHeroActor(h,player):player;
}
QByteArray attributeBytes(const ActorAttribute &spec,const QJsonValue &value){
 QByteArray bytes;auto parts=spec.pair?value.toArray():QJsonArray{value};
 if(parts.size()!=(spec.pair?2:1))fail("属性快照不完整");
 for(auto part:parts){if(!part.isDouble())fail("属性快照不完整");bytes+=le32(quint32(qint64(part.toDouble()))).left(spec.width);}return bytes;
}
}

QByteArray attributeEditBlob(quint32 memory,quint32 player,quint32 actor,const QByteArray &nameBytes,const ActorAttribute &spec,const QByteArray &before,const QByteArray &after,quint32 attributes,quint32 currencyNotify,bool hero,const QByteArray &effectiveBefore){
   const quint32 effectiveOffset=spec.key=="hp"?0x2ac:spec.key=="mp"?0x2b4:0;
   if(effectiveOffset&&effectiveBefore.size()!=8)fail("缺少当前生命或魔法属性快照");
   QByteArray code=QByteArray::fromHex("558bec535657");QVector<int> branches;
   auto compare=[&](quint32 address,const QByteArray &expected){for(int i=0;i<expected.size();){int n=qMin(4,expected.size()-i);if(n==3)n=2;code+=QByteArray::fromHex(n==4?"813d":n==2?"66813d":"803d")+le32(address+i)+expected.mid(i,n)+QByteArray::fromHex("0f85");branches<<code.size();code+=QByteArray(4,0);i+=n;}};
   compare(player+0x73,QByteArray(1,0));if(hero){compare(player+0xbb0,le32(actor));compare(actor+0x73,QByteArray(1,0));}
   compare(actor+0x106,nameBytes);compare(actor+spec.offset,before);
   if(effectiveOffset)compare(actor+effectiveOffset,effectiveBefore);
   for(int i=0;i<after.size();i+=spec.width)code+=QByteArray::fromHex(spec.width==2?"66c705":"c705")+le32(actor+spec.offset+i)+after.mid(i,spec.width);
   // The client packet and regeneration use effective HP/MP, while the
   // reference grid exposes their base pair. Commit both before notification.
   if(effectiveOffset)for(int i=0;i<8;i+=4)code+=QByteArray::fromHex("c705")+le32(actor+effectiveOffset+i)+after.mid(i,4);
   auto notify=[&](quint32 fn,int parameter){if(fn)code+=QByteArray::fromHex("b8")+le32(actor)+QByteArray::fromHex("ba")+le32(parameter)+QByteArray::fromHex("bb")+le32(fn)+QByteArray::fromHex("ffd3");};
   notify(currencyNotify,0);notify(attributes,hero?0x384:0x34);
   code+=QByteArray::fromHex("b801000000e9");int success=code.size();code+=QByteArray(4,0);int conflict=code.size();code+=QByteArray::fromHex("b802000000");int finish=code.size();
   code+=QByteArray::fromHex("c705")+le32(memory+480)+le32(1)+QByteArray::fromHex("8d65f45f5e5b5dc20400");for(auto pos:branches)code.replace(pos,4,le32(quint32(conflict-pos-4)));code.replace(success,4,le32(quint32(finish-success-4)));if(code.size()>=480)fail("属性提交调用长度超限");QByteArray blob(512,0);blob.replace(0,code.size(),code);return blob;
}

void Runtime::editAttribute(quint32 player,const QJsonObject &snapshot,const QString &key,const QJsonValue &value,bool hero){
 const auto spec=actorAttribute(key,hero);const auto normalized=parseActorAttribute(key,actorAttributeText(value),hero);
 if(normalized!=value)fail("属性值必须是整数或整数对");
 if(!snapshot.contains(key))fail("缺少属性快照，请刷新");
 const auto before=attributeBytes(spec,snapshot[key]),after=attributeBytes(spec,normalized);if(before==after)return;
 QMutexLocker lock(&mutex);drain();HANDLE h=open();auto guard=qScopeGuard([&]{if(!retained(h))CloseHandle(h);});
 validate(h,player);const auto actor=attributeActor(h,player,hero);
 if(actor!=quint32(snapshot["addr"].toDouble()))fail("角色对象已变化，请刷新");
 const auto name=gbk(snapshot["name"].toString());if(name.isEmpty()||name.size()>15)fail("角色名称快照无效");
 const auto nameBytes=QByteArray(1,char(name.size()))+name;
 if(readMemory(h,actor+0x106,nameBytes.size())!=nameBytes||readMemory(h,actor+spec.offset,before.size())!=before)fail("角色属性已变化，请刷新后修改");
 const quint32 effectiveOffset=key=="hp"?0x2ac:key=="mp"?0x2b4:0;
 const auto effectiveBefore=effectiveOffset?readMemory(h,actor+effectiveOffset,8):QByteArray();
 const auto image=engineImage(h);quint32 attributes=0,currencyNotify=0;
 if(key!="gm_level"&&key!="lingfu")attributes=actorFunction(image,"notify_attributes");
 if(key=="yuanbao"||key=="lingfu")currencyNotify=actorFunction(image,"notify_currency");
 QString recordPath;QJsonObject record;bool databaseSubmitted=false;
 try{
  if(key=="yuanbao"){
   Database db(env.password());
   const auto identityBytes=readMemory(h,player+0x588,8);const auto userId=(quint64(u32(identityBytes,4))<<32)|u32(identityBytes);
   YuanbaoEdit balance(db,snapshot["name"].toString(),userId,qint64(snapshot[key].toDouble()));
   const auto originalRows=balance.originalRows();
   recordPath=pathJoin(uniqueDirectory(pathJoin(env.root,"backups/actor-edits"),"yuanbao"),"record.json");
   record={{"role",snapshot["name"]},{"user_id",QString::number(userId)},{"before",snapshot[key]},{"after",normalized},{"original_rows",originalRows},{"state","prepared"}};writeBytes(recordPath,QJsonDocument(record).toJson());
   validate(h,player);if(readMemory(h,actor+spec.offset,before.size())!=before)fail("提交前元宝余额已变化，请刷新");
   record["state"]="database_submitting";writeBytes(recordPath,QJsonDocument(record).toJson());databaseSubmitted=true;
   balance.commit(qint64(normalized.toDouble()));
   record["state"]="database_confirmed";writeBytes(recordPath,QJsonDocument(record).toJson());
  }
  validate(h,player);
  const auto result=executeBlob(h,[&](quint32 memory){
   return attributeEditBlob(memory,player,actor,nameBytes,spec,before,after,attributes,currencyNotify,hero,effectiveBefore);
  });
  if(result!=1)fail("角色身份或属性在提交前变化，未写入内存");
  validate(h,player);if(attributeActor(h,player,hero)!=actor||readMemory(h,actor+spec.offset,after.size())!=after)fail("属性已提交但回读不一致，请刷新核对");
  if(effectiveOffset&&readMemory(h,actor+effectiveOffset,8)!=after)fail("生命或魔法当前值已变化，请刷新核对");
  if(!recordPath.isEmpty()){record["state"]="complete";writeBytes(recordPath,QJsonDocument(record).toJson());}
 }catch(const std::exception &ex){
  if(!recordPath.isEmpty()){record["state"]=databaseSubmitted?"outcome_unknown":"not_submitted";record["error"]=errorText(ex);try{writeBytes(recordPath,QJsonDocument(record).toJson());}catch(...){}if(databaseSubmitted)fail("元宝数据库提交后结果未完全确认，请勿重复提交；记录："+recordPath+"；"+errorText(ex));}throw;
 }
}
}
