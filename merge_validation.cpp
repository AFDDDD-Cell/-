#include "migration.h"
#include "tianlong_merge.h"
#include "migration_triggers.h"

namespace jl {
// The schemas come from the server; all rows and writes belong to disposable DBs.
QJsonObject mergeFixtureChecks(const QString &password,const QString &directory){
 if(!QDir().mkpath(directory))fail("无法创建合区隔离测试目录");
 Database db(password);QStringList owned;QJsonArray checks;
 const auto source="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);
 const auto target="jl_cpp_fixture_"+QUuid::createUuid().toString(QUuid::Id128).left(12);
 auto mapping=[](const QString &name){return QMap<QString,QString>{{"account",name},{"mir3",name},{"gamedata",name}};};
 auto require=[&](bool ok,const QString &label){if(!ok)fail("真实结构合区测试失败："+label);checks.append(label);};
 auto cleanup=[&]{
  for(auto folder:QDir(pathJoin(directory,"backups")).entryInfoList({"merge-*"},QDir::Dirs|QDir::NoDotAndDotDot)){
   const auto stage=readJson(pathJoin(folder.absoluteFilePath(),"operation.json")).object()["stage_database"].toString();
   if(!stage.isEmpty()&&!owned.contains(stage))owned<<stage;
  }
  for(const auto &name:owned){if(!QRegularExpression("^jl_(cpp_fixture_[a-f0-9]{12}|merge_[0-9]{8}_[0-9]{6}_[a-f0-9]{8})$").match(name).hasMatch())fail("合区测试库边界无效");db.query("DROP DATABASE IF EXISTS "+Database::ident(name));}
 };
 try{
  for(auto name:{source,target}){
   db.query("CREATE DATABASE "+Database::ident(name));owned<<name;
   for(auto table:mergeTables())db.query("CREATE TABLE "+qualified(name,table.section('.',1))+" LIKE "+qualified(table.section('.',0,0),table.section('.',1)));
  }
  auto seed=[&](const QString &database,const QString &table,const Record &overrides){
   auto columns=schema(db,database,table);QStringList names,marks;QVariantList values;
   for(auto col:columns){
    names<<Database::ident(col.name);marks<<"?";QVariant value;bool supplied=false;
    for(auto it=overrides.begin();it!=overrides.end();++it)if(it.key().compare(col.name,Qt::CaseInsensitive)==0){value=it.value();supplied=true;break;}
    if(!supplied){const auto type=col.type.toLower();if(type.contains("int")||type.contains("float")||type.contains("double")||type.contains("decimal"))value=0;else if(type.contains("date")||type.contains("time"))value="2026-01-01 00:00:00";else value=QByteArray("");}
    values<<value;
   }
   db.query("INSERT INTO "+qualified(database,table)+" ("+names.join(',')+") VALUES ("+marks.join(',')+")",values);
  };
  // Identifiers cross latin1 and UTF8 columns in the hero server schema. ASCII
  // fixtures keep their bytes valid in both without changing any real schema.
  // Chinese GBK round trips remain covered by databaseFixtureChecks; these
  // schema tests do not establish mixed-charset Chinese-name compatibility.
  const auto account=gbk("V8Account"),role=gbk("V8Role"),hero=gbk("V8Hero");
  seed(source,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account},{"password",QByteArray("test")}});
  seed(source,"normal",{{"id",2},{"pt_id",QByteArray("pt2")},{"uid",gbk("V8LowAccount")}});
  seed(source,"normal",{{"id",3},{"pt_id",QByteArray("empty")},{"uid",gbk("V8Empty")}});
  for(int n=1;n<=3;++n){const auto name=n==1?role:gbk(n==2?"V8AltRole":"V8LowRole");
   seed(source,"user_index",{{"Idx",n},{"UserId",1000+n},{"PTID",QByteArray(n==3?"pt2":"pt1")},{"LoginID",n==3?gbk("V8LowAccount"):account},{"ChrName",name},{"level",n==1?40:5}});
   seed(source,"user_data",{{"Idx",n},{"ChrName",name},{"Data",QByteArray("a\0b",3)},{"ScriptData",QByteArray("s\0x",3)}});
  }
  seed(source,"hero_index",{{"Idx",1},{"heroId",2001},{"HeroName",hero},{"MasterName",role}});
  seed(source,"hero_data",{{"Idx",1},{"HeroName",hero},{"Data",QByteArray("h\0d",3)}});
  seed(source,"user_storage",{{"Idx",1},{"PTID",QByteArray("pt1")},{"Data",QByteArray("w\0s",3)}});
  seed(source,"ybconsume",{{"Idx",1},{"PTID",QByteArray("pt1")},{"YBConsume",123}});
  seed(source,"awardcodes",{{"AwardCode",role},{"OwnerPlayerID",1001},{"OwnerChrName",role}});
  seed(source,"corps",{{"ID",1},{"OwnerID",1001},{"CorpsName",gbk("V8Corps")}});
  seed(source,"gild",{{"ID",1},{"OwnerCorpsID",1},{"GildName",gbk("V8Guild")}});
  seed(source,"gildmember",{{"Idx",1},{"GildID",1},{"CorpsID",1}});
  seed(source,"corpsmember",{{"Idx",1},{"CorpsID",1},{"MemberID",1001},{"MemberName",role}});
  seed(source,"relation",{{"Idx",1},{"FirstPlayerID",1001},{"FirstChrName",role},{"SecPlayerID",1002},{"SecChrName",gbk("V8AltRole")}});
  seed(source,"yb_user_data",{{"Idx",1},{"UserID",1001},{"PTID",QByteArray("pt1")},{"ChrName",role},{"YBNum",456}});
  auto undo=[&](const QString &folder){auto sql=QString::fromUtf8(readBytes(pathJoin(folder,"恢复原数据.sql"))).trimmed();if(sql.endsWith(';'))sql.chop(1);db.query(sql);auto record=pathJoin(folder,"operation.json");auto status=readJson(record).object();status["state"]="rolled_back";writeBytes(record,QJsonDocument(status).toJson());};
  auto count=[&](const QString &table){return display(db.query("SELECT COUNT(*) FROM "+qualified(target,table)).rows[0][0]).toInt();};
  auto exported=exportMerge(password,directory,"multi",0,[]{return true;},mapping(source));
  auto plan=prepareMerge(password,exported,"multi",[]{return true;},mapping(target));
  require(plan.incoming["account.normal"].size()==2&&plan.incoming["mir3.user_index"].size()==3,"多账号导出包含全部有角色账号并过滤空账号");
  auto applied=applyMigration(password,directory,plan,[]{return true;},mapping(target));
  auto observed=migrationSnapshot(db,mergeTables(),mapping(target));validateLinks(observed,"multi");
  require(count("normal")==2&&count("user_index")==3&&recordGet(observed["mir3.user_data"].rows[0],"Data").toByteArray()==QByteArray("a\0b",3),"真实14表结构多账号导出导入与二进制保留");
  bool duplicate=false;try{applyMigration(password,directory,plan,[]{return true;},mapping(target));}catch(...){duplicate=true;}require(duplicate,"真实合区重复批次被拒绝");
  undo(applied);require(count("normal")==0&&count("user_index")==0,"真实结构合区回退恢复空目标");
  auto legacyFolder=QFileInfo(exported).absolutePath();
  auto copyLegacy=[&](const QString &from,const QString &name){auto to=pathJoin(directory,name);if(!QDir().mkpath(to))fail("无法创建SQL测试包目录");QDirIterator it(from,QDir::Files|QDir::NoDotAndDotDot,QDirIterator::Subdirectories);while(it.hasNext()){auto file=it.next();auto rel=QDir(from).relativeFilePath(file);if(rel=="merge.json"||rel.endsWith(".txt"))continue;auto dest=checkedPath(to,pathJoin(to,rel));QDir().mkpath(QFileInfo(dest).absolutePath());writeBytes(dest,readBytes(file));}return to;};
  auto legacyMulti=copyLegacy(legacyFolder,"original-format-multi");
  auto legacyPlan=prepareMerge(password,legacyMulti,"multi",[]{return true;},mapping(target));
  require(legacyPlan.incoming["account.normal"].size()==2&&legacyPlan.incoming["mir3.user_index"].size()==3,"无merge.json的天龙多账号包可直接预览");
  auto legacyApplied=applyMigration(password,directory,legacyPlan,[]{return true;},mapping(target));
  auto legacyObserved=migrationSnapshot(db,mergeTables(),mapping(target));validateLinks(legacyObserved,"multi");
  require(count("hero_data")==1&&recordGet(legacyObserved["mir3.user_data"].rows[0],"Data").toByteArray()==QByteArray("a\0b",3),"天龙目录包导入真实14表并保留角色英雄二进制");
  auto duplicateFolder=copyLegacy(legacyMulti,"same-package-other-folder");auto duplicatePlan=prepareMerge(password,duplicateFolder,"multi",[]{return true;},mapping(target));
  bool repeatedSource=false;try{applyMigration(password,directory,duplicatePlan,[]{return true;},mapping(target));}catch(const std::exception &error){repeatedSource=errorText(error).contains("合区源数据已提交");}
  require(repeatedSource&&count("normal")==2&&count("user_index")==3,"相同天龙SQL包换目录重新预览仍拒绝重复提交且不改变目标");undo(legacyApplied);
  // Execute our generated SQL in the same order as TianLong, independently of
  // the compatibility parser. Only this fixture's freshly generated files are
  // accepted; every database qualifier is redirected to the owned target DB.
  auto executeGenerated=[&](const QString &folder,const QString &file,bool resetId){auto plain=QTextCodec::codecForName("GBK")->toUnicode(tianlongMergeCrypt(readBytes(checkedPath(folder,pathJoin(folder,file),true))));for(auto line:plain.split("\r\n",Qt::SkipEmptyParts)){line.replace(QRegularExpression("\\b(into|from) (account|mir3|gamedata)\\.",QRegularExpression::CaseInsensitiveOption),"\\1 "+Database::ident(target)+".");if(line.endsWith(';'))line.chop(1);db.query(line);if(resetId)db.query("UPDATE "+qualified(target,"user_index")+" SET UserId=180001000000000+idx ORDER BY idx DESC LIMIT 1");}};
  for(auto pt:{"pt1","pt2"}){executeGenerated(legacyFolder,QString(pt)+"/uidSQL",false);executeGenerated(legacyFolder,QString(pt)+"/roleSQL",true);}executeGenerated(legacyFolder,"usql",false);
  auto direct=migrationSnapshot(db,mergeTables(),mapping(target));validateLinks(direct,"multi");
  require(count("normal")==2&&count("user_index")==3&&count("hero_index")==1&&count("relation")==1,"导出的加密SQL按天龙顺序直接执行并回读14表关联");
  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account},{"password",QByteArray("target-secret")}});
  auto singleFile=exportMerge(password,directory,"single",30,[]{return true;},mapping(source));
  auto single=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));
  require(single.incoming["account.normal"].isEmpty()&&single.incoming["mir3.user_index"].size()==2,"单账号按达标角色的PTID导出同账号角色且不导出密码");
  require(recordGet(single.incoming["mir3.user_index"][0],"UserId").toLongLong()==1001&&recordGet(single.incoming["mir3.hero_index"][0],"heroId").toLongLong()==2001,"单账号保留未冲突UserID且英雄heroId保持原值");
  auto legacySingle=copyLegacy(QFileInfo(singleFile).absolutePath(),"original-format-single");auto singleLegacyPlan=prepareMerge(password,legacySingle,"single",[]{return true;},mapping(target));
  auto singleLegacyApplied=applyMigration(password,directory,singleLegacyPlan,[]{return true;},mapping(target));
  require(count("user_index")==2&&count("normal")==1,"无merge.json的天龙单账号包实际导入");undo(singleLegacyApplied);
  auto singleApplied=applyMigration(password,directory,single,[]{return true;},mapping(target));
  auto singleObserved=migrationSnapshot(db,mergeTables(),mapping(target));validateLinks(singleObserved,"multi");
  require(count("normal")==1&&count("user_index")==2&&display(db.query("SELECT password FROM "+qualified(target,"normal")).rows[0][0])=="target-secret","单账号完整导入并保留目标账号密码");undo(singleApplied);
  seed(target,"user_storage",{{"Idx",1},{"PTID",QByteArray("pt1")},{"Data",QByteArray("different")}});
  seed(target,"ybconsume",{{"Idx",1},{"PTID",QByteArray("pt1")},{"YBConsume",789}});
  auto conflictFile=exportMerge(password,directory,"single",30,[]{return true;},mapping(source));
  auto conflictPlan=prepareMerge(password,conflictFile,"single",[]{return true;},mapping(target));
  require(conflictPlan.skipped.size()==2&&conflictPlan.conflicts.size()==2&&conflictPlan.incoming["mir3.user_storage"].isEmpty()&&conflictPlan.incoming["gamedata.ybconsume"].isEmpty(),"单账号仓库和消费冲突按天龙规则保留目标并继续预览");
  auto conflictApplied=applyMigration(password,directory,conflictPlan,[]{return true;},mapping(target));
  require(count("user_index")==2&&db.query("SELECT Data FROM "+qualified(target,"user_storage")).rows[0][0].toByteArray()==QByteArray("different")&&display(db.query("SELECT YBConsume FROM "+qualified(target,"ybconsume")).rows[0][0])=="789","冲突记录保持原值且其余角色正常合入");
  auto kept=readJson(pathJoin(conflictApplied,"源区冲突记录.json")).array();require(kept.size()==2&&kept[0].toObject()["resolution"]=="keep_target","源区冲突记录完整留存用于后续核对");undo(conflictApplied);
  require(count("user_index")==0&&count("user_storage")==1&&count("ybconsume")==1,"冲突场景回退恢复目标全部原记录");
  db.query("DELETE FROM "+qualified(target,"user_storage"));db.query("DELETE FROM "+qualified(target,"normal"));
  bool missing=false;try{prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));}catch(const std::exception&e){missing=errorText(e).contains("PTID");}require(missing,"单账号缺少共享账号时明确拒绝");
  bool mismatch=false;try{prepareMerge(password,singleFile,"multi",[]{return true;},mapping(target));}catch(...){mismatch=true;}require(mismatch,"导出包与合区模式不符时拒绝");
  bool running=false;try{exportMerge(password,directory,"multi",0,[]{return false;},mapping(source));}catch(...){running=true;}require(running,"游戏未停止时拒绝导出");
  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  seed(target,"user_index",{{"Idx",1},{"UserId",1001},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",gbk("V8Target")}});
  seed(target,"corps",{{"ID",1},{"OwnerID",1001}});seed(target,"gild",{{"ID",1},{"OwnerCorpsID",1}});
  auto idFile=exportMerge(password,directory,"single",30,[]{return true;},mapping(source));
  auto idPlan=prepareMerge(password,idFile,"single",[]{return true;},mapping(target));
  auto newCorps=recordGet(idPlan.incoming["gamedata.corps"][0],"ID").toString(),newGild=recordGet(idPlan.incoming["gamedata.gild"][0],"ID").toString();
  require(recordGet(idPlan.incoming["mir3.user_index"][0],"UserId").toLongLong()==180001000000001LL&&newCorps.startsWith("23565")&&newCorps.size()==19&&newGild.startsWith("25566")&&newGild.size()==19,"单账号UserID与战队行会冲突使用天龙候选规则");
  auto idApplied=applyMigration(password,directory,idPlan,[]{return true;},mapping(target));
  require(readJson(pathJoin(idApplied,"operation.json")).object()["state"]=="tables_swapped"&&count("corps")==2,"19位编号可写入真实表且恢复材料不丢精度");undo(idApplied);
  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  seed(target,"user_index",{{"Idx",1},{"UserId",8000},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",role}});
  for(int n=0;n<26;++n)seed(target,"user_index",{{"Idx",n+2},{"UserId",8100+n},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",role+char('a'+n)}});
  // Probe with the actual target column collation, including binary columns.
  auto nameExists=[&](const QByteArray &name){return !db.query("SELECT Idx FROM "+qualified(target,"user_index")+" WHERE ChrName=?",{name}).rows.isEmpty();};
  if(!nameExists(role+'A')){
   auto upperPlan=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));
   require(recordGet(upperPlan.incoming["mir3.user_index"][0],"ChrName").toByteArray()==role+'A',"大小写敏感目标在小写耗尽后使用大写A");
  }
  for(int n=0;n<26;++n)if(!nameExists(role+char('A'+n)))seed(target,"user_index",{{"Idx",n+28},{"UserId",8200+n},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",role+char('A'+n)}});

  auto exhausted=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));
  require(exhausted.incoming["mir3.user_index"].size()==1&&!exhausted.conflicts.isEmpty()&&exhausted.incoming["mir3.hero_index"].isEmpty()&&exhausted.incoming["gamedata.relation"].isEmpty(),"角色名候选耗尽保留失败及关联明细，其余角色继续合入");
  bool originalIdentityKept=false;
  for(const auto &entry:exhausted.conflicts){auto failure=entry.toObject();if(failure["table"]=="mir3.user_data"){
   auto original=failure["source_row"].toObject(),attempted=failure["attempted_row"].toObject();
   originalIdentityKept=migrationDecode(original["ChrName"]).toByteArray()==role&&migrationDecode(original["Idx"]).toInt()==1&&migrationDecode(attempted["ChrName"]).toByteArray().startsWith('\0');
  }}
  require(originalIdentityKept,"关联失败明细保留原角色名和编号，并单独记录映射后的尝试行");
  const auto beforeExhausted=migrationSnapshot(db,mergeTables(),mapping(target));
  auto exhaustedApplied=applyMigration(password,directory,exhausted,[]{return true;},mapping(target));
  require(count("user_index")==beforeExhausted["mir3.user_index"].rows.size()+1&&count("user_data")==1&&count("hero_index")==0&&count("corps")==0,"重名耗尽实际提交不终止其他角色，也不关联到目标同名角色");
  require(readJson(pathJoin(exhaustedApplied,"operation.json")).object()["partial"].toBool()&&migrationOutcome(exhaustedApplied).contains("未合入"),"部分合区结果明确显示失败明细及恢复路径");
  undo(exhaustedApplied);require(count("user_index")==beforeExhausted["mir3.user_index"].rows.size()&&count("user_data")==0,"极端重名部分合区仍可完整回退");

  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  seed(target,"user_index",{{"Idx",1},{"UserId",9000},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",gbk("V8Retained")}});
  auto statementPlan=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));
  // Force a real MySQL duplicate-primary-key error, not a mocked exception.
  recordSet(statementPlan.incoming["mir3.user_index"][0],"Idx",1);
  auto statementApplied=applyMigration(password,directory,statementPlan,[]{return true;},mapping(target));
  auto statementReport=readJson(pathJoin(statementApplied,"operation.json")).object();
  bool duplicateLogged=false;for(auto entry:statementReport["failures"].toArray())if(entry.toObject()["sql_error"].toInt()==1062)duplicateLogged=true;
  require(duplicateLogged&&count("user_index")==2&&count("user_data")==1&&count("hero_index")==0&&count("relation")==0,"真实SQL重复键失败后继续其余角色，级联跳过失败角色的关联数据");
  require(display(db.query("SELECT UserId FROM "+qualified(target,"user_index")+" WHERE Idx=1").rows[0][0])=="9000","插入失败不会修改目标已有角色UserID");
  undo(statementApplied);

  auto blobFailure=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));
  recordSet(blobFailure.incoming["mir3.user_data"][0],"Status",QByteArray("invalid-integer"));
  auto blobApplied=applyMigration(password,directory,blobFailure,[]{return true;},mapping(target));
  require(count("user_index")==2&&count("user_data")==1&&count("hero_index")==0,"角色数据写入失败撤回本次索引，避免发布半个角色，其他角色仍合入");
  undo(blobApplied);

  auto badSchema=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target));
  auto badRow=badSchema.incoming["mir3.user_index"][0];badRow.remove(badRow.firstKey());badSchema.incoming["mir3.user_index"][0]=badRow;
  bool schemaRejected=false;try{applyMigration(password,directory,badSchema,[]{return true;},mapping(target));}catch(const std::exception &error){schemaRejected=errorText(error).contains("字段数量");}
  require(schemaRejected&&count("user_index")==1&&count("user_data")==0,"结构或内部计划错误仍终止整次提交且正式目标不变");

  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  int accountIdx=2;
  for(char first:{'a','A'})for(int n=0;n<26;++n){auto candidate=account+char(first+n);
   if(!db.query("SELECT id FROM "+qualified(target,"normal")+" WHERE uid=?",{candidate}).rows.isEmpty())continue;
   seed(target,"normal",{{"id",accountIdx},{"pt_id",QByteArray("occupied")+QByteArray::number(accountIdx)},{"uid",candidate}});++accountIdx;
  }
  auto accountExhausted=prepareMerge(password,exported,"multi",[]{return true;},mapping(target));
  require(accountExhausted.incoming["account.normal"].size()==1&&accountExhausted.incoming["mir3.user_index"].size()==1&&!accountExhausted.conflicts.isEmpty(),"多账号uid候选耗尽仅保留该账号及关联失败明细，其他账号继续");
  auto accountApplied=applyMigration(password,directory,accountExhausted,[]{return true;},mapping(target));
  require(count("normal")==accountIdx&&count("user_index")==1&&count("user_data")==1&&count("hero_index")==0,"多账号名称耗尽实际合入其余账号，不串用目标账号");undo(accountApplied);

  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  seed(target,"user_index",{{"Idx",1},{"UserId",9000},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",gbk("V8Retained")}});
  seed(target,"hero_index",{{"Idx",1},{"heroId",9001},{"HeroName",hero},{"MasterName",gbk("V8Retained")}});
  int heroIdx=2;
  for(char first:{'a','A'})for(int n=0;n<26;++n){auto candidate=hero+char(first+n);
   if(!db.query("SELECT idx FROM "+qualified(target,"hero_index")+" WHERE HeroName=?",{candidate}).rows.isEmpty())continue;
   seed(target,"hero_index",{{"Idx",heroIdx},{"heroId",9000+heroIdx},{"HeroName",candidate},{"MasterName",gbk("V8Retained")}});++heroIdx;
  }
  for(auto mode:{QString("single"),QString("multi")}){
   auto heroExhausted=prepareMerge(password,mode=="single"?singleFile:exported,mode,[]{return true;},mapping(target));
   require(heroExhausted.incoming["mir3.hero_index"].isEmpty()&&heroExhausted.incoming["mir3.hero_data"].isEmpty()&&heroExhausted.incoming["mir3.user_index"].size()==(mode=="single"?2:3),mode+"英雄重名候选耗尽不阻止所属玩家及其他账号合入");
   auto heroApplied=applyMigration(password,directory,heroExhausted,[]{return true;},mapping(target));
   require(count("hero_index")==heroIdx-1&&count("hero_data")==0&&count("user_data")== (mode=="single"?2:3),mode+"英雄失败不关联目标同名英雄，角色数据仍完整");undo(heroApplied);
  }

  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  seed(target,"user_index",{{"Idx",1},{"UserId",180001000000002LL},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",gbk("V8Retained")}});
  auto occupiedId=prepareMerge(password,exported,"multi",[]{return true;},mapping(target));
  require(occupiedId.incoming["mir3.user_index"].size()==3&&recordGet(occupiedId.incoming["mir3.user_index"][0],"Idx").toLongLong()==3&&recordGet(occupiedId.incoming["mir3.user_index"][0],"UserId").toLongLong()==180001000000003LL,"多账号公式编号被占用时顺延Idx并保留天龙公式，不丢弃可合入角色");
  auto occupiedApplied=applyMigration(password,directory,occupiedId,[]{return true;},mapping(target));
  require(count("user_index")==4&&count("user_data")==3&&display(db.query("SELECT UserId FROM "+qualified(target,"user_index")+" WHERE Idx=1").rows[0][0])=="180001000000002","多账号编号避让实际写入成功且目标旧编号不变");undo(occupiedApplied);
  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  seed(target,"normal",{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",account}});
  seed(target,"normal",{{"id",2},{"pt_id",QByteArray("ptid")+QByteArray(16,'a')},{"uid",QByteArray("occupied-random")}});
  int randomCalls=0;
  auto fixed=[&](int){++randomCalls;return 0;};
  auto ptidExhausted=prepareMerge(password,exported,"multi",[]{return true;},mapping(target),fixed);
  require(randomCalls==160&&ptidExhausted.incoming["account.normal"].size()==1&&ptidExhausted.incoming["mir3.user_index"].size()==1,"固定已占用随机候选走完PTID十次重试，失败账号不影响其余账号");
  auto ptidApplied=applyMigration(password,directory,ptidExhausted,[]{return true;},mapping(target));
  require(count("normal")==3&&count("user_index")==1&&count("user_data")==1,"PTID随机耗尽实际提交剩余账号且可回退");undo(ptidApplied);
  seed(target,"user_index",{{"Idx",1},{"UserId",9000},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",gbk("V8Retained")}});
  const QVector<qlonglong> occupiedCorps{1LL,2356500000000000000LL,2456500000000000000LL,2LL};
  const QVector<qlonglong> occupiedGilds{1LL,2556600000000000000LL,2656600000000000000LL,2356600000000000000LL};
  for(int n=0;n<occupiedCorps.size();++n){
   if(n)seed(target,"user_index",{{"Idx",n+1},{"UserId",9000+n},{"PTID",QByteArray("pt1")},{"LoginID",account},{"ChrName",gbk("V8Owner")+QByteArray::number(n)}});
   seed(target,"corps",{{"ID",occupiedCorps[n]},{"OwnerID",9000+n},{"CorpsName",gbk("V8TCorps")+QByteArray::number(n)}});
   seed(target,"gild",{{"ID",occupiedGilds[n]},{"OwnerCorpsID",occupiedCorps[n]},{"GildName",gbk("V8TGuild")+QByteArray::number(n)}});
  }
  randomCalls=0;
  auto groupExhausted=prepareMerge(password,singleFile,"single",[]{return true;},mapping(target),fixed);
  require(randomCalls==8400&&groupExhausted.incoming["gamedata.corps"].isEmpty()&&groupExhausted.incoming["gamedata.gild"].isEmpty()&&groupExhausted.incoming["mir3.user_index"].size()==2,"单账号战队行会各走完100次加200次候选，失败不阻止角色合入");
  auto groupApplied=applyMigration(password,directory,groupExhausted,[]{return true;},mapping(target));
  require(count("corps")==4&&count("gild")==4&&count("user_data")==2&&count("corpsmember")==0&&count("gildmember")==0,"组织编号耗尽保留目标组织，跳过关联成员并完整合入角色");undo(groupApplied);
  db.query("DELETE FROM "+qualified(target,"normal")+" WHERE id=2");
  randomCalls=0;
  auto multiGroup=prepareMerge(password,exported,"multi",[]{return true;},mapping(target),fixed);
  require(randomCalls==296&&multiGroup.incoming["mir3.user_index"].size()==3&&multiGroup.incoming["gamedata.corps"].isEmpty()&&multiGroup.incoming["gamedata.gild"].isEmpty(),"多账号战队行会各十次随机候选耗尽，账号角色仍完整准备");
  auto multiGroupApplied=applyMigration(password,directory,multiGroup,[]{return true;},mapping(target));
  require(count("user_data")==3&&count("corps")==4&&count("gild")==4,"多账号组织编号耗尽实际合入角色并可回退");undo(multiGroupApplied);
  for(auto t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  QString triggerValue="-999999";for(const auto &column:schema(db,target,"yb_user_data"))if(column.name.compare("YBNum",Qt::CaseInsensitive)==0&&column.type.contains("unsigned",Qt::CaseInsensitive))triggerValue="999999";
  db.query("CREATE TRIGGER "+qualified(target,"v8_update_rule")+" BEFORE UPDATE ON "+qualified(target,"yb_user_data")+" FOR EACH ROW SET NEW.YBNum="+triggerValue);
  db.query("SET character_set_client=utf8,collation_connection=utf8_general_ci");
  db.queryBytes(("CREATE TRIGGER "+qualified(target,"v8_utf8_rule")+" BEFORE UPDATE ON "+qualified(target,"user_data")+" FOR EACH ROW SET NEW.ScriptData=CONCAT(NEW.ScriptData,'验收')").toUtf8());
  db.query("SET character_set_client=latin1,collation_connection=latin1_swedish_ci");
  auto triggerPlan=prepareMerge(password,exported,"multi",[]{return true;},mapping(target));
  auto triggerApplied=applyMigration(password,directory,triggerPlan,[]{return true;},mapping(target));
  require(count("normal")==2&&count("user_index")==3,"带原服UPDATE触发器的多账号合区正常提交");
  db.query("UPDATE "+qualified(target,"yb_user_data")+" SET YBNum=123");
  require(display(db.query("SELECT YBNum FROM "+qualified(target,"yb_user_data")).rows[0][0])==triggerValue,"合区后原服元宝触发器实际执行");
  auto beforeBlob=db.query("SELECT ScriptData FROM "+qualified(target,"user_data")+" WHERE Idx=1").rows[0][0].toByteArray();
  db.query("UPDATE "+qualified(target,"user_data")+" SET Status=Status WHERE Idx=1");
  require(db.query("SELECT ScriptData FROM "+qualified(target,"user_data")+" WHERE Idx=1").rows[0][0].toByteArray()==beforeBlob+QString("验收").toUtf8(),"触发器原始UTF8正文和连接排序规则保留");
  undo(triggerApplied);
  require(count("normal")==0&&mergeTriggers(db,target,"yb_user_data")[0].name=="v8_update_rule"&&mergeTriggers(db,target,"user_data")[0].name=="v8_utf8_rule","真实撤回同时恢复原表与原触发器名称");
  seed(target,"yb_user_data",{{"Idx",1},{"UserID",7000},{"PTID",QByteArray("pt-trigger")},{"ChrName",gbk("V8Trigger")},{"YBNum",1}});
  db.query("UPDATE "+qualified(target,"yb_user_data")+" SET YBNum=9");
  require(display(db.query("SELECT YBNum FROM "+qualified(target,"yb_user_data")).rows[0][0])==triggerValue,"撤回后的原服触发器仍可实际执行");
  db.query("DROP TRIGGER "+qualified(target,"v8_update_rule"));db.query("DROP TRIGGER "+qualified(target,"v8_utf8_rule"));
  for(const auto &t:mergeTables())db.query("DELETE FROM "+qualified(target,t.section('.',1)));
  // Seed through MySQL's charset conversion, independently of the product
  // encoder. Keep latin1 and binary columns as the game's GBK byte containers.
  QMap<QByteArray,QByteArray> chinese{{account,gbk("验收账号")},{role,gbk("验收角色")},{hero,gbk("验收英雄")},{gbk("V8AltRole"),gbk("同号小号")},{gbk("V8LowRole"),gbk("低级角色")},{gbk("V8LowAccount"),gbk("低级账号")},{gbk("V8Empty"),gbk("空账号")},{gbk("V8Corps"),gbk("验收战队")},{gbk("V8Guild"),gbk("验收行会")}};
  for(const auto &t:mergeTables()){
   auto name=t.section('.',1);
   for(const auto &col:db.query("SHOW FULL COLUMNS FROM "+qualified(source,name)).rows){
    auto type=display(col[1]).toLower();if(!type.contains("char")&&!type.contains("text")&&!type.contains("binary"))continue;
    auto charset=col[2].isNull()?QString("binary"):display(col[2]).section('_',0,0);
    auto replacement=QString("?");if(charset!="latin1"&&charset!="binary")replacement="CONVERT(_gbk ? USING "+Database::ident(charset)+")";
    for(auto it=chinese.cbegin();it!=chinese.cend();++it)db.query("UPDATE "+qualified(source,name)+" SET "+Database::ident(display(col[0]))+'='+replacement+" WHERE "+Database::ident(display(col[0]))+"=?",{it.value(),it.key()});
   }
  }
  auto chinesePackage=exportMerge(password,directory,"multi",0,[]{return true;},mapping(source));
  auto chinesePlan=prepareMerge(password,chinesePackage,"multi",[]{return true;},mapping(target));
  require(recordGet(chinesePlan.incoming["mir3.user_index"][0],"ChrName").toByteArray()==gbk("验收角色")&&recordGet(chinesePlan.incoming["mir3.hero_index"][0],"MasterName").toByteArray()==gbk("验收角色"),"混合UTF8和latin1字段的中文角色英雄关联正确预览");
  auto verifyChinese=[&]{
   auto observed=migrationSnapshot(db,mergeTables(),mapping(target));validateLinks(observed,"multi");
   require(count("normal")==2&&count("user_index")==3&&count("hero_data")==1,"中文账号角色英雄与14表关联全部实际合入");
   require(recordGet(observed["mir3.user_index"].rows[0],"ChrName").toByteArray()==gbk("验收角色")&&recordGet(observed["mir3.hero_index"].rows[0],"HeroName").toByteArray()==gbk("验收英雄")&&recordGet(observed["account.normal"].rows[0],"uid").toByteArray()==gbk("验收账号"),"中文姓名回读完整且无乱码或空值");
   require(recordGet(observed["mir3.user_data"].rows[0],"Data").toByteArray()==QByteArray("a\0b",3)&&recordGet(observed["mir3.hero_data"].rows[0],"Data").toByteArray()==QByteArray("h\0d",3),"跨编码转换不改变人物英雄二进制数据");
  };
  auto chineseApplied=applyMigration(password,directory,chinesePlan,[]{return true;},mapping(target));verifyChinese();
  auto utf8Name=db.query("SELECT HEX(CONVERT(ChrName USING utf8)) FROM "+qualified(target,"user_index")+" ORDER BY idx LIMIT 1").rows[0][0].toByteArray();
  require(utf8Name==QString("验收角色").toUtf8().toHex().toUpper(),"直接MySQL字符集转换确认数据库存储的中文姓名正确");
  auto conflictChinese=prepareMerge(password,chinesePackage,"multi",[]{return true;},mapping(target));
  require(recordGet(conflictChinese.incoming["mir3.user_index"][0],"ChrName").toByteArray()==gbk("验收角色a")&&recordGet(conflictChinese.incoming["mir3.hero_index"][0],"MasterName").toByteArray()==gbk("验收角色a"),"UTF8目标中文重名按a后缀分配并同步英雄主人");
  undo(chineseApplied);require(count("normal")==0&&count("user_index")==0,"中文合区真实撤回恢复原目标");
  auto chineseLegacy=copyLegacy(QFileInfo(chinesePackage).absolutePath(),"chinese-original-format-multi");
  auto chineseLegacyPlan=prepareMerge(password,chineseLegacy,"multi",[]{return true;},mapping(target));
  auto chineseLegacyApplied=applyMigration(password,directory,chineseLegacyPlan,[]{return true;},mapping(target));verifyChinese();undo(chineseLegacyApplied);
  for(const auto &t:mergeTables())for(const auto &col:db.query("SHOW FULL COLUMNS FROM "+qualified(target,t.section('.',1))).rows){
   if(col[2].isNull()||!display(col[2]).startsWith("utf8"))continue;
   auto sql="ALTER TABLE "+qualified(target,t.section('.',1))+" MODIFY "+Database::ident(display(col[0]))+' '+display(col[1])+" CHARACTER SET gbk COLLATE gbk_bin "+(display(col[3])=="YES"?"NULL":"NOT NULL");db.query(sql);
  }
  auto gbkPlan=prepareMerge(password,chinesePackage,"multi",[]{return true;},mapping(target));auto gbkApplied=applyMigration(password,directory,gbkPlan,[]{return true;},mapping(target));verifyChinese();
  require(db.query("SELECT HEX(ChrName) FROM "+qualified(target,"user_index")+" ORDER BY idx LIMIT 1").rows[0][0].toByteArray()==gbk("验收角色").toHex().toUpper(),"UTF8源到GBK目标实际存储字节正确");
  undo(gbkApplied);
  cleanup();checks.append("真实结构合区测试库清理");return {{"ok",true},{"checks",checks},{"identifier_fixture","ASCII and Chinese across UTF8, GBK, latin1 and binary columns"},{"trigger_value",triggerValue}};
 }catch(const std::exception &e){auto reason=errorText(e);try{cleanup();}catch(const std::exception &c){fail(reason+"；测试库清理失败："+errorText(c));}fail(reason);}
}
}
