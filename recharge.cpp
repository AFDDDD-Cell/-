#include "maintenance.h"
#include "role_database.h"
#include "log_encoding.h"
namespace jl {
QString npcRecharge(const QString &password,const QString &root,const QString &name,int amount,bool write,const QString &gameDatabase,const QString &roleDatabase){
 if(name.trimmed().isEmpty()||amount<1||amount>99999999)fail("充值角色或数量无效");Database db(password);auto table=qualified(gameDatabase,"awardcodes");
 auto roleTable=qualified(roleDatabase,"user_index");
 auto awardCodec=logColumnCodecs(db,table).value("awardcode");
 auto roleCodec=write?logColumnCodecs(db,roleTable).value("chrname"):QByteArray();
 QVariantList params;auto condition=encodedTextEquals("AwardCode",name,awardCodec,params);
 db.query("LOCK TABLES "+table+" WRITE"+(write?","+roleTable+" READ":QString()));QString folder;bool submitted=false;QJsonObject record;
 auto save=[&]{if(!folder.isEmpty())writeBytes(pathJoin(folder,"operation.json"),QJsonDocument(record).toJson());};
 try{
  QVariant roleName;
  if(write){QVariantList roleParams;auto roleCondition=encodedTextEquals("ChrName",name,roleCodec,roleParams);auto roles=db.query("SELECT ChrName FROM "+roleTable+" WHERE "+roleCondition+" AND COALESCE(IsDelete,0)=0",roleParams).rows;if(roles.size()!=1)fail("角色不存在或不唯一");roleName=roles[0][0];}
  auto before=db.query("SELECT * FROM "+table+" WHERE "+condition,params);if(before.rows.size()>1)fail("充值记录不唯一");
  int countColumn=before.columns.indexOf("AwardCodeType"),stateColumn=before.columns.indexOf("ActiveParam");if(countColumn<0||stateColumn<0)fail("充值字段结构不兼容");
  if(!write){db.query("UNLOCK TABLES");return before.rows.isEmpty()?QString("没有兑奖记录"):QString("数量：%1，状态：%2").arg(display(before.rows[0][countColumn]),display(before.rows[0][stateColumn]));}
  const int nameColumn=before.columns.indexOf("AwardCode");if(nameColumn<0)fail("充值字段结构不兼容");
  const auto storedName=before.rows.isEmpty()?linkedRoleName(db,name,roleName,roleCodec,awardCodec):before.rows[0][nameColumn].toByteArray();
  qint64 expected=amount;int state=1;if(!before.rows.isEmpty()){state=display(before.rows[0][stateColumn]).toInt();if(state!=-1)expected+=display(before.rows[0][countColumn]).toLongLong();else state=1;}if(expected>2147483647LL||expected<1)fail("充值累计数量超出支持范围");
  folder=uniqueDirectory(pathJoin(root,"backups"),"recharge-");QJsonArray rows;for(auto row:before.rows){QJsonArray values;for(auto value:row)values.append(packValue(value));rows.append(values);}record={{"role",name},{"amount",amount},{"expected",double(expected)},{"state","prepared"},{"columns",QJsonArray::fromStringList(before.columns)},{"before",rows}};save();
  QString recovery="-- 停止游戏后核对领取状态，再执行本脚本。已领取的元宝不会被此脚本回收。\nLOCK TABLES "+table+" WRITE;\nDELETE FROM "+table+" WHERE CAST(AwardCode AS BINARY)="+Database::literal(storedName)+";\n";
  if(!before.rows.isEmpty()){QStringList fields,values;auto columns=schema(db,gameDatabase,"awardcodes");for(auto c:before.columns)fields<<Database::ident(c);for(int i=0;i<before.rows[0].size();++i){auto value=before.rows[0][i];auto type=columns[i].type.toLower();if(!value.isNull()&&type.contains("int"))values<<Database::literal(columnValue(columns[i],display(value)));else values<<Database::literal(value);}recovery+="INSERT INTO "+table+" ("+fields.join(',')+") VALUES ("+values.join(',')+");\n";}recovery+="UNLOCK TABLES;\n";writeBytes(pathJoin(folder,"恢复充值记录.sql"),recovery.toUtf8());
  record["state"]="submitted";save();submitted=true;
  if(before.rows.isEmpty())db.query("INSERT INTO "+table+" (AwardCode,AwardCodeType,ActiveParam) VALUES (?,?,1)",{storedName,expected});
  else db.query("UPDATE "+table+" SET AwardCodeType=?,ActiveParam=? WHERE CAST(AwardCode AS BINARY)=?",{expected,state,storedName});
  auto after=db.query("SELECT AwardCodeType,ActiveParam FROM "+table+" WHERE CAST(AwardCode AS BINARY)=?",{storedName}).rows;
  if(after.size()!=1||display(after[0][0]).toLongLong()!=expected||display(after[0][1]).toInt()!=state)fail("充值写入回读不一致");
  record["state"]="verified";save();db.query("UNLOCK TABLES");return "充值写入并回读完成，请到充值NPC领取；恢复材料："+folder;
 }catch(const std::exception &e){auto reason=errorText(e);record["state"]=submitted?"outcome_unknown":"failed_before_write";record["error"]=reason;try{save();}catch(...){}try{db.query("UNLOCK TABLES");}catch(...){}if(submitted)fail(reason+"；写入结果需核实，勿重复充值。恢复记录："+folder);throw;}
}
}
