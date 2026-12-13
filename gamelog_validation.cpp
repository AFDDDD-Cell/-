#include "gamelog.h"
#include "log_encoding.h"
#include "maintenance.h"

namespace jl {
QJsonArray gameLogEncodingFixtureChecks(const QString &password,const QString &database,const QString &directory){
 Database db(password);QJsonArray checks;
 auto require=[&](bool ok,const QString &name){if(!ok)fail(name);checks.append(name);};
 int day=4;
 for(const auto &storage:QStringList{"utf8","gbk","latin1","utf8-latin1"}){
  const auto charset=storage=="utf8-latin1"?QString("utf8"):storage;
  auto table=qualified(database,QString("log2026010%1").arg(day));
  db.query("CREATE TABLE "+table+" (idx INT PRIMARY KEY,ItemName VARCHAR(64),ItemID INT,SelfName VARCHAR(64),Act INT,IsMonster INT,ActParam VARCHAR(64),LogTime DATETIME,Map VARCHAR(64),X INT) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  auto text=charset=="latin1"?QString("?"):"CONVERT(CONVERT(? USING "+QString(storage=="utf8-latin1"?"latin1":"gbk")+") USING "+charset+")";
  for(int i=0;i<105;++i)db.query("INSERT INTO "+table+" VALUES (?,"+text+",?,"+text+",?,?,"+text+",?,"+text+",?)",
   {i,gbk("金条"),42,gbk(i==104?"角色乙":"角色甲"),i==0?100:1,1,gbk(i==104?"角色甲":"备注乙"),QString("2026-01-0%1 12:00:00").arg(day),gbk("账号甲"),1});
  ++day;
 }
 const auto a=QDate(2026,1,4),b=QDate(2026,1,6);
 auto first=queryGameLogs(password,a,b,"角色名","角色甲",0,database);
 require(first.total==312&&first.rows.size()==200&&first.more,"UTF8、GBK和传统latin1日志按中文角色及交易对象筛选");
 auto second=queryGameLogs(password,a,b,"角色名","角色甲",200,database);
 require(second.total==312&&second.rows.size()==112&&!second.more&&first.rows[0][0]=="金条(42)"&&first.rows[0][1]=="角色甲"&&second.rows.last()[1]=="角色乙","跨字符集日期表分页与中文显示正确");
 auto item=queryGameLogs(password,a,a,"物品名","金条",0,database);
 require(item.total==104&&item.rows[0][4]=="备注乙","UTF8日志中文物品名精确搜索及备注显示");
 auto legacy=queryGameLogs(password,QDate(2026,1,7),QDate(2026,1,7),"物品名","金条",0,database);
 require(legacy.total==104&&legacy.rows[0][0]=="金条(42)"&&legacy.rows[0][1]=="角色甲"&&legacy.rows[0][4]=="备注乙","实际日志服GBK经latin1写入UTF8的中文记录可搜索并正确显示");
 auto credit=queryGameLogs(password,a,b,"元宝消耗","账号甲",0,database);
 require(credit.total==3&&credit.rows[0][1]=="账号甲"&&credit.rows[0][2]=="角色甲"&&credit.rows[0][3]=="金条","元宝消耗按真实列编码筛选账号并显示中文");
 db.query("CREATE TABLE "+qualified(database,"sellitemsold")+" (idx INT PRIMARY KEY,UpdateTime DATETIME,CharName VARCHAR(64),TargetName VARCHAR(64),Credit INT) ENGINE=MyISAM DEFAULT CHARSET=utf8");
 db.query("INSERT INTO "+qualified(database,"sellitemsold")+" VALUES (1,'2026-01-04 12:00:00',CONVERT(CONVERT(? USING gbk) USING utf8),CONVERT(CONVERT(? USING gbk) USING utf8),7)",{gbk("角色乙"),gbk("角色甲")});
 auto trade=queryGameLogs(password,a,b,"元宝交易","角色甲",0,database);
 require(trade.total==1&&trade.rows[0][1]=="角色乙"&&trade.rows[0][2]=="角色甲","UTF8交易日志按交易双方筛选并显示中文");
 auto file=pathJoin(directory,"chinese-logs.csv");
 require(exportGameLogs(password,a,b,"角色名","角色甲",file,database)==312&&QString::fromUtf8(readBytes(file)).contains("金条(42)")&&readBytes(file).count('\n')==313,"中文日志导出跨过分页并保持UTF8内容");
 int sampleDay=4;
 for(const auto &storage:QStringList{"utf8","gbk","latin1","utf8-latin1"}){
  const auto charset=storage=="utf8-latin1"?QString("utf8"):storage;
  auto name=QString("log2026010%1").arg(sampleDay++);auto table=qualified(database,name);
  auto expression=charset=="latin1"?QString("?"):"CONVERT(CONVERT(? USING "+QString(storage=="utf8-latin1"?"latin1":"gbk")+") USING "+charset+")";
  auto initial=readLogTablePage(db,database,name,"金条",0);
  require(initial.rows.size()==105&&initial.rows[0][1]=="金条"&&initial.rows[0][3]=="角色甲",storage+"其他日志中文查询及显示");
  auto insert=[&](int id,const QByteArray &text){db.query("INSERT INTO "+table+" (idx,ItemName) VALUES (?,"+expression+")",{id,text});};
  for(int i=105;i<205;++i)insert(i,gbk("金条"));
  auto first=readLogTablePage(db,database,name,"金",0),second=readLogTablePage(db,database,name,"金",200);
  require(first.rows.size()==200&&first.more&&second.rows.size()==5&&!second.more,storage+"其他日志中文子串及200条分页");
  insert(1000,gbk("符_%!"));
  require(readLogTablePage(db,database,name,"_%!",0).rows.size()==1&&readLogTablePage(db,database,name,"金条' OR 1=1 --",0).rows.isEmpty(),storage+"其他日志通配符及引号按普通文字匹配");
  auto trail=QByteArray::fromHex("815f");insert(1001,trail);
  auto glyph=QTextCodec::codecForName("GBK")->toUnicode(trail);
  require(readLogTablePage(db,database,name,glyph,0).rows.size()==1,storage+"其他日志GBK尾字节下划线不会成为通配符");
  require(readLogTablePage(db,database,name,"不存在日志",0).rows.isEmpty(),storage+"其他日志无匹配返回空结果");
 }
 bool rejected=false;try{queryLogTable(password,database,"log20260104","金条");}catch(const std::exception &e){rejected=errorText(e).contains("数据表不在日志查询范围");}
 require(rejected,"其他日志入口仍拒绝允许目录外的测试表");
 return checks;
}
}
