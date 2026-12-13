#include "mail_database.h"
namespace jl {
QJsonArray mailEncodingFixtureChecks(Database &db,const QString &database){
 QJsonArray checks;
 auto require=[&](bool ok,const QString &name){if(!ok)fail("邮件编码验收失败："+name);checks.append(name);};
 auto rejected=[](const std::function<void()> &action){try{action();return false;}catch(const std::exception &){return true;}};
 const quint64 userId=180001000000002ULL;
 const QString role="黎高峰",item="金条",context="管理员发放 mail-codec-fixture 1";
 for(const auto &storage:QStringList{"gbk","latin1","utf8","utf8-latin1"}){
  const auto charset=storage=="utf8-latin1"?QString("utf8"):storage;
  auto table=[&](const QString &name){return qualified(database,name);};
  for(const auto &name:{"user_index","stditems","mailitem","attachitem"})db.query("DROP TABLE IF EXISTS "+table(name));
  db.query("CREATE TABLE "+table("user_index")+" (idx INT PRIMARY KEY,UserId BIGINT UNSIGNED,ChrName VARCHAR(64),IsDelete INT) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("CREATE TABLE "+table("stditems")+" (idx INT PRIMARY KEY,iname VARCHAR(64)) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("CREATE TABLE "+table("mailitem")+" (idx BIGINT UNSIGNED PRIMARY KEY,recvId BIGINT UNSIGNED,recvName VARCHAR(64),title VARCHAR(64),context VARCHAR(200),moneyType INT,moneyCount INT,attachNum INT) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("CREATE TABLE "+table("attachitem")+" (idx INT PRIMARY KEY,mailId BIGINT UNSIGNED,data BLOB) ENGINE=MyISAM");
  const auto text=storage=="utf8-latin1"?QString("CONVERT(CONVERT(? USING latin1) USING utf8)"):QString("?");
  auto bytes=[&](const QString &s){return storage=="utf8"?s.toUtf8():gbk(s);};
  db.query("INSERT INTO "+table("user_index")+" VALUES (1,?,"+text+",0)",{userId,bytes(role)});
  db.query("INSERT INTO "+table("stditems")+" VALUES (1,"+text+")",{bytes(item)});
  if(charset=="utf8")require(db.query("SELECT UserId FROM "+table("user_index")+" WHERE ChrName=?",{gbk(role)}).rows.isEmpty(),storage+"复现旧GBK收件人查询无匹配");
  require(mailRecipientId(db,role,database)==userId,storage+"中文收件人解析且64位UserID精确");
  validateMailItems(db,{item},database);require(true,storage+"中文附件物品校验");
  require(rejected([&]{mailRecipientId(db,"不存在",database);})&&rejected([&]{validateMailItems(db,{"不存在"},database);}),storage+"未知角色和物品拒绝");
  db.query("UPDATE "+table("user_index")+" SET IsDelete=1 WHERE idx=1");require(rejected([&]{mailRecipientId(db,role,database);}),storage+"已删除角色拒绝");db.query("UPDATE "+table("user_index")+" SET IsDelete=0 WHERE idx=1");
  MailReceiptReader reader(db,database);
  require(reader.find(userId,role,context,0,1,1)==0,storage+"尚未入库返回未确认");
  db.query("INSERT INTO "+table("mailitem")+" VALUES (7,?,"+text+","+text+","+text+",0,1,1)",{userId,bytes(role),bytes("邮件系统"),bytes(context)});
  require(reader.find(userId,role,context,0,1,1)==0,storage+"附件未入库继续等待");
  db.query("INSERT INTO "+table("attachitem")+" VALUES (1,7,?)",{QByteArray(207,'a')});
  require(reader.find(userId,role,context,0,1,1)==0,storage+"附件长度错误不确认");
  db.query("UPDATE "+table("attachitem")+" SET data=? WHERE idx=1",{QByteArray(208,'a')});
  require(reader.find(userId,role,context,0,1,1)==7,storage+"中文收件人标题正文和附件完整确认");
  require(reader.find(userId+1,role,context,0,1,1)==0&&reader.find(userId,role,context+"x",0,1,1)==0&&reader.find(userId,role+"x",context,0,1,1)==0,storage+"错误身份或不同批次绝不确认");
  require(rejected([&]{reader.find(userId,role,context,0,2,1);})&&rejected([&]{reader.find(userId,role,context,1,1,1);})&&rejected([&]{reader.find(userId,role,context,0,1,2);}),storage+"货币类型数量和附件数不符拒绝");
  db.query("INSERT INTO "+table("mailitem")+" SELECT 8,recvId,recvName,title,context,moneyType,moneyCount,attachNum FROM "+table("mailitem")+" WHERE idx=7");
  require(rejected([&]{reader.find(userId,role,context,0,1,1);}),storage+"重复邮件拒绝");
  db.query("INSERT INTO "+table("user_index")+" SELECT 2,UserId+1,ChrName,0 FROM "+table("user_index")+" WHERE idx=1");
  db.query("INSERT INTO "+table("stditems")+" SELECT 2,iname FROM "+table("stditems")+" WHERE idx=1");
  require(rejected([&]{mailRecipientId(db,role,database);})&&rejected([&]{validateMailItems(db,{item},database);}),storage+"重名角色和物品拒绝");
  db.query("DELETE FROM "+table("user_index")+" WHERE idx=2");db.query("DELETE FROM "+table("stditems")+" WHERE idx=2");
  require(rejected([&]{mailRecipientId(db,role+"' OR 1=1 --",database);}),storage+"引号按文字匹配不会扩大收件范围");
  const quint64 largeId=9007199254741007ULL;
  db.query("INSERT INTO "+table("user_index")+" VALUES (3,?,'88888',0)",{largeId});
  db.query("INSERT INTO "+table("mailitem")+" VALUES (?,?,'88888',"+text+","+text+",1,9,0)",{largeId,largeId,bytes("邮件系统"),bytes(context+" 2")});
  require(mailRecipientId(db,"88888",database)==largeId&&reader.find(largeId,"88888",context+" 2",1,9,0)==largeId,storage+"数字角色纯货币邮件且超过double精度的ID不丢失");
  if(charset=="utf8"){
   const auto other=storage=="utf8"?QString("CONVERT(CONVERT(? USING latin1) USING utf8)"):QString("?");
   auto otherBytes=[&](const QString &s){return storage=="utf8"?gbk(s):s.toUtf8();};
   db.query("INSERT INTO "+table("user_index")+" VALUES (2,?,"+other+",0)",{userId+1,otherBytes(role)});
   db.query("INSERT INTO "+table("stditems")+" VALUES (2,"+other+")",{otherBytes(item)});
   require(rejected([&]{mailRecipientId(db,role,database);})&&rejected([&]{validateMailItems(db,{item},database);}),storage+"正常UTF8与转码UTF8同名冲突拒绝");
   db.query("DELETE FROM "+table("mailitem")+" WHERE idx=8");
   db.query("INSERT INTO "+table("mailitem")+" VALUES (8,?,"+other+","+other+","+other+",0,1,1)",{userId,otherBytes(role),otherBytes("邮件系统"),otherBytes(context)});
   require(rejected([&]{reader.find(userId,role,context,0,1,1);}),storage+"跨编码重复邮件拒绝");
  }
 }
 for(const auto &name:{"user_index","stditems","mailitem","attachitem"})db.query("DROP TABLE "+qualified(database,name));
 return checks;
}
}
