#include "maintenance.h"
#include "role_database.h"
#include "log_encoding.h"
namespace jl {
QJsonArray roleOperationsFixtureChecks(const QString &password,const QString &database,const QString &root){
 Database db(password);QJsonArray checks;
 auto require=[&](bool ok,const QString &label){if(!ok)fail("角色操作编码验收失败："+label);checks.append(label);};
 auto rejected=[](const std::function<void()> &action){try{action();return false;}catch(const std::exception &){return true;}};
 const quint64 id=9007199254741007ULL;const QString name="黎高峰";
 auto roles=qualified(database,"user_index"),awards=qualified(database,"awardcodes"),balances=qualified(database,"yb_user_data");
 for(const auto &storage:QStringList{"gbk","latin1","utf8","utf8-latin1"}){
  auto charset=storage=="utf8-latin1"?QString("utf8"):storage;
  auto text=storage=="utf8-latin1"?QString("CONVERT(CONVERT(? USING latin1) USING utf8)"):QString("?");
  auto bytes=storage=="utf8"?name.toUtf8():gbk(name);
  auto check=[&](bool ok,const QString &label){require(ok,storage+"："+label);};
  db.query("CREATE TABLE "+roles+" (idx INT PRIMARY KEY,UserId BIGINT UNSIGNED,PTID VARCHAR(40),ChrName VARCHAR(64),IsDelete INT DEFAULT 0,level INT,Exp BIGINT,AdminLevel INT) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("CREATE TABLE "+awards+" (AwardCode VARCHAR(64) PRIMARY KEY,AwardCodeType INT,ActiveParam INT,Payload BLOB) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("CREATE TABLE "+balances+" (UserID BIGINT UNSIGNED PRIMARY KEY,PTID VARCHAR(40),ChrName VARCHAR(64),YBNum INT,GHomePayTotal BIGINT,LastModifyYBNumTime DATETIME) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("INSERT INTO "+roles+" VALUES (1,?,'pt1',"+text+",0,58,123,4)",{id,bytes});
  auto rawName=db.query("SELECT ChrName FROM "+roles).rows[0][0];
  if(charset=="utf8")check(db.query("SELECT * FROM "+roles+" WHERE ChrName=?",{gbk(name)}).rows.isEmpty(),"复现旧角色编辑及元宝查询无法定位中文角色");
  auto role=roleForEdit(db,name,id,QByteArray("pt1"),database);
  check(role.rows.size()==1&&role.rows[0][3]==rawName,"编辑定位保留原始姓名和64位身份");
  check(rejected([&]{roleForEdit(db,name,id+1,QByteArray("pt1"),database);})&&rejected([&]{roleForEdit(db,name,id,QByteArray("pt2"),database);}),"过期UserID或账号关联拒绝");
  saveRows(password,role,{{0,{{5,"59"},{6,"124"},{7,"3"}}}},root);
  auto changed=roleForEdit(db,name,id,QByteArray("pt1"),database);
  check(display(changed.rows[0][5])=="59"&&display(changed.rows[0][6])=="124"&&display(changed.rows[0][7])=="3"&&changed.rows[0][3]==rawName,"等级经验GM保存且姓名原字节不变");
  check(rejected([&]{saveRows(password,role,{{0,{{5,"60"}}}},root);}),"过期编辑快照拒绝覆盖");
  saveRows(password,changed,{{0,{{5,"58"},{6,"123"},{7,"4"}}}},root);
  check(roleForEdit(db,name,id,QByteArray("pt1"),database).rows==role.rows,"角色数值逐项恢复");
  auto snapshot=[&]{return db.query("SELECT * FROM "+awards+" ORDER BY AwardCode").rows;};
  auto recharge=[&](int amount){return npcRecharge(password,root,name,amount,true,database,database);};
  auto restore=[&](const QString &message){auto marker=QString("恢复材料：");auto folder=message.mid(message.indexOf(marker)+marker.size());auto sql=QString::fromUtf8(readBytes(pathJoin(folder,"恢复充值记录.sql")));for(auto part:sql.split(';'))if(!part.trimmed().isEmpty())db.query(part);};
  auto first=recharge(1);auto newRows=snapshot();
  check(newRows.size()==1&&newRows[0][0]==rawName&&display(newRows[0][1])=="1","NPC新增充值姓名字节与角色一致");
  check(npcRecharge(password,root,name,1,false,database,database)=="数量：1，状态：1","NPC中文查询回读");
  auto second=recharge(2);check(display(snapshot()[0][1])=="3","NPC未领取累加");restore(second);check(snapshot()==newRows,"NPC累加恢复SQL实际恢复原行");
  restore(first);check(snapshot().isEmpty(),"NPC新增恢复SQL实际仅删除增量");
  db.query("INSERT INTO "+awards+" VALUES (?,99,-1,?)",{rawName,QByteArray("a\0b",3)});auto claimed=snapshot();
  auto reset=recharge(2);check(display(snapshot()[0][1])=="2"&&display(snapshot()[0][2])=="1"&&snapshot()[0][3]==claimed[0][3],"NPC已领记录重置且其他字段保留");
  restore(reset);check(snapshot()==claimed,"NPC重置恢复SQL保留二进制字段");
  db.query("UPDATE "+awards+" SET AwardCodeType=2147483647,ActiveParam=1");auto limit=snapshot();check(rejected([&]{recharge(1);})&&snapshot()==limit,"NPC累计溢出拒绝且原表不变");
  db.query("DELETE FROM "+awards);
  check(rejected([&]{npcRecharge(password,root,name+"' OR 1=1 --",1,true,database,database);})&&snapshot().isEmpty(),"引号按完整名字查询且无误充值");
  db.query("UPDATE "+roles+" SET IsDelete=1");check(rejected([&]{recharge(1);})&&rejected([&]{YuanbaoEdit edit(db,name,id,0,database,database);}),"删除角色充值与元宝修改拒绝");db.query("UPDATE "+roles+" SET IsDelete=0");
  {YuanbaoEdit edit(db,name,id,0,database,database);check(edit.originalRows().isEmpty(),"元宝新增前原行为空");edit.commit(1);}
  auto balanceRows=[&]{return db.query("SELECT * FROM "+balances).rows;};
  auto one=balanceRows();check(one.size()==1&&databaseUnsignedId(one[0][0])==id&&one[0][2]==rawName&&display(one[0][3])=="1","元宝新增保留编码及64位ID");
  db.query("UPDATE "+balances+" SET GHomePayTotal=12345");
  {YuanbaoEdit edit(db,name,id,1,database,database);auto packed=edit.originalRows()[0].toArray();check(unpackValue(packed[2])==rawName&&unpackValue(packed[0])==one[0][0],"元宝审计保留姓名原字节与ID");edit.commit(2);}
  check(display(balanceRows()[0][3])=="2"&&display(balanceRows()[0][4])=="12345"&&balanceRows()[0][2]==rawName,"元宝修改保留充值总额和姓名");
  check(rejected([&]{YuanbaoEdit edit(db,name,id+1,2,database,database);})&&rejected([&]{YuanbaoEdit edit(db,name,id,1,database,database);}),"元宝错误身份与过期余额拒绝");
  {YuanbaoEdit edit(db,name,id,2,database,database);edit.commit(1);}
  check(display(balanceRows()[0][3])=="1","元宝恢复原余额");
  auto baseline=balanceRows();{YuanbaoEdit edit(db,name,id,1,database,database);check(rejected([&]{edit.commit(-1);})&&rejected([&]{edit.commit(2147483648LL);}),"元宝越界拒绝");}check(balanceRows()==baseline,"元宝拒绝后原表不变");
  db.query("UPDATE "+balances+" SET PTID='pt2'");check(rejected([&]{YuanbaoEdit edit(db,name,id,1,database,database);}),"元宝错误PTID拒绝");db.query("UPDATE "+balances+" SET PTID='pt1'");
  db.query("UPDATE "+balances+" SET ChrName='different'");check(rejected([&]{YuanbaoEdit edit(db,name,id,1,database,database);}),"同UserID不同姓名拒绝新增覆盖");db.query("UPDATE "+balances+" SET ChrName=?",{rawName});
  db.query("INSERT INTO "+roles+" SELECT 2,UserId+1,PTID,ChrName,0,level,Exp,AdminLevel FROM "+roles+" WHERE idx=1");
  check(rejected([&]{roleForEdit(db,name,id,QByteArray("pt1"),database);})&&rejected([&]{recharge(1);})&&rejected([&]{YuanbaoEdit edit(db,name,id,1,database,database);}),"重名角色编辑充值与元宝均拒绝");db.query("DELETE FROM "+roles+" WHERE idx=2");
  if(charset=="utf8"){
   auto otherText=storage=="utf8"?QString("CONVERT(CONVERT(? USING latin1) USING utf8)"):QString("?");auto otherBytes=storage=="utf8"?gbk(name):name.toUtf8();
   db.query("INSERT INTO "+roles+" VALUES (2,?,'pt1',"+otherText+",0,58,123,4)",{id+1,otherBytes});
   check(rejected([&]{roleForEdit(db,name,id,QByteArray("pt1"),database);})&&rejected([&]{recharge(1);})&&rejected([&]{YuanbaoEdit edit(db,name,id,1,database,database);}),"跨编码同名角色三项均拒绝");db.query("DELETE FROM "+roles+" WHERE idx=2");
   db.query("INSERT INTO "+awards+" VALUES (?,1,1,NULL), ("+otherText+",2,1,NULL)",{rawName,otherBytes});auto ambiguous=snapshot();
   check(rejected([&]{recharge(1);})&&rejected([&]{npcRecharge(password,root,name,1,false,database,database);})&&snapshot()==ambiguous,"跨编码充值重复记录查询写入均拒绝且不改表");
   db.query("INSERT INTO "+balances+" VALUES (?,'pt1',"+otherText+",5,0,now())",{id+1,otherBytes});auto conflict=balanceRows();check(rejected([&]{YuanbaoEdit edit(db,name,id,1,database,database);})&&balanceRows()==conflict,"跨编码重复元宝记录拒绝且不改表");
  }
  for(auto table:{awards,balances,roles})db.query("DROP TABLE "+table);
 }
 // Real installations mix UTF8 role names with binary award codes and latin1 currency names.
 for(const auto &source:QStringList{"gbk","utf8","utf8-latin1"})for(const auto &target:QStringList{"binary","gbk","latin1","utf8"}){
  auto charset=source=="utf8-latin1"?QString("utf8"):source;
  auto expression=source=="utf8-latin1"?QString("CONVERT(CONVERT(? USING latin1) USING utf8)"):QString("?");
  auto bytes=source=="utf8"?name.toUtf8():gbk(name);
  auto nameType=target=="binary"?QString("VARBINARY(64)"):QString("VARCHAR(64) CHARACTER SET ")+target;
  db.query("CREATE TABLE "+roles+" (idx INT PRIMARY KEY,UserId BIGINT UNSIGNED,PTID VARCHAR(40),ChrName VARCHAR(64),IsDelete INT DEFAULT 0) ENGINE=MyISAM DEFAULT CHARSET="+charset);
  db.query("CREATE TABLE "+awards+" (AwardCode "+nameType+" PRIMARY KEY,AwardCodeType INT,ActiveParam INT) ENGINE=MyISAM");
  db.query("CREATE TABLE "+balances+" (UserID BIGINT UNSIGNED PRIMARY KEY,PTID VARCHAR(40),ChrName "+nameType+",YBNum INT,GHomePayTotal BIGINT,LastModifyYBNumTime DATETIME) ENGINE=MyISAM");
  db.query("INSERT INTO "+roles+" VALUES (1,?,'pt1',"+expression+",0)",{id,bytes});
  QByteArray expected=gbk(name);if(target=="utf8")expected=source=="utf8"?name.toUtf8():db.query("SELECT CAST(CONVERT(CONVERT(? USING latin1) USING utf8) AS BINARY)",{gbk(name)}).rows[0][0].toByteArray();
  npcRecharge(password,root,name,1,true,database,database);npcRecharge(password,root,name,2,true,database,database);
  auto awarded=db.query("SELECT AwardCode,AwardCodeType FROM "+awards).rows;
  require(awarded.size()==1&&awarded[0][0].toByteArray()==expected&&display(awarded[0][1])=="3",source+"到"+target+"：NPC跨字段编码新增累加");
  {YuanbaoEdit edit(db,name,id,0,database,database);edit.commit(1);}{YuanbaoEdit edit(db,name,id,1,database,database);edit.commit(2);}
  auto paid=db.query("SELECT ChrName,YBNum FROM "+balances).rows;
  require(paid.size()==1&&paid[0][0].toByteArray()==expected&&display(paid[0][1])=="2",source+"到"+target+"：元宝跨字段编码新增修改");
  for(auto table:{awards,balances,roles})db.query("DROP TABLE "+table);
 }
 return checks;
}
}
