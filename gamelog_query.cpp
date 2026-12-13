#include "gamelog.h"
#include "log_encoding.h"

namespace jl {
namespace {
const QStringList itemHeaders={"物品名","角色名","动作","数量","备注","标志","发生日期"};
const QStringList creditHeaders={"发生日期","帐号","角色","物品名","数量","元宝数","元宝±","备注"};
const QStringList tradeHeaders={"发生日期","交易角色","寄售角色","元宝数"};
const QStringList conditions={"物品ID","物品名","角色名","元宝消耗","元宝交易"};
struct Plan {
 QString table,where,order;QStringList columns;QVariantList params;bool item=false;
 QMap<QString,QByteArray> codecs;
};
struct Plans {QStringList headers;QVector<Plan> tables;};
void loadCodecs(Database &db,Plan &plan){plan.codecs=logColumnCodecs(db,plan.table);}
QByteArray keywordBytes(const Plan &plan,const QString &field,const QString &word){return logKeywordBytes(word,plan.codecs.value(field.toLower(),"GBK"));}
void matchText(Plan &plan,const QStringList &fields,const QString &word){
 QStringList clauses;
 for(const auto &field:fields){
  const auto column=Database::ident(field);clauses<<"CAST("+column+" AS BINARY)=?";plan.params<<keywordBytes(plan,field,word);
  if(plan.codecs.value(field.toLower())=="UTF-8"&&decode(gbk(word))==word){
   // Some ItemLogServer versions send GBK through a latin1 connection into UTF8 columns.
   clauses<<"CAST("+column+" AS BINARY)=CAST(CONVERT(CONVERT(? USING latin1) USING utf8) AS BINARY)";plan.params<<gbk(word);
  }
 }
 plan.where+=" AND ("+clauses.join(" OR ")+")";
}
Plans plan(Database &db,const QDate &start,const QDate &end,const QString &condition,const QString &input,const QString &database){
 if(!start.isValid()||!end.isValid()||start>end)fail("开始日期不能晚于结束日期");
 if(!conditions.contains(condition))fail("请选择查询条件");
 const auto word=input.trimmed();Plans result;
 if(condition=="元宝交易"){
  result.headers=tradeHeaders;
  auto found=db.query("SELECT TABLE_NAME FROM information_schema.TABLES WHERE TABLE_SCHEMA=? AND LOWER(TABLE_NAME)=?",{database,"sellitemsold"});
  if(found.rows.isEmpty())return result;
  Plan t;t.table=qualified(database,display(found.rows[0][0]));t.where=" WHERE DATE(UpdateTime)>=? AND DATE(UpdateTime)<=?";
  t.columns=QStringList{"UpdateTime","CharName","TargetName","Credit"};t.order="UpdateTime,idx";t.params={start.toString(Qt::ISODate),end.toString(Qt::ISODate)};
  loadCodecs(db,t);if(!word.isEmpty())matchText(t,{"CharName","TargetName"},word);result.tables<<t;return result;
 }
 const bool item=condition!="元宝消耗";result.headers=item?itemHeaders:creditHeaders;
 quint64 itemId=0;
 if(condition=="物品ID"&&!word.isEmpty()){
  bool ok=false;itemId=word.toULongLong(&ok);
  if(!ok||!QRegularExpression("^[0-9]+$").match(word).hasMatch()||itemId>4294967295ULL)fail("物品ID必须是0至4294967295的整数");
 }
 QStringList selected;
 for(const auto &row:db.query("SELECT TABLE_NAME FROM information_schema.TABLES WHERE TABLE_SCHEMA=? AND TABLE_TYPE=?",{database,"BASE TABLE"}).rows){
  auto name=display(row[0]);if(!QRegularExpression("^log[0-9]{8}$").match(name).hasMatch())continue;
  auto date=QDate::fromString(name.mid(3),"yyyyMMdd");if(date.isValid()&&date>=start&&date<=end)selected<<name;
 }
 selected.sort();
 for(const auto &name:selected){
  Plan t;t.table=qualified(database,name);t.item=item;t.order="LogTime,idx";
  t.columns=item?QStringList{"ItemName","ItemID","SelfName","Act","IsMonster","ActParam","IsMonster","LogTime"}:
   QStringList{"LogTime","Map","SelfName","ItemName","IsMonster","ItemID","X","ActParam"};
  loadCodecs(db,t);
  if(!item)t.where=" WHERE Act=100";
  else if(!word.isEmpty())t.where=" WHERE Act<>100";
  if(!word.isEmpty()){
   if(condition=="物品ID"){t.where+=" AND ItemID=?";t.params<<itemId;}
   else if(condition=="物品名")matchText(t,{"ItemName"},word);
   else if(condition=="角色名")matchText(t,{"SelfName","ActParam"},word);
   else matchText(t,{"Map","SelfName"},word);
  }
  result.tables<<t;
 }
 return result;
}
QStringList present(const QVector<QVariant> &row,const Plan &plan){
 QStringList values;
 for(int i=0;i<row.size();++i){
  auto codec=plan.codecs.value(plan.columns[i].toLower());
  values<<logValueText(row[i],codec);
 }
 if(plan.item){values[0]+='('+values[1]+')';values.removeAt(1);}return values;
}
QByteArray csvRow(QStringList row){QStringList escaped;for(auto value:row){if(!value.isEmpty()&&QString("=+-@\t\r").contains(value[0]))value.prepend('\'');value.replace('"',"\"\"");escaped<<'"'+value+'"';}return (escaped.join(',')+"\r\n").toUtf8();}
}
GameLogResult queryGameLogs(const QString &password,const QDate &start,const QDate &end,const QString &condition,const QString &keyword,quint64 offset,const QString &database){
 Database db(password);auto p=plan(db,start,end,condition,keyword,database);GameLogResult result;result.headers=p.headers;result.tables=p.tables.size();QVector<quint64> counts;
 for(const auto &t:p.tables){auto count=display(db.query("SELECT COUNT(*) FROM "+t.table+t.where,t.params).rows[0][0]).toULongLong();counts<<count;result.total+=count;}
 quint64 skip=offset;int remaining=200;
 for(int i=0;i<p.tables.size()&&remaining;++i){
  if(skip>=counts[i]){skip-=counts[i];continue;}
  const auto &t=p.tables[i];auto args=t.params;args<<remaining<<skip;
  auto rows=db.query("SELECT "+t.columns.join(',')+" FROM "+t.table+t.where+" ORDER BY "+t.order+" LIMIT ? OFFSET ?",args);
  for(const auto &row:rows.rows)result.rows<<present(row,t);remaining-=rows.rows.size();skip=0;
 }
 result.more=offset+quint64(result.rows.size())<result.total;return result;
}
quint64 exportGameLogs(const QString &password,const QDate &start,const QDate &end,const QString &condition,const QString &keyword,const QString &path,const QString &database){
 Database db(password);auto p=plan(db,start,end,condition,keyword,database);QSaveFile output(path);if(!output.open(QIODevice::WriteOnly))fail(output.errorString());
 auto put=[&](const QByteArray &bytes){if(output.write(bytes)!=bytes.size())fail("导出写入失败："+output.errorString());};put("\xef\xbb\xbf");put(csvRow(p.headers));quint64 total=0;
 for(const auto &t:p.tables){quint64 offset=0;while(true){auto args=t.params;args<<500<<offset;
  auto rows=db.query("SELECT "+t.columns.join(',')+" FROM "+t.table+t.where+" ORDER BY "+t.order+" LIMIT ? OFFSET ?",args);
  for(const auto &row:rows.rows){put(csvRow(present(row,t)));++total;}offset+=rows.rows.size();if(rows.rows.size()<500)break;
 }}
 if(!output.commit())fail("导出提交失败："+output.errorString());return total;
}
}
