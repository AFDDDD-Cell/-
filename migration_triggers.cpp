#include "migration_triggers.h"
#include "migration_insert.h"

namespace jl {
QVector<MergeTrigger> mergeTriggers(Database &db,const QString &schema,const QString &table){
 QVector<MergeTrigger> result;
 auto rows=db.query("SELECT TRIGGER_NAME,EVENT_MANIPULATION,ACTION_TIMING,CHARACTER_SET_CLIENT,COLLATION_CONNECTION,SQL_MODE,HEX(TRIGGER_NAME) FROM information_schema.TRIGGERS WHERE EVENT_OBJECT_SCHEMA=? AND EVENT_OBJECT_TABLE=? ORDER BY ACTION_TIMING,EVENT_MANIPULATION,ACTION_ORDER,TRIGGER_NAME",{schema,table}).rows;
 for(const auto &row:rows){
  MergeTrigger t;t.schema=schema;t.name=QString::fromUtf8(row[0].toByteArray());t.event=display(row[1]);t.timing=display(row[2]);t.charset=display(row[3]);t.collation=display(row[4]);t.sqlMode=display(row[5]);
  Database::ident(t.charset);Database::ident(t.collation);
  if(!QStringList{"INSERT","UPDATE","DELETE"}.contains(t.event))fail("触发器事件无效");
  if(t.timing!="BEFORE"&&t.timing!="AFTER")fail("触发器时机无效");
  // Ask MySQL to encode the body in its original client character set.
  // Passing it through the launcher's GBK codec would corrupt latin1/UTF8 SQL.
  auto body=db.query("SELECT CONVERT(ACTION_STATEMENT USING "+t.charset+"),CONVERT(DEFINER USING "+t.charset+") FROM information_schema.TRIGGERS WHERE EVENT_OBJECT_SCHEMA=? AND EVENT_OBJECT_TABLE=? AND HEX(TRIGGER_NAME)=?",{schema,table,row[6]}).rows;
  if(body.size()!=1)fail("合区期间触发器已变化");
  t.body=body[0][0].toByteArray();t.definer=body[0][1].toByteArray();
  if(t.body.isEmpty()||t.definer.lastIndexOf('@')<=0)fail("触发器定义不完整");
  if(t.event=="INSERT")validateMergeInsert(db,table,t);
  result<<t;
 }
 return result;
}
QJsonArray mergeTriggerRecord(const QVector<MergeTrigger> &triggers){
 QJsonArray result;
 for(const auto &t:triggers)result.append(QJsonObject{{"schema",t.schema},{"name",t.name},{"event",t.event},{"timing",t.timing},{"charset",t.charset},{"collation",t.collation},{"sql_mode",t.sqlMode},{"body",QString::fromLatin1(t.body.toBase64())},{"definer",QString::fromLatin1(t.definer.toBase64())}});
 return result;
}
void cloneMergeTriggers(Database &db,const QVector<MergeTrigger> &triggers,const QString &table,const QString &prefix,const QMap<QString,QString> &redirect){
 auto quote=[](QByteArray value){value.replace("`","``");return '`'+value+'`';};
 int n=0;
 for(const auto &t:triggers){
  db.query("SET SESSION sql_mode=?",{t.sqlMode});
  db.query("SET character_set_client="+t.charset+",collation_connection="+t.collation);
  int at=t.definer.lastIndexOf('@');
  auto body=t.body;
  for(int i=t.insertTargets.size()-1;i>=0;--i){const auto &target=t.insertTargets[i];auto name=qualified(target.schema,target.table);if(!redirect.isEmpty()){if(!redirect.contains(name))fail("INSERT触发器外部表缺少暂存映射");body.replace(target.offset,target.length,redirect[name].toLatin1());}}
  auto statement="CREATE DEFINER="+quote(t.definer.left(at))+'@'+quote(t.definer.mid(at+1))+" TRIGGER "+qualified(t.schema,prefix+QString::number(n++)).toLatin1()+' '+t.timing.toLatin1()+' '+t.event.toLatin1()+" ON "+table.toLatin1()+" FOR EACH ROW "+body;
  db.queryBytes(statement);
 }
 db.query("SET character_set_client=latin1,collation_connection=latin1_swedish_ci");
 db.query("SET SESSION sql_mode='STRICT_ALL_TABLES,NO_ENGINE_SUBSTITUTION'");
}
}
