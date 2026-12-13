#include "migration_triggers.h"
#include "migration_insert.h"

namespace jl {
QJsonObject migrationTriggerFixtureChecks(const QString &root,const QString &password,bool isolatedInstance){
 if(isolatedInstance){
 const auto isolated=qEnvironmentVariable("JL_ISOLATED_MYSQL_DIR");
 if(isolated.isEmpty()||readBytes(pathJoin(isolated,"../owner.txt"))!="JingLiang local MySQL trigger fixture")fail("仅允许在本任务新建的独立MySQL实例验证触发器");
 Database db(password);
 if(QDir::cleanPath(display(db.query("SELECT @@datadir").rows[0][0]).replace('\\','/')).compare(QDir::cleanPath(isolated),Qt::CaseInsensitive))fail("隔离MySQL数据目录不符");
 for(const auto &row:db.query("SHOW DATABASES").rows)if(!QStringList{"mysql","information_schema","performance_schema"}.contains(display(row[0])))fail("隔离实例存在非系统数据库");
 }
 Database db(password);
 if(!QDir().mkpath(root))fail("无法创建触发器验证目录");
 const auto fixture="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);
 QStringList owned{fixture};QJsonArray checks;
 auto require=[&](bool ok,const QString &label){if(!ok)fail("INSERT隔离验证失败："+label);checks.append(label);};
 auto cleanup=[&]{
  for(const auto &folder:QDir(pathJoin(root,"backups")).entryInfoList({"merge-*"},QDir::Dirs|QDir::NoDotAndDotDot)){
   auto stage=readJson(pathJoin(folder.absoluteFilePath(),"operation.json")).object()["stage_database"].toString();if(!stage.isEmpty()&&!owned.contains(stage))owned<<stage;
  }
  for(const auto &name:owned){if(!QRegularExpression("^jl_(cpp_fixture_[a-f0-9]{12}|merge_[0-9]{8}_[0-9]{6}_[a-f0-9]{8})$").match(name).hasMatch())fail("触发器测试清理边界错误");db.query("DROP DATABASE IF EXISTS "+Database::ident(name));}
 };
 try{
  db.query("CREATE DATABASE "+Database::ident(fixture));auto table=qualified(fixture,"normal"),audit=qualified(fixture,"audit");
  db.query("CREATE TABLE "+table+" (id BIGINT PRIMARY KEY,pt_id VARCHAR(20),uid VARCHAR(20),payload VARBINARY(64),amount INT) ENGINE=MyISAM");
  db.query("CREATE TABLE "+audit+" (id BIGINT) ENGINE=MyISAM");
  db.query("INSERT INTO "+table+" VALUES (1,'pt1','original','old',7)");
  QMap<QString,QString> mapping{{"account",fixture}};
  auto plan=[&](int id=2,int amount=3){MigrationPlan p;p.mode="mongo_accounts";p.bundleId=QUuid::createUuid().toString(QUuid::Id128);p.coverage="独立实例INSERT兼容验证";p.baseline=migrationSnapshot(db,{"account.normal"},mapping);p.incoming["account.normal"]={Record{{"id",qlonglong(id)},{"pt_id",QByteArray("pt2")},{"uid",QByteArray("incoming")},{"payload",QByteArray("new")},{"amount",qlonglong(amount)}}};return p;};
  auto create=[&](const QString &body,const QString &when="BEFORE"){db.query("CREATE TRIGGER "+qualified(fixture,"insert_rule")+' '+when+" INSERT ON "+table+" FOR EACH ROW "+body);};
  auto drop=[&]{db.query("DROP TRIGGER "+qualified(fixture,"insert_rule"));};
  auto reject=[&](const QString &body,const QString &label,const QString &when="BEFORE"){
   create(body,when);bool refused=false;try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(const std::exception &e){refused=errorText(e).contains("INSERT触发器");}
   require(refused&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+audit).rows[0][0])=="0",label);
   drop();
  };
  reject("INSERT INTO "+audit+" SELECT NEW.id UNION SELECT NEW.id+1","尚未验证的INSERT SELECT UNION拒绝","AFTER");
  reject("UPDATE "+audit+" SET id=NEW.id","不带WHERE的外部UPDATE拒绝");
  reject("DELETE FROM "+audit,"不带WHERE的外部DELETE拒绝");
  reject("SET NEW.id=NEW.id+100","主键改写拒绝");
  reject("SET NEW.pt_id='changed'","账号关联字段改写拒绝");
  db.query("CREATE INDEX amount_index ON "+table+" (amount)");reject("SET NEW.amount=9","普通索引字段改写拒绝");db.query("DROP INDEX amount_index ON "+table);
  reject("SET NEW.amount=(SELECT COUNT(*) FROM "+audit+")","子查询拒绝");
  reject("SET NEW.amount=GET_LOCK('jl_trigger_fixture',0)","带会话副作用的函数拒绝");
  reject("SET NEW.amount=1 /* ambiguous expression */ +2","SQL注释拒绝");
  // MySQL may normalize escapes in INFORMATION_SCHEMA. Exercise the parser's
  // raw escape boundary directly, without asserting a storage representation.
  MergeTrigger escaped;escaped.schema=fixture;escaped.timing="BEFORE";escaped.body="SET NEW.payload='a\\nb'";
  bool escapeRefused=false;try{validateMergeInsert(db,"normal",escaped);}catch(...){escapeRefused=true;}
  require(escapeRefused,"静态赋值检查拒绝未经解释的反斜杠字面量");
  escaped.body="SET NEW.amount=`ABS`(1)";bool routineRefused=false;
  try{validateMergeInsert(db,"normal",escaped);}catch(...){routineRefused=true;}
  require(routineRefused,"静态赋值检查拒绝用带引号函数名调用存储函数");
  db.query("SET SESSION sql_mode='STRICT_ALL_TABLES,NO_ENGINE_SUBSTITUTION'");
  create("BEGIN SET NEW.amount=IFNULL(NEW.amount,0)+2; SET NEW.payload=CONCAT(NEW.payload,'x'); END");
  db.query("CREATE TRIGGER "+qualified(fixture,"update_rule")+" BEFORE UPDATE ON "+table+" FOR EACH ROW SET NEW.amount=NEW.amount+1");
  db.query("CREATE TRIGGER "+qualified(fixture,"delete_rule")+" AFTER DELETE ON "+table+" FOR EACH ROW INSERT INTO "+audit+" VALUES (OLD.id)");
  auto folder=applyMigration(password,root,plan(),[]{return true;},mapping);auto operation=readJson(pathJoin(folder,"operation.json")).object();
  require(operation["state"]=="tables_swapped","行内INSERT触发器合区切表成功");
  auto rows=db.query("SELECT id,payload,amount FROM "+table+" ORDER BY id").rows;
  require(rows.size()==2&&display(rows[0][1])=="old"&&display(rows[0][2])=="7","复制原数据不重复触发INSERT");
  require(display(rows[1][1])=="newx"&&display(rows[1][2])=="5","仅新增数据执行INSERT规则且回读实际变更");
  require(readBytes(pathJoin(folder,"INSERT触发器调整记录.jsonl")).count('\n')==1,"调整前后数据记录可核查");
  require(display(db.query("SELECT COUNT(*) FROM "+audit).rows[0][0])=="0","暂存期间未执行UPDATE或DELETE外部副作用");
  db.query("INSERT INTO "+table+" VALUES (3,'pt3','probe','later',NULL)");
  require(display(db.query("SELECT amount FROM "+table+" WHERE id=3").rows[0][0])=="2","切表后INSERT触发器继续生效");
  db.query("UPDATE "+table+" SET amount=10 WHERE id=3");require(display(db.query("SELECT amount FROM "+table+" WHERE id=3").rows[0][0])=="11","切表后UPDATE触发器保留");
  db.query("DELETE FROM "+table+" WHERE id=3");require(display(db.query("SELECT id FROM "+audit).rows[0][0])=="3","切表后DELETE触发器保留");
  auto restore=QString::fromUtf8(readBytes(pathJoin(folder,"恢复原数据.sql"))).trimmed();restore.chop(1);db.query(restore);
  require(display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&display(db.query("SELECT amount FROM "+table).rows[0][0])=="7","恢复脚本实际回退到原表原值");
  db.query("INSERT INTO "+table+" VALUES (4,'pt4','restore','again',1)");require(display(db.query("SELECT amount FROM "+table+" WHERE id=4").rows[0][0])=="3","回退后原INSERT触发器仍生效");
  db.query("DELETE FROM "+table+" WHERE id=4");
  // MySQL 5.5 can clamp a NEW integer assignment even in a strict trigger.
  // Compare against native execution instead of assuming that it raises SQL.
  db.query("INSERT INTO "+table+" VALUES (5,'pt5','native','new',2147483647)");
  auto nativeWarnings=db.query("SHOW WARNINGS").rows;
  auto nativeLimit=db.query("SELECT amount,payload FROM "+table+" WHERE id=5").rows[0];
  db.query("DELETE FROM "+table+" WHERE id=5");
  if(nativeWarnings.isEmpty()){
  auto limitFolder=applyMigration(password,root,plan(5,2147483647),[]{return true;},mapping);
  require(db.query("SELECT amount,payload FROM "+table+" WHERE id=5").rows[0]==nativeLimit,"整数边界结果与MySQL原触发器实际执行一致");
  auto limitRestore=QString::fromUtf8(readBytes(pathJoin(limitFolder,"恢复原数据.sql"))).trimmed();limitRestore.chop(1);db.query(limitRestore);
  }else{
   bool warningRefused=false;try{applyMigration(password,root,plan(5,2147483647),[]{return true;},mapping);}catch(const std::exception &e){warningRefused=errorText(e).contains("数据库警告");}
   require(warningRefused&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&display(db.query("SELECT amount FROM "+table).rows[0][0])=="7","MySQL报告整数边界警告时拒绝切表并保留原值");
  }
  bool duplicate=false;try{applyMigration(password,root,plan(1),[]{return true;},mapping);}catch(const DatabaseStatementError &e){duplicate=e.code==1062;}catch(const std::exception &e){duplicate=errorText(e).contains("1062");}
  require(duplicate&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&display(db.query("SELECT amount FROM "+table).rows[0][0])=="7","INSERT约束失败中止且不切换原表");
  drop();db.query("DROP TRIGGER "+qualified(fixture,"update_rule"));db.query("DROP TRIGGER "+qualified(fixture,"delete_rule"));
  const auto sideDb="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);owned<<sideDb;
  db.query("CREATE DATABASE "+Database::ident(sideDb));
  auto side=qualified(sideDb,"insert_audit");
  db.query("CREATE TABLE "+side+" (id BIGINT PRIMARY KEY,payload VARBINARY(64)) ENGINE=MyISAM");
  db.query("INSERT INTO "+side+" VALUES (100,'preserve')");
  auto undo=[&](const QString &folder){auto sql=QString::fromUtf8(readBytes(pathJoin(folder,"恢复原数据.sql"))).trimmed();sql.chop(1);db.query(sql);};
  create("INSERT INTO "+side+" (id,payload) SELECT NEW.id,CONCAT(NEW.payload,'-scalar')","AFTER");
  auto scalarFolder=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(db.query("SELECT payload FROM "+side+" WHERE id=2").rows[0][0].toByteArray()=="new-scalar","无FROM的INSERT SELECT按新增行执行表达式");
  undo(scalarFolder);require(display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1","无FROM的INSERT SELECT副作用实际撤回");drop();
  auto selectSource=qualified(fixture,"select_source");
  db.query("CREATE TABLE "+selectSource+" (id BIGINT PRIMARY KEY,payload VARBINARY(64),grp INT) ENGINE=MyISAM");
  db.query("INSERT INTO "+selectSource+" VALUES (10,'source',1),(11,'untouched',1)");
  create("INSERT INTO "+side+" (id,payload) SELECT NEW.id,CONCAT(payload,'-',NEW.payload) FROM "+selectSource+" WHERE id=10","AFTER");
  auto selectFolder=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(db.query("SELECT payload FROM "+side+" WHERE id=2").rows[0][0].toByteArray()=="source-new"&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="2","INSERT SELECT跨库来源仅匹配WHERE行且原行复制不重触发");
  db.query("INSERT INTO "+table+" VALUES (3,'pt3','later','live',1)");
  require(db.query("SELECT payload FROM "+side+" WHERE id=3").rows[0][0].toByteArray()=="source-live","切表后INSERT SELECT恢复正式来源和目标表");
  undo(selectFolder);require(display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&db.query("SELECT payload FROM "+selectSource+" ORDER BY id").rows==QVector<QVector<QVariant>>{{QByteArray("source")},{QByteArray("untouched")}},"INSERT SELECT实际撤回主表及目标且来源保持原值");drop();
  create("BEGIN UPDATE "+selectSource+" SET payload=CONCAT(payload,'-stage') WHERE id=10; INSERT INTO "+side+" SELECT NEW.id,CONCAT(payload,'-',NEW.payload) FROM select_source WHERE id=10 AND id=10; END","AFTER");
  auto orderedSelect=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(db.query("SELECT payload FROM "+side+" WHERE id=2").rows[0][0].toByteArray()=="source-stage-new","INSERT SELECT读取本轮前序UPDATE暂存结果而非旧正式表");
  undo(orderedSelect);require(db.query("SELECT payload FROM "+selectSource+" WHERE id=10").rows[0][0].toByteArray()=="source"&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1","混合UPDATE与INSERT SELECT一起撤回");drop();
  create("INSERT INTO "+side+" SELECT NEW.id,payload FROM "+selectSource+" WHERE id=999","AFTER");
  auto emptySelect=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="2","INSERT SELECT来源无匹配时保留主行且不伪造外部行");undo(emptySelect);drop();
  create("INSERT INTO "+side+" SELECT NEW.id*100+id,payload FROM "+selectSource+" WHERE grp=1","AFTER");
  auto multipleSelect=applyMigration(password,root,plan(),[]{return true;},mapping);
  auto selectedRows=db.query("SELECT id,payload FROM "+side+" WHERE id>100 ORDER BY id").rows;
  require(selectedRows.size()==2&&display(selectedRows[0][0])=="210"&&selectedRows[0][1].toByteArray()=="source"&&display(selectedRows[1][0])=="211"&&selectedRows[1][1].toByteArray()=="untouched","INSERT SELECT同一等值条件命中多行均生成真实结果");
  undo(multipleSelect);require(display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1","INSERT SELECT多行增量实际撤回");drop();
  create("INSERT INTO "+side+" SELECT NEW.id+200,payload FROM "+selectSource+" WHERE id=10");
  bool selectBeforeFailure=false;try{applyMigration(password,root,plan(1),[]{return true;},mapping);}catch(...){selectBeforeFailure=true;}
  require(selectBeforeFailure&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","BEFORE INSERT SELECT完成后主键失败不污染原表");drop();
  create("BEGIN INSERT INTO "+side+" SELECT NEW.id,payload FROM "+selectSource+" WHERE id=10; INSERT INTO "+side+" SELECT 100,'duplicate'; END","AFTER");
  bool selectAfterFailure=false;try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(...){selectAfterFailure=true;}
  require(selectAfterFailure&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","AFTER INSERT SELECT后续失败不提交前序副作用");drop();
  for(const auto &body:QStringList{
   "INSERT INTO "+side+" SELECT NEW.id,payload FROM "+selectSource,
   "INSERT INTO "+side+" SELECT NEW.id,MAX(payload) FROM "+selectSource+" WHERE id=10",
   "INSERT INTO "+side+" SELECT NEW.id,payload FROM "+side+" WHERE id=100"}){
   create(body,"AFTER");bool refused=false;try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(const std::exception &e){refused=errorText(e).contains("INSERT触发器");}
   require(refused&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1","未验证的无WHERE来源、聚合或同表INSERT SELECT拒绝："+body);drop();
  }
  create("INSERT INTO "+side+" (id,payload) VALUES (NEW.id,CONCAT(NEW.payload,'-audit'))","AFTER");
  auto sideFolder=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="2"&&db.query("SELECT payload FROM "+side+" WHERE id=2").rows[0][0].toByteArray()=="new-audit","AFTER INSERT跨库写入与主表一起提交");
  require(display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="2","复制已有主表行不重复产生外部写入");
  db.query("INSERT INTO "+table+" VALUES (3,'pt3','later','live',1)");
  require(db.query("SELECT payload FROM "+side+" WHERE id=3").rows[0][0].toByteArray()=="live-audit","切表后触发器重新指向正式外部表");
  undo(sideFolder);
  require(display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT id FROM "+side).rows[0][0])=="100","真实恢复脚本同时恢复主表和跨库副作用表");
  drop();
  create("BEGIN INSERT INTO "+side+" VALUES (NEW.id,NEW.payload); SET NEW.amount=NEW.amount+2; END");
  auto beforeFolder=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(display(db.query("SELECT amount FROM "+table+" WHERE id=2").rows[0][0])=="5"&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="2","BEFORE INSERT外部写入和行内赋值同时生效");
  undo(beforeFolder);
  bool beforeFailure=false;try{applyMigration(password,root,plan(1),[]{return true;},mapping);}catch(...){beforeFailure=true;}
  require(beforeFailure&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","BEFORE副作用完成后主键失败仍不污染任何原表");
  drop();
  create("BEGIN INSERT INTO "+side+" VALUES (NEW.id,NEW.payload); INSERT INTO "+side+" VALUES (100,'duplicate'); END","AFTER");
  bool afterFailure=false;try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(...){afterFailure=true;}
  require(afterFailure&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","AFTER第二次副作用失败时第一笔写入与新增主行均不提交");
  drop();
  auto localSide=qualified(fixture,"local_audit");
  db.query("CREATE TABLE "+localSide+" (id BIGINT,payload VARBINARY(64)) ENGINE=MyISAM");
  create("BEGIN INSERT INTO local_audit VALUES (NEW.id,'local_audit'); INSERT INTO "+side+" VALUES (NEW.id,NEW.payload); END","AFTER");
  auto multiple=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(db.query("SELECT payload FROM "+localSide).rows[0][0].toByteArray()=="local_audit"&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="2","多个外部表含未限定表名正确暂存且字符串字面量不被替换");
  undo(multiple);require(db.query("SELECT * FROM "+localSide).rows.isEmpty()&&display(db.query("SELECT COUNT(*) FROM "+side).rows[0][0])=="1","多个外部表随同一恢复语句一起回退");
  drop();
  create("UPDATE "+side+" SET payload=CONCAT(payload,'-',NEW.payload) WHERE id=100 AND id=100","AFTER");
  auto updateFolder=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve-new","外部UPDATE读取和写入同一暂存表且原行复制不重复触发");
  db.query("INSERT INTO "+table+" VALUES (3,'pt3','later','live',1)");
  require(db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve-new-live","切表后外部UPDATE重新指向正式表");
  undo(updateFolder);require(db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","外部UPDATE与主表实际撤回到原值");drop();
  create("DELETE FROM "+side+" WHERE id=100","AFTER");
  auto deleteFolder=applyMigration(password,root,plan(),[]{return true;},mapping);
  require(db.query("SELECT * FROM "+side).rows.isEmpty()&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="2","外部DELETE只在暂存表执行并随主表提交");
  undo(deleteFolder);require(db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve","外部DELETE实际撤回恢复被删除行");drop();
  for(auto action:{QString("UPDATE "+side+" SET payload='changed' WHERE id=100"),QString("DELETE FROM "+side+" WHERE id=100")}){
   create(action);bool refused=false;try{applyMigration(password,root,plan(1),[]{return true;},mapping);}catch(...){refused=true;}
   require(refused&&db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","BEFORE外部修改后主键失败仍保留原主表和外部表："+action.section(' ',0,0));drop();
  }
  create("BEGIN UPDATE "+side+" SET payload='changed' WHERE id=100; INSERT INTO "+side+" VALUES (100,'duplicate'); END","AFTER");
  bool updateFailure=false;try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(...){updateFailure=true;}
  require(updateFailure&&db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve"&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","AFTER外部UPDATE之后的约束错误不提交任何原表");drop();
  create("UPDATE "+side+" SET payload='changed' WHERE id=NEW.id OR id=100");bool broadRefused=false;
  try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(const std::exception &e){broadRefused=errorText(e).contains("INSERT触发器");}
  require(broadRefused&&db.query("SELECT payload FROM "+side+" WHERE id=100").rows[0][0].toByteArray()=="preserve","尚未验证的OR条件拒绝且外部表不变");drop();
  db.query("CREATE TRIGGER "+qualified(fixture,"cascade_rule")+" BEFORE INSERT ON "+localSide+" FOR EACH ROW SET NEW.payload='cascade'");
  create("INSERT INTO local_audit VALUES (NEW.id,NEW.payload)","AFTER");bool cascadeRefused=false;
  try{applyMigration(password,root,plan(),[]{return true;},mapping);}catch(const std::exception &e){cascadeRefused=errorText(e).contains("级联触发器");}
  require(cascadeRefused&&db.query("SELECT * FROM "+localSide).rows.isEmpty()&&display(db.query("SELECT COUNT(*) FROM "+table).rows[0][0])=="1","级联外部触发器未验证时预检拒绝且原表不变");
  drop();
  cleanup();checks.append("自建数据库清理完毕");return {{"ok",true},{"checks",checks},{"scope","独立测试库；行内赋值、外部INSERT VALUES/SELECT（单来源等值AND条件）及UPDATE/DELETE；其他任意副作用仍待验证"}};
 }catch(...){cleanup();throw;}
}
}
