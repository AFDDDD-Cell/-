#include "migration.h"
#include "gamelog.h"
#include "maintenance.h"
#include "data.h"
#include "central.h"
#include "mail_database.h"
namespace jl {
QJsonArray roleOperationsFixtureChecks(const QString&,const QString&,const QString&);
QJsonObject mergeFixtureChecks(const QString&,const QString&);
QJsonObject migrationTriggerFixtureChecks(const QString&,const QString&,bool);
QJsonObject databaseFixtureChecks(const QString &root){
 Environment env(root);auto password=env.password();Database db(password);auto fixture="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);QStringList owned{fixture};QTemporaryDir temporary(pathJoin(QCoreApplication::applicationDirPath(),"database-fixture-XXXXXX"));if(!temporary.isValid())fail("无法创建数据库验证记录目录");QJsonArray checks;auto require=[&](bool good,const QString&name){if(!good)fail("隔离数据库测试失败："+name);checks.append(name);};
 auto cleanup=[&]{for(auto name:owned){if(!QRegularExpression("^jl_(cpp_fixture_[a-f0-9]{12}|merge_[0-9]{8}_[0-9]{6}_[a-f0-9]{8})$").match(name).hasMatch())fail("测试库清理边界无效");db.query("DROP DATABASE IF EXISTS "+Database::ident(name));}if(!temporary.remove())fail("隔离测试目录清理失败");};
 try{
 auto mailSchema="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);owned<<mailSchema;
 db.query("CREATE DATABASE "+Database::ident(mailSchema));
 for(const auto &check:mailEncodingFixtureChecks(db,mailSchema))checks.append(check);
 for(const auto &check:roleOperationsFixtureChecks(password,mailSchema,temporary.path()))checks.append(check);
 db.query("CREATE DATABASE "+Database::ident(fixture));auto table=qualified(fixture,"normal");db.query("CREATE TABLE "+table+" (id BIGINT PRIMARY KEY,pt_id VARCHAR(20) CHARACTER SET gbk,uid VARCHAR(20) CHARACTER SET gbk,payload BLOB) ENGINE=MyISAM");db.query("INSERT INTO "+table+" VALUES (1,?,?,?)",{gbk("pt1"),gbk("账号甲"),QByteArray("a\0b",3)});
 MigrationPlan plan;plan.mode="mongo_accounts";plan.bundleId=QUuid::createUuid().toString(QUuid::Id128);plan.coverage="隔离测试";plan.baseline=migrationSnapshot(db,{"account.normal"},{{"account",fixture}});Record row{{"id",qlonglong(2)},{"pt_id",gbk("pt2")},{"uid",gbk("账号乙")},{"payload",QByteArray("\0xyz",4)}};plan.incoming["account.normal"]={row};
 auto audit=qualified(fixture,"insert_audit");
 db.query("CREATE TABLE "+audit+" (id BIGINT) ENGINE=MyISAM");
 db.query("CREATE TRIGGER "+qualified(fixture,"v8_insert_side_effect")+" AFTER INSERT ON "+table+" FOR EACH ROW INSERT INTO "+audit+" SELECT NEW.id UNION SELECT NEW.id");
 bool insertRejected=false;
 try{applyMigration(password,temporary.path(),plan,[]{return true;},{{"account",fixture}});}catch(const std::exception &error){insertRejected=errorText(error).contains("INSERT触发器");}
 require(insertRejected&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+audit).rows[0][0])=="0","未验证的INSERT SELECT UNION预检拒绝且未写原表或审计表");
 auto rejected=QDir(pathJoin(temporary.path(),"backups")).entryInfoList({"merge-*"},QDir::Dirs|QDir::NoDotAndDotDot);
 require(rejected.size()==1,"预检拒绝保留唯一操作记录");
 auto rejectedReport=readJson(pathJoin(rejected.first().absoluteFilePath(),"operation.json")).object();
 require(rejectedReport["state"]=="preparation_failed"&&rejectedReport["error"].toString().contains("INSERT触发器"),"预检拒绝明确记录失败原因而非停留准备中");
 require(display(db.query("SELECT COUNT(*) FROM information_schema.SCHEMATA WHERE SCHEMA_NAME=?",{rejectedReport["stage_database"].toString()}).rows[0][0])=="0","预检拒绝未创建暂存数据库");
 db.query("INSERT INTO "+table+" VALUES (3,?,?,?)",{gbk("pt3"),gbk("触发器验证"),QByteArray("probe")});
 require(display(db.query("SELECT id FROM "+audit).rows[0][0])=="3","预检拒绝后原INSERT触发器仍有效");
 db.query("DELETE FROM "+table+" WHERE id=3");db.query("DROP TRIGGER "+qualified(fixture,"v8_insert_side_effect"));
 auto folder=applyMigration(password,temporary.path(),plan,[]{return true;},{{"account",fixture}});auto report=readJson(pathJoin(folder,"operation.json")).object();owned<<report["stage_database"].toString();require(report["state"]=="tables_swapped","MyISAM暂存表切换");auto rows=db.query("SELECT id,uid,payload FROM "+table+" ORDER BY id").rows;require(rows.size()==2&&display(rows[1][1])=="账号乙"&&rows[1][2].toByteArray()==QByteArray("\0xyz",4),"迁移二进制和中文字段回读");require(display(db.query("SELECT COUNT(*) FROM "+qualified(owned.last(),"old_00")).rows[0][0])=="1","原表完整保留");bool duplicate=false;try{applyMigration(password,temporary.path(),plan,[]{return true;},{{"account",fixture}});}catch(...){duplicate=true;}require(duplicate,"迁移重复批次保护");
 auto restore=QString::fromUtf8(readBytes(pathJoin(folder,"恢复原数据.sql"))).trimmed();if(restore.endsWith(';'))restore.chop(1);db.query(restore);require(display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","恢复SQL实际回退");
 plan.bundleId=QUuid::createUuid().toString(QUuid::Id128);db.query("UPDATE "+table+" SET uid=? WHERE id=1",{gbk("外部改动")});bool stale=false;try{applyMigration(password,temporary.path(),plan,[]{return true;},{{"account",fixture}});}catch(...){stale=true;}require(stale&&display(db.query("SELECT uid FROM "+table+" WHERE id=1").rows[0][0])=="外部改动","预览过期拒绝覆盖");for(auto directory:QDir(pathJoin(temporary.path(),"backups")).entryInfoList({"merge-*"},QDir::Dirs|QDir::NoDotAndDotDot)){auto op=readJson(pathJoin(directory.absoluteFilePath(),"operation.json")).object();auto stage=op["stage_database"].toString();if(!owned.contains(stage))owned<<stage;
  if(op["bundle_id"]==plan.bundleId){
   require(op["state"]=="preparation_failed"&&op["error"].toString().contains("预览后数据已变化"),"预览过期记录明确保存失败原因");
   require(display(db.query("SELECT COUNT(*) FROM "+qualified(stage,"new_00")).rows[0][0])=="0","预览过期时暂存表未写入源数据");
  }
 }


 auto editTable=qualified(fixture,"editable");db.query("CREATE TABLE "+editTable+" (id INT AUTO_INCREMENT PRIMARY KEY,Name VARCHAR(30) CHARACTER SET gbk,value INT) ENGINE=MyISAM");db.query("INSERT INTO "+editTable+" (Name,value) VALUES (?,?)",{gbk("测试物品"),7});TableData editable;editable.database=fixture;editable.table="editable";editable.columns=schema(db,fixture,"editable");editable.rows=db.query("SELECT * FROM "+editTable).rows;auto saved=saveRows(password,editable,{{0,{{1,"修改物品"},{2,"8"}}}},temporary.path());require(saved.first==1&&display(db.query("SELECT Name FROM "+editTable).rows[0][0])=="修改物品","属性表修改与中文回读");bool obsoleteEdit=false;try{saveRows(password,editable,{{0,{{2,"9"}}}},temporary.path());}catch(...){obsoleteEdit=true;}require(obsoleteEdit,"属性表过期编辑拒绝覆盖");editable.rows=db.query("SELECT * FROM "+editTable).rows;auto inserted=saveRows(password,editable,{{1,{{1,"新增物品"},{2,"10"}}}},temporary.path());require(inserted.first==1&&db.query("SELECT * FROM "+editTable).rows.size()==2,"属性表新增与自增编号回读");
 // Reproduce the 106 account schema: no blacklist, creat_ip or login_ip.
 auto apiDb="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);owned<<apiDb;db.query("CREATE DATABASE "+Database::ident(apiDb));
 auto normal=qualified(apiDb,"normal"),ticket=qualified(apiDb,"ticket");
 db.query("CREATE TABLE "+normal+" (id INT AUTO_INCREMENT PRIMARY KEY,pt_id CHAR(20) NOT NULL,uid CHAR(10) NOT NULL,password CHAR(20) NOT NULL,safecode CHAR(20) NOT NULL,login_time DATETIME NOT NULL,create_time DATETIME NOT NULL,accountState INT DEFAULT 0) ENGINE=MyISAM");
 db.query("CREATE TABLE "+ticket+" (id INT AUTO_INCREMENT PRIMARY KEY,pt_id CHAR(20),ticket CHAR(50),create_time BIGINT) ENGINE=MyISAM");
 Environment apiEnv(pathJoin(temporary.path(),"account-api"));auto serverList=QJsonObject{{"servers",QJsonArray{QJsonObject{{"zonename","隔离区"}}}},{"verinfo",QJsonArray()},{"extra","retained"}};
 writeBytes(pathJoin(apiEnv.www,"serverlist.json"),QJsonDocument(serverList).toJson());
 auto request=[](const QString &id,const QString &password="Pass123!",const QString &safe="Safe123!"){QUrlQuery q;q.addQueryItem("id",id);q.addQueryItem("psw",password);q.addQueryItem("safecode",safe);return q;};
 auto api=[&](const QString &route,const QUrlQuery &query){return accountApi(apiEnv,password,route,query,"192.0.2.7",apiDb);};
 require(api("/reg",request("ApiUser01","short"))["des"].toString()=="注册失败！\r\n密码不能小于6位，不能大于12位","注册密码长度、提示及顺序与天龙一致");
 require(api("/reg",request("ApiUser01"))["des"].toString()=="注册成功！祝您游戏愉快！"&&display(db.query("SELECT COUNT(*) FROM "+normal).rows[0][0])=="1","106原始账号结构无blacklist及IP字段仍可注册");
 require(api("/reg",request("ApiUser01"))["des"].toString()=="注册失败！\r\n该账号已被注册，请换一个","重复注册遵循原版提示且不重复写入");
 auto denied=api("/account",request("ApiUser01","wrong123"));require(denied["code"].toInt()==-108&&denied["des"].toString()=="密码不正确！","登录密码错误与天龙错误码一致");
 auto logged=api("/account",request("ApiUser01"));require(logged["code"].toInt()==0&&logged["list"].toObject()==serverList&&logged["last"].toString()=="nil"&&logged["phone"].toString()=="0","登录返回完整serverlist及天龙协议字段");
 QUrlQuery ticketQuery;ticketQuery.addQueryItem("ticket",logged["ticket"].toString());require(verifyTicket(apiEnv,password,ticketQuery,apiDb)==display(db.query("SELECT pt_id FROM "+normal).rows[0][0]),"登录票据可被验证接口读取");
 TableData accountData{apiDb,"normal",schema(db,apiDb,"normal"),db.query("SELECT * FROM "+normal).rows};int stateColumn=-1;for(int i=0;i<accountData.columns.size();++i)if(accountData.columns[i].name.compare("accountState",Qt::CaseInsensitive)==0)stateColumn=i;
 require(stateColumn>=0,"账号停封字段存在");saveRows(password,accountData,{{0,{{stateColumn,"1"}}}},temporary.path());
 auto blocked=api("/account",request("ApiUser01","wrong123"));require(blocked["code"].toInt()==-108&&blocked["des"].toString()=="您的账号已被停封！有任何问题请联系客服！","账号停封写入accountState且登录先判停封再判密码");
 accountData.rows=db.query("SELECT * FROM "+normal).rows;saveRows(password,accountData,{{0,{{stateColumn,"0"}}}},temporary.path());require(api("/account",request("ApiUser01"))["code"].toInt()==0,"解除停封后恢复登录");
 auto mongoBare=pathJoin(temporary.path(),"mongo-no-ip.json");writeBytes(mongoBare,R"json([{"normal_id":"Mongo01","pt_id":"mongo-pt1","password":"Pass123!","safecode":"Safe123!","login_ip":"192.0.2.8","create_time":"2026-01-01T00:00:00Z"}])json");
 auto barePlan=prepareMongo(password,mongoBare,[]{return true;},{{"account",apiDb}});require(barePlan.incoming["account.normal"].size()==1&&!barePlan.incoming["account.normal"][0].contains("creat_ip"),"106无IP字段结构Mongo预览正确映射目标字段");
 auto bareDir=applyMigration(password,temporary.path(),barePlan,[]{return true;},{{"account",apiDb}});owned<<readJson(pathJoin(bareDir,"operation.json")).object()["stage_database"].toString();require(api("/account",request("Mongo01"))["code"].toInt()==0,"106无IP字段结构Mongo导入后账号可正常登录");
 auto bareRestore=QString::fromUtf8(readBytes(pathJoin(bareDir,"恢复原数据.sql"))).trimmed();if(bareRestore.endsWith(';'))bareRestore.chop(1);db.query(bareRestore);require(display(db.query("SELECT COUNT(*) FROM "+normal).rows[0][0])=="1","Mongo导入回退还原原账号表");
 db.query("ALTER TABLE "+normal+" ADD creat_ip VARCHAR(45) NOT NULL DEFAULT '', ADD login_ip VARCHAR(45) NOT NULL DEFAULT ''");
 IniDoc apiConfig(apiEnv.cfig());apiConfig.set("config","RegisterLimit","1");apiConfig.save();
 require(api("/reg",request("ApiUser02"))["des"].toString()=="注册成功！祝您游戏愉快！"&&display(db.query("SELECT creat_ip FROM "+normal+" WHERE uid='ApiUser02'").rows[0][0])=="192.0.2.7","具备IP字段的账号结构记录注册来源");
 require(api("/reg",request("ApiUser03"))["des"].toString()=="注册失败！\r\n您最多只能注册1个账号"&&display(db.query("SELECT COUNT(*) FROM "+normal).rows[0][0])=="2","按IP注册限制触发时保持原数据");
 require(api("/account",request("ApiUser02"))["code"].toInt()==0&&display(db.query("SELECT login_ip FROM "+normal+" WHERE uid='ApiUser02'").rows[0][0])=="192.0.2.7","具备IP字段时更新登录来源");
 // Exercise every linked table against a separate, synthetic schema.
 auto linked="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);owned<<linked;db.query("CREATE DATABASE "+Database::ident(linked));QMap<QString,QString> mapped{{"account",linked},{"mir3",linked},{"gamedata",linked}};
 auto create=[&](QString name,QString fields,QString values){auto t=qualified(linked,name);db.query("CREATE TABLE "+t+" ("+fields+") ENGINE=MyISAM DEFAULT CHARSET=gbk");db.query("INSERT INTO "+t+" VALUES ("+values+")");};
 auto text=[](QString value){return Database::literal(gbk(value));};auto role=text("角色甲"),hero=text("英雄甲"),account=text("账号甲");
 create("normal","id BIGINT PRIMARY KEY,pt_id VARCHAR(20),uid VARCHAR(15),password VARCHAR(20),safecode VARCHAR(20),login_time DATETIME,create_time DATETIME,creat_ip VARCHAR(20)","1,'pt1',"+account+",'password','safecode','2026-01-01','2026-01-01','127.0.0.1'");
 create("user_index","Idx BIGINT PRIMARY KEY,UserId BIGINT,ChrName VARCHAR(15),PTID VARCHAR(20),LoginID VARCHAR(15),IsSelect INT","1,1001,"+role+",'pt1',"+account+",0");
 create("user_data","Idx BIGINT PRIMARY KEY,ChrName VARCHAR(15),Payload BLOB","1,"+role+",X'000102'");
 create("hero_index","Idx BIGINT PRIMARY KEY,heroId BIGINT,HeroName VARCHAR(15),MasterName VARCHAR(15)","1,2001,"+hero+","+role);
 create("hero_data","Idx BIGINT PRIMARY KEY,HeroName VARCHAR(15),Payload BLOB","1,"+hero+",X'030004'");
 create("user_storage","Idx BIGINT PRIMARY KEY,PTID VARCHAR(20),Payload BLOB","1,'pt1',X'0005'");
 create("awardcodes","AwardCode VARCHAR(31) PRIMARY KEY,OwnerChrName VARCHAR(15),OwnerPlayerID BIGINT",role+","+role+",1001");
 create("corps","ID BIGINT PRIMARY KEY,OwnerID BIGINT,ViceOwner1ID BIGINT,ViceOwner2ID BIGINT","1,1001,0,0");
 create("gild","ID BIGINT PRIMARY KEY,OwnerCorpsID BIGINT,ViceOwnerID BIGINT","1,1,0");
 create("gildmember","Idx BIGINT PRIMARY KEY,GildID BIGINT,CorpsID BIGINT","1,1,1");
 create("corpsmember","Idx BIGINT PRIMARY KEY,CorpsID BIGINT,MemberID BIGINT,MemberName VARCHAR(15)","1,1,1001,"+role);
 create("relation","Idx BIGINT PRIMARY KEY,FirstPlayerID BIGINT,FirstChrName VARCHAR(15),SecPlayerID BIGINT,SecChrName VARCHAR(15)","1,1001,"+role+",1001,"+role);
 create("yb_user_data","Idx BIGINT PRIMARY KEY,UserID BIGINT,ChrName VARCHAR(15),PTID VARCHAR(20)","1,1001,"+role+",'pt1'");
 create("ybconsume","Idx BIGINT PRIMARY KEY,PTID VARCHAR(20),Payload BLOB","1,'pt1',X'060007'");
 auto snapshot=migrationSnapshot(db,mergeTables(),mapped);validateLinks(snapshot,"multi");QJsonObject packed;
 for(auto i=snapshot.begin();i!=snapshot.end();++i){QJsonArray items;for(auto record:i->rows){QJsonObject o;for(auto c=record.begin();c!=record.end();++c)o[c.key()]=migrationValue(c.value());items.append(o);}packed[i.key()]=QJsonObject{{"columns",i->columns},{"rows",items}};}
 auto bundlePath=pathJoin(temporary.path(),"merge.json");auto bundleId=QUuid::createUuid().toString(QUuid::Id128);writeBytes(bundlePath,QJsonDocument(QJsonObject{{"format","jingliang-merge-v1"},{"mode","multi"},{"bundle_id",bundleId},{"tables",packed}}).toJson());
 auto merged=prepareMerge(password,bundlePath,"multi",[]{return true;},mapped);require(merged.incoming.size()==14&&merged.mappings.size()>=4,"完整14表合区预览与名称冲突分配");
 for(auto spec:QVector<QPair<QString,QString>>{{"account.normal","uid"},{"mir3.user_index","ChrName"},{"mir3.hero_index","HeroName"}}){const auto original=recordGet(snapshot[spec.first].rows[0],spec.second).toByteArray();require(recordGet(merged.incoming[spec.first][0],spec.second).toByteArray()==original+'a',"重名按天龙顺序追加小写字母："+spec.second);}
 require(QRegularExpression("^ptid[a-z0-9]{16}$").match(display(recordGet(merged.incoming["account.normal"][0],"pt_id"))).hasMatch(),"PTID冲突按天龙格式生成ptid加16位小写字母数字");
 auto mergedDir=applyMigration(password,temporary.path(),merged,[]{return true;},mapped);owned<<readJson(pathJoin(mergedDir,"operation.json")).object()["stage_database"].toString();auto mergedRows=migrationSnapshot(db,mergeTables(),mapped);validateLinks(mergedRows,"multi");bool doubled=true;for(auto t:mergeTables())doubled&=mergedRows[t].rows.size()==2;require(doubled,"完整14表合区写入及关联一致性");
 auto undo=[&](QString directory){auto sql=QString::fromUtf8(readBytes(pathJoin(directory,"恢复原数据.sql"))).trimmed();if(sql.endsWith(';'))sql.chop(1);db.query(sql);};undo(mergedDir);auto restored=migrationSnapshot(db,mergeTables(),mapped);validateLinks(restored,"multi");require(restored["mir3.user_data"].rows.size()==1&&recordGet(restored["mir3.user_data"].rows[0],"Payload").toByteArray()==QByteArray::fromHex("000102"),"完整合区回退保留原二进制内容");
 auto mongoPath=pathJoin(temporary.path(),"mongo-fixture.json");writeBytes(mongoPath,R"json([{"normal_id":"账号甲","pt_id":"existing-different","password":"unused","safecode":"unused","create_time":"2026-01-01T00:00:00Z"},{"normal_id":"账号丙","pt_id":"pt3","password":"password","safecode":"safecode","create_time":{"$date":"2026-01-01T00:00:00Z"}}])json");
 auto mongoPlan=prepareMongo(password,mongoPath,[]{return true;},mapped);require(mongoPlan.skipped.size()==1&&mongoPlan.incoming["account.normal"].size()==1,"Mongo预览保留已有账号并准备新增字段");auto mongoDir=applyMigration(password,temporary.path(),mongoPlan,[]{return true;},mapped);owned<<readJson(pathJoin(mongoDir,"operation.json")).object()["stage_database"].toString();require(display(db.query("SELECT COUNT(*) FROM "+qualified(linked,"normal")).rows[0][0])=="2","Mongo账号原生写入回读");undo(mongoDir);

 db.query("ALTER TABLE "+qualified(linked,"user_index")+" ADD IsDelete INT DEFAULT 0");db.query("ALTER TABLE "+qualified(linked,"awardcodes")+" ADD AwardCodeType INT DEFAULT 0, ADD ActiveParam INT DEFAULT -1");
 npcRecharge(password,temporary.path(),"角色甲",1,true,linked,linked);npcRecharge(password,temporary.path(),"角色甲",2,true,linked,linked);auto recharge=db.query("SELECT AwardCodeType,ActiveParam FROM "+qualified(linked,"awardcodes")).rows;require(recharge.size()==1&&display(recharge[0][0])=="3"&&display(recharge[0][1])=="1","NPC充值已领取重置与未领取累加回读");
 for(auto day:{QString("20260101"),QString("20260102"),QString("20260103")}){auto log=qualified(fixture,"log"+day);db.query("CREATE TABLE "+log+" (idx INT PRIMARY KEY,ItemName VARBINARY(64),ItemID INT,SelfName VARBINARY(64),Act INT,IsMonster INT,ActParam VARBINARY(64),LogTime DATETIME,Map VARBINARY(64),X INT) ENGINE=MyISAM");for(int i=0;i<106;++i)db.query("INSERT INTO "+log+" VALUES (?,?,?,?,?,?,?,?,?,?)",{i,gbk("木剑"),1,gbk(i%2?"阳振":"角色乙"),i==0?100:1,1,gbk("备注"),day.left(4)+'-'+day.mid(4,2)+'-'+day.right(2)+" 12:00:00",gbk("账号甲"),1});}
 auto first=queryGameLogs(password,QDate(2026,1,1),QDate(2026,1,2),"角色名","",0,fixture);auto second=queryGameLogs(password,QDate(2026,1,1),QDate(2026,1,2),"角色名","",200,fixture);require(first.rows.size()==200&&first.more&&second.rows.size()==12&&!second.more&&first.total==212,"日期范围全部日志分页包含Act100");auto selected=queryGameLogs(password,QDate(2026,1,1),QDate(2026,1,2),"角色名","阳振",0,fixture);require(selected.total==106,"指定角色日志过滤");auto csv=pathJoin(temporary.path(),"all.csv");auto count=exportGameLogs(password,QDate(2026,1,1),QDate(2026,1,2),"角色名","",csv,fixture);require(count==212&&readBytes(csv).count('\n')==213,"导出日期范围所有日志");for(const auto &check:gameLogEncodingFixtureChecks(password,fixture,temporary.path()))checks.append(check);auto insertChecks=migrationTriggerFixtureChecks(pathJoin(temporary.path(),"insert-triggers"),password,false);auto mergeChecks=mergeFixtureChecks(password,pathJoin(temporary.path(),"merge-real-schema"));cleanup();checks.append("隔离测试库和文件清理");return {{"ok",true},{"checks",checks},{"real_schema_merge",mergeChecks},{ "insert_trigger_merge",insertChecks}};
 }catch(const std::exception &error){auto reason=errorText(error);try{for(auto directory:QDir(pathJoin(temporary.path(),"backups")).entryInfoList({"merge-*"},QDir::Dirs|QDir::NoDotAndDotDot)){auto op=readJson(pathJoin(directory.absoluteFilePath(),"operation.json")).object();auto stage=op["stage_database"].toString();if(!stage.isEmpty()&&!owned.contains(stage))owned<<stage;}cleanup();}catch(const std::exception &e){fail(reason+"；清理失败："+errorText(e));}fail(reason);}
}
}
