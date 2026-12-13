#include "migration.h"
#include "tianlong_merge.h"
#include "migration_triggers.h"
#include "migration_encoding.h"
#include <algorithm>
#include <cmath>
namespace jl {
namespace {
const QString coverage="迁移账号、角色、英雄、仓库、兑奖码、战队、行会、关系、元宝及消费表；邮件、摆摊、寄售、新版guild库、日志和全局变量不包含在内。合区包不能替代完整数据库备份。";
QString tableName(const QString &name,const QMap<QString,QString>&map={}){auto parts=name.split('.');if(parts.size()!=2)fail("表名无效");return qualified(map.value(parts[0],parts[0]),parts[1]);}
QByteArray key(const QVariant &v){if(v.isNull())return {};return v.type()==QVariant::ByteArray?v.toByteArray():v.toString().toUtf8();}
QString rowField(const Record&r,const QString&name){QString result;for(auto i=r.begin();i!=r.end();++i)if(i.key().compare(name,Qt::CaseInsensitive)==0){if(!result.isEmpty())fail("重复字段："+name);result=i.key();}if(result.isEmpty())fail("缺少字段："+name);return result;}
QMap<QByteArray,Record> uniqueRows(const QVector<Record>&rows,const QString&field){QMap<QByteArray,Record> result;for(auto r:rows){auto k=key(recordGet(r,field));if(k.isEmpty()||result.contains(k))fail("存在空值或重复值："+field);result[k]=r;}return result;}
QSet<QByteArray> keys(const QMap<QByteArray,Record>&m){QSet<QByteArray>s;for(auto i=m.begin();i!=m.end();++i)s.insert(i.key());return s;}
QSet<QByteArray> values(const QVector<Record>&rows,const QString&field){QSet<QByteArray> out;for(auto r:rows)out.insert(key(recordGet(r,field)));return out;}
void need(const QVariant&value,const QSet<QByteArray>&set,const QString &label,bool zero=false){auto k=key(value);if(zero&&(k.isEmpty()||k=="0"))return;if(!set.contains(k))fail(label+"引用了包外数据，请降低导出等级或修复关联");}
QVariant typed(const QVariant&v,const QString&type){if(v.isNull())return {};auto t=type.toLower();if(t.contains("int")){bool ok;auto n=QString::fromLatin1(key(v)).toLongLong(&ok);if(!ok)fail("整数字段超出范围");return n;}if(t.contains("decimal")||t.contains("float")||t.contains("double")||t.contains("date")||t=="time"||t=="timestamp")return QString::fromLatin1(key(v));return v.type()==QVariant::ByteArray?v:QVariant(gbk(v.toString()));}
QJsonObject rowJson(const Record&r){QJsonObject out;for(auto i=r.begin();i!=r.end();++i)out[i.key()]=migrationValue(i.value());return out;}
QVector<QByteArray> normalized(const MigrationTable&t){QVector<QByteArray> out;for(auto row:t.rows){for(auto col:t.columns){auto c=col.toObject();row[c["name"].toString()]=typed(row.value(c["name"].toString()),c["type"].toString());}out<<QJsonDocument(rowJson(row)).toJson(QJsonDocument::Compact);}std::sort(out.begin(),out.end());return out;}
bool equalTable(const MigrationTable&a,const MigrationTable&b){return a.columns==b.columns&&normalized(a)==normalized(b);}
QStringList locks(const QStringList &tables,const QMap<QString,QString>&map={}){QStringList out;for(auto t:tables)out<<tableName(t,map)+" READ";return out;}
struct Unlock {Database &db;~Unlock(){try{db.query("UNLOCK TABLES");}catch(...){}}};
QJsonObject tablesJson(const MigrationTables&t){QJsonObject out;for(auto i=t.begin();i!=t.end();++i){QJsonArray rows;for(auto r:i->rows)rows.append(rowJson(r));out[i.key()]=QJsonObject{{"columns",i->columns},{"rows",rows}};}return out;}
MigrationTables unpackTables(const QJsonObject&o){MigrationTables out;for(auto i=o.begin();i!=o.end();++i){tableName(i.key());auto d=i.value().toObject();if(d.keys()!=QStringList{"columns","rows"}||!d["columns"].isArray()||!d["rows"].isArray())fail("合区表结构无效");MigrationTable t;t.columns=d["columns"].toArray();QSet<QString> names,lower;for(auto v:t.columns){auto c=v.toObject();auto n=c["name"].toString();Database::ident(n);if(c.keys()!=QStringList{"name","type"}||!c["type"].isString()||lower.contains(n.toLower()))fail("合区字段定义无效");names.insert(n);lower.insert(n.toLower());}if(names.isEmpty()||d["rows"].toArray().size()>100000)fail("合区表字段为空或行数超限");for(auto v:d["rows"].toArray()){if(!v.isObject())fail("合区行格式错误");auto object=v.toObject();QSet<QString> actual;Record r;for(auto it=object.begin();it!=object.end();++it){actual.insert(it.key());r[it.key()]=migrationDecode(it.value());}if(actual!=names)fail("合区数据字段不完整");t.rows<<r;}out[i.key()]=t;}return out;}

// Dependency checks use only rows known to exist, never a failed source row.
// This prevents a rejected role from attaching its data to an unrelated target.
class DependencyIndex {
 QMap<QString,QHash<QByteArray,int>> entries;
 QStringList fields(const QString &table)const{
  if(table=="account.normal")return {"pt_id"};
  if(table=="mir3.user_index")return {"ChrName","Idx","UserId"};
  if(table=="mir3.hero_index")return {"HeroName","Idx"};
  if(table=="gamedata.corps"||table=="gamedata.gild")return {"ID"};
  return {};
 }
public:
 explicit DependencyIndex(const MigrationTables &tables){for(auto it=tables.begin();it!=tables.end();++it)for(const auto &row:it->rows)add(it.key(),row);}
 void add(const QString &table,const Record &row){for(const auto &field:fields(table))++entries[table+'.'+field][key(recordGet(row,field))];}
 void remove(const QString &table,const Record &row){for(const auto &field:fields(table)){auto &values=entries[table+'.'+field];auto value=key(recordGet(row,field));if(--values[value]<=0)values.remove(value);}}
 bool contains(const QString &table,const QString &field,const QVariant &value)const{
  auto it=entries.constFind(table+'.'+field);return it!=entries.cend()&&it->contains(key(value));
 }
};
QString dependencyFailure(const QString &table,const Record &row,const DependencyIndex &available){
 auto ref=[&](const QString &field,const QString &target,const QString &column,bool optional=false){
  auto value=recordGet(row,field);auto bytes=key(value);
  if(optional&&(value.isNull()||bytes.isEmpty()||bytes=="0"))return QString();
  if(!value.isNull()&&available.contains(target,column,value))return QString();
  return field+" 关联记录未成功合入";
 };
 QVector<QString> errors;
 if(table=="mir3.user_index")errors<<ref("PTID","account.normal","pt_id");
 else if(table=="mir3.user_data")errors<<ref("ChrName","mir3.user_index","ChrName")<<ref("Idx","mir3.user_index","Idx");
 else if(table=="mir3.hero_index")errors<<ref("MasterName","mir3.user_index","ChrName");
 else if(table=="mir3.hero_data")errors<<ref("HeroName","mir3.hero_index","HeroName")<<ref("Idx","mir3.hero_index","Idx");
 else if(table=="mir3.user_storage"||table=="gamedata.ybconsume")errors<<ref("PTID","account.normal","pt_id");
 else if(table=="gamedata.awardcodes")errors<<ref("OwnerChrName","mir3.user_index","ChrName")<<ref("OwnerPlayerID","mir3.user_index","UserId");
 else if(table=="gamedata.corps")for(auto f:{"OwnerID","ViceOwner1ID","ViceOwner2ID"})errors<<ref(f,"mir3.user_index","UserId",QString(f)!="OwnerID");
 else if(table=="gamedata.gild")errors<<ref("OwnerCorpsID","gamedata.corps","ID")<<ref("ViceOwnerID","gamedata.corps","ID",true);
 else if(table=="gamedata.gildmember")errors<<ref("GildID","gamedata.gild","ID")<<ref("CorpsID","gamedata.corps","ID");
 else if(table=="gamedata.corpsmember")errors<<ref("CorpsID","gamedata.corps","ID")<<ref("MemberID","mir3.user_index","UserId")<<ref("MemberName","mir3.user_index","ChrName");
 else if(table=="gamedata.relation")for(auto p:{QString("First"),QString("Sec")})errors<<ref(p+"ChrName","mir3.user_index","ChrName")<<ref(p+"PlayerID","mir3.user_index","UserId");
 else if(table=="gamedata.yb_user_data")errors<<ref("PTID","account.normal","pt_id")<<ref("ChrName","mir3.user_index","ChrName")<<ref("UserID","mir3.user_index","UserId");
 for(const auto &error:errors)if(!error.isEmpty())return error;
 return {};
}
void retainFailure(MigrationPlan &plan,const QString &table,const Record &row,const QString &reason,const Record &attempted={}){
 plan.skipped<<table+"："+reason;
 QJsonObject failure{{"table",table},{"source_row",rowJson(row)},{"reason",reason},{"resolution","not_imported"}};
 if(!attempted.isEmpty())failure["attempted_row"]=rowJson(attempted);
 plan.conflicts.append(failure);
}
QVariant mapped(const QMap<QByteArray,QVariant> &mapping,const QVariant &value){
 return mapping.value(key(value),QByteArray("\0unresolved",11));
}
bool rowError(int code){
 // Only deterministic row/data errors may continue. Connection, permission,
 // disk, table corruption and schema errors abort before any table swap.
 return QSet<int>{1048,1062,1169,1216,1217,1242,1264,1265,1292,1364,1366,1406,1451,1452}.contains(code);
}
QJsonArray failureSummary(const QJsonArray &failures){
 QJsonArray result;int n=0;for(auto value:failures){auto entry=value.toObject();entry.remove("source_row");entry.remove("attempted_row");entry["record_index"]=n++;result.append(entry);}return result;
}
struct Occupied {
 Database&db;QMap<QString,QString> collations;QMap<QString,QString> databases;QMap<QString,MigrationEncoding> encodings;
 explicit Occupied(Database&d,const QStringList &tables,const QMap<QString,QString>&map={}):db(d),databases(map){for(auto t:tables){auto parts=t.split('.');encodings[t]=MigrationEncoding(db,map.value(parts[0],parts[0]),parts[1]);for(auto r:db.query("SHOW FULL COLUMNS FROM "+tableName(t,map)).rows)if(!r[2].isNull())collations[t+'.'+display(r[0]).toLower()]=display(r[2]);}}
 bool reserved(const QString&t,const QString&c,const QVariant&v,const QVector<QVariant>&used){if(used.isEmpty())return false;auto coll=collations.value(t+'.'+c.toLower());if(coll.isEmpty()){for(const auto &item:used)if(key(item)==key(v))return true;return false;}Database::ident(coll);auto charset=coll.section('_',0,0);Database::ident(charset);for(int i=0;i<used.size();i+=1000){QVariantList args{encodings[t].write(c,v)};QStringList marks;for(int n=i;n<qMin(i+1000,used.size());++n){args<<encodings[t].write(c,used[n]);marks<<"?";}auto rows=db.query("SELECT CAST(? AS CHAR CHARACTER SET "+charset+") COLLATE "+coll+" IN ("+marks.join(',')+")",args).rows;if(key(rows[0][0])=="1")return true;}return false;}
 bool operator()(const QString&t,const QString&c,const QVariant&v,const QVector<QVariant>&used={}){return !db.query("SELECT 1 FROM "+tableName(t,databases)+" WHERE "+Database::ident(c)+"=? LIMIT 1",{encodings[t].write(c,v)}).rows.isEmpty()||reserved(t,c,v,used);}
};
}
QVariant recordGet(const Record&r,const QString&f){return r.value(rowField(r,f));}
void recordSet(Record&r,const QString&f,const QVariant&v){r[rowField(r,f)]=v;}
QJsonObject MigrationPlan::counts()const{QJsonObject out;for(auto i=incoming.begin();i!=incoming.end();++i)out[i.key()]=i->size();return out;}
QStringList mergeTables(){return {"account.normal","mir3.user_index","mir3.user_data","mir3.hero_index","mir3.hero_data","mir3.user_storage","gamedata.awardcodes","gamedata.corps","gamedata.gild","gamedata.gildmember","gamedata.corpsmember","gamedata.relation","gamedata.yb_user_data","gamedata.ybconsume"};}
QJsonValue migrationValue(const QVariant&v){if(v.isNull())return QJsonValue::Null;if(v.type()==QVariant::ByteArray)return QJsonObject{{"bytes",QString::fromLatin1(v.toByteArray().toBase64())}};if(v.type()==QVariant::LongLong||v.type()==QVariant::Int){auto n=v.toLongLong();if(n>9007199254740991LL||n< -9007199254740991LL)return QJsonObject{{"integer",QString::number(n)}};return double(n);}return v.toString();}
QVariant migrationDecode(const QJsonValue&v){if(v.isNull())return {};if(v.isString())return v.toString();if(v.isDouble()){double n=v.toDouble();if(!qIsFinite(n)||n!=std::floor(n)||qAbs(n)>9007199254740991.0)fail("合区数值无效");return qlonglong(n);}if(v.isObject()){auto o=v.toObject();if(o.size()!=1)fail("合区字段包装无效");if(o["integer"].isString()){bool ok=false;auto value=o["integer"].toString();auto n=value.toLongLong(&ok);if(!ok||QString::number(n)!=value)fail("合区64位整数无效");return n;}if(o["bytes"].isString()){auto b=o["bytes"].toString().toLatin1();auto decoded=QByteArray::fromBase64(b,QByteArray::AbortOnBase64DecodingErrors);if(decoded.toBase64()!=b)fail("合区二进制编码无效");return decoded;}for(auto n:{"date","decimal"})if(o[n].isString())return o[n].toString();}fail("合区字段类型不支持");}
// QJsonDocument accepts duplicate object keys; inspect the token stream first.
QJsonDocument strictJson(const QByteArray&data){int pos=0;std::function<void(int)> value;auto skip=[&]{while(pos<data.size()&&QByteArray(" \t\r\n").contains(data[pos]))++pos;};auto string=[&]()->QString{skip();if(pos>=data.size()||data[pos]!='"')fail("JSON字符串无效");int start=pos++;bool escape=false;while(pos<data.size()){char c=data[pos++];if(escape){escape=false;continue;}if(c=='\\'){escape=true;continue;}if(c=='"'){QJsonParseError e;auto doc=QJsonDocument::fromJson("["+data.mid(start,pos-start)+"]",&e);if(e.error!=QJsonParseError::NoError)fail("JSON字符串编码无效");return doc.array()[0].toString();}}fail("JSON字符串未结束");};value=[&](int depth){if(depth>64)fail("JSON嵌套过深");skip();if(pos>=data.size())fail("JSON缺少值");char c=data[pos];if(c=='{'){++pos;QSet<QString> fields;skip();if(pos<data.size()&&data[pos]=='}'){++pos;return;}while(true){auto k=string();if(fields.contains(k))fail("JSON包含重复字段："+k);fields.insert(k);skip();if(pos>=data.size()||data[pos++]!=':')fail("JSON缺少冒号");value(depth+1);skip();if(pos>=data.size())fail("JSON对象未结束");c=data[pos++];if(c=='}')return;if(c!=',')fail("JSON对象分隔无效");}}if(c=='['){++pos;skip();if(pos<data.size()&&data[pos]==']'){++pos;return;}while(true){value(depth+1);skip();if(pos>=data.size())fail("JSON数组未结束");c=data[pos++];if(c==']')return;if(c!=',')fail("JSON数组分隔无效");}}if(c=='"'){string();return;}int start=pos;while(pos<data.size()&&!QByteArray(",]} \t\r\n").contains(data[pos]))++pos;if(start==pos)fail("JSON值无效");};value(0);skip();if(pos!=data.size())fail("JSON末尾存在额外数据");QJsonParseError e;auto doc=QJsonDocument::fromJson(data,&e);if(e.error!=QJsonParseError::NoError)fail("JSON解析失败："+e.errorString());return doc;}
MigrationTables migrationSnapshot(Database&db,const QStringList&tables,const QMap<QString,QString>&map){MigrationTables out;qint64 size=0;for(auto name:tables){auto p=name.split('.');auto cols=schema(db,map.value(p[0],p[0]),p[1]);MigrationTable t;MigrationEncoding encoding;if(mergeTables().contains(name))encoding=MigrationEncoding(db,map.value(p[0],p[0]),p[1]);for(auto c:cols)t.columns.append(QJsonObject{{"name",c.name},{"type",c.type}});auto r=db.query("SELECT * FROM "+tableName(name,map)+" LIMIT 100001");if(r.rows.size()>100000)fail(name+"超过100000行");for(auto values:r.rows){Record row;for(int i=0;i<cols.size();++i){row[cols[i].name]=typed(values[i],cols[i].type);size+=key(values[i]).size()+16;}if(size>128*1024*1024)fail("迁移数据超过128MiB");t.rows<<encoding.read(row);}out[name]=t;}return out;}
void validateLinks(const MigrationTables&t,const QString&mode){if(mode!="single"&&mode!="multi")fail("合区模式无效");auto rows=[&](const QString&n){if(!t.contains(n))fail("缺少合区表："+n);return t[n].rows;};for(auto name:mergeTables())uniqueRows(rows(name),name=="account.normal"?"id":name=="gamedata.awardcodes"?"AwardCode":QStringList{"gamedata.corps","gamedata.gild"}.contains(name)?"ID":"Idx");auto roles=uniqueRows(rows("mir3.user_index"),"ChrName"),ids=uniqueRows(rows("mir3.user_index"),"UserId"),data=uniqueRows(rows("mir3.user_data"),"ChrName");auto ptids=values(rows("mir3.user_index"),"PTID");if(mode=="multi"){auto accounts=uniqueRows(rows("account.normal"),"pt_id");uniqueRows(rows("account.normal"),"uid");if(keys(accounts)!=ptids)fail("账号与角色PTID集合不一致");}else if(!rows("account.normal").isEmpty())fail("单账号模式不得携带账号密码");if(keys(data)!=keys(roles))fail("角色索引和数据集合不一致");for(auto i=roles.begin();i!=roles.end();++i)if(key(recordGet(data[i.key()],"Idx"))!=key(recordGet(i.value(),"Idx")))fail("角色数据索引不一致");auto heroes=uniqueRows(rows("mir3.hero_index"),"HeroName"),hd=uniqueRows(rows("mir3.hero_data"),"HeroName");if(keys(heroes)!=keys(hd))fail("英雄索引和数据集合不一致");for(auto i=heroes.begin();i!=heroes.end();++i){need(recordGet(i.value(),"MasterName"),keys(roles),"英雄主人");if(key(recordGet(hd[i.key()],"Idx"))!=key(recordGet(i.value(),"Idx")))fail("英雄数据索引不一致");}auto corps=keys(uniqueRows(rows("gamedata.corps"),"ID")),gilds=keys(uniqueRows(rows("gamedata.gild"),"ID"));for(auto name:{"mir3.user_storage","gamedata.ybconsume"})for(auto r:rows(name))need(recordGet(r,"PTID"),ptids,"仓库/消费账号");for(auto r:rows("gamedata.corps")){need(recordGet(r,"OwnerID"),keys(ids),"战队队长");for(auto f:{"ViceOwner1ID","ViceOwner2ID"})need(recordGet(r,f),keys(ids),"战队副队长",true);}for(auto r:rows("gamedata.gild")){need(recordGet(r,"OwnerCorpsID"),corps,"行会战队");need(recordGet(r,"ViceOwnerID"),corps,"行会副战队",true);}for(auto r:rows("gamedata.gildmember")){need(recordGet(r,"GildID"),gilds,"行会成员");need(recordGet(r,"CorpsID"),corps,"行会战队");}for(auto r:rows("gamedata.corpsmember")){need(recordGet(r,"CorpsID"),corps,"战队成员");auto n=recordGet(r,"MemberName");need(n,keys(roles),"战队角色");if(key(recordGet(r,"MemberID"))!=key(recordGet(roles[key(n)],"UserId")))fail("战队成员名和ID不一致");}for(auto pair:QVector<QPair<QString,QString>>{{"gamedata.awardcodes","Owner"},{"gamedata.relation","First"},{"gamedata.relation","Sec"}})for(auto r:rows(pair.first)){auto n=recordGet(r,pair.second+"ChrName");need(n,keys(roles),pair.first);if(key(recordGet(r,pair.second+"PlayerID"))!=key(recordGet(roles[key(n)],"UserId")))fail("角色关联ID不一致");}for(auto r:rows("gamedata.yb_user_data")){auto n=recordGet(r,"ChrName");need(n,keys(roles),"元宝记录");for(auto f:{"UserID","PTID"})if(key(recordGet(r,f))!=key(recordGet(roles[key(n)],f)))fail("元宝记录与角色索引不一致");}}

QString exportMerge(const QString&password,const QString&directory,const QString&mode,int minimumLevel,const std::function<bool()>&stopped,const QMap<QString,QString>&databases){
 if(!stopped())fail("请先停止游戏和中央服务");
 if(minimumLevel<0||minimumLevel>65535)fail("等级范围无效");
 checkedPath(directory,directory,true);if(!QFileInfo(directory).isDir())fail("导出目录不存在");Database db(password);db.query("LOCK TABLES "+locks(mergeTables(),databases).join(','));Unlock unlock{db};if(!stopped())fail("服务已启动，导出中止");auto all=migrationSnapshot(db,mergeTables(),databases);auto accounts=uniqueRows(all["account.normal"].rows,"pt_id");QSet<QByteArray> ptids;for(auto row:all["mir3.user_index"].rows)if(mode=="multi"||recordGet(row,"level").toInt()>=minimumLevel)ptids.insert(key(recordGet(row,"PTID")));for(auto pt:ptids)if(!accounts.contains(pt))fail("角色关联账号不存在");MigrationTables selected=all;for(auto i=selected.begin();i!=selected.end();++i)i->rows.clear();for(auto row:all["mir3.user_index"].rows)if(ptids.contains(key(recordGet(row,"PTID"))))selected["mir3.user_index"].rows<<row;auto names=values(selected["mir3.user_index"].rows,"ChrName"),ids=values(selected["mir3.user_index"].rows,"UserId");if(names.isEmpty())fail("没有符合条件的角色");for(auto row:all["mir3.hero_index"].rows)if(names.contains(key(recordGet(row,"MasterName"))))selected["mir3.hero_index"].rows<<row;auto heroes=values(selected["mir3.hero_index"].rows,"HeroName");for(auto row:all["gamedata.corps"].rows)if(ids.contains(key(recordGet(row,"OwnerID"))))selected["gamedata.corps"].rows<<row;auto corps=values(selected["gamedata.corps"].rows,"ID");for(auto row:all["gamedata.gild"].rows)if(corps.contains(key(recordGet(row,"OwnerCorpsID"))))selected["gamedata.gild"].rows<<row;auto gilds=values(selected["gamedata.gild"].rows,"ID");struct Filter{QString table,field;QSet<QByteArray> accepted;};for(auto filter:QVector<Filter>{{"account.normal","pt_id",mode=="multi"?ptids:QSet<QByteArray>()},{"mir3.user_data","ChrName",names},{"mir3.hero_data","HeroName",heroes},{"mir3.user_storage","PTID",ptids},{"gamedata.ybconsume","PTID",ptids},{"gamedata.awardcodes","OwnerChrName",names},{"gamedata.gildmember","GildID",gilds},{"gamedata.corpsmember","MemberName",names},{"gamedata.relation","FirstChrName",names},{"gamedata.yb_user_data","ChrName",names}})for(auto row:all[filter.table].rows)if(filter.accepted.contains(key(recordGet(row,filter.field))))selected[filter.table].rows<<row;normalizeTianlongBlobs(selected);validateLinks(selected,mode);if(!stopped())fail("服务已启动，导出中止");auto id=QUuid::createUuid().toString(QUuid::Id128);QJsonObject result{{"format","jingliang-merge-v1"},{"mode",mode},{"minimum_level",minimumLevel},{"created_at",QDateTime::currentDateTime().toString(Qt::ISODate)},{"bundle_id",id},{"coverage",coverage},{"tables",tablesJson(selected)}};auto bytes=QJsonDocument(result).toJson(QJsonDocument::Compact);if(bytes.size()>128*1024*1024)fail("合区包超过128MiB");auto folder=uniqueDirectory(directory,"合区-"+mode+'-');auto path=pathJoin(folder,"merge.json");writeBytes(path,bytes);auto check=unpackTables(strictJson(readBytes(path)).object()["tables"].toObject());for(auto i=selected.begin();i!=selected.end();++i)if(!equalTable(i.value(),check[i.key()]))fail("导出回读不一致，保留文件检查");writeTianlongMerge(folder,mode,selected);writeBytes(pathJoin(folder,"合区范围说明.txt"),coverage.toUtf8());return path;
}
MigrationPlan prepareMerge(const QString&password,const QString&path,const QString&mode,const std::function<bool()>&stopped,const QMap<QString,QString>&databases,const std::function<int(int)>&random){
 auto choose=[&](int bound){int value=random?random(bound):QRandomGenerator::global()->bounded(bound);if(value<0||value>=bound)fail("合区随机候选生成器越界");return value;};
 if(!stopped())fail("请先停止游戏和中央服务");
 auto file=QFileInfo(path).isDir()?pathJoin(path,"merge.json"):path;QJsonObject bundle;MigrationTables legacy;
 if(!QFileInfo::exists(file)&&QFileInfo(path).isDir()){Database schemaDb(password);MigrationTables definitions;for(auto t:mergeTables()){auto parts=t.split('.');MigrationTable table;for(auto c:schema(schemaDb,databases.value(parts[0],parts[0]),parts[1]))table.columns.append(QJsonObject{{"name",c.name},{"type",c.type}});definitions[t]=table;}legacy=readTianlongMerge(path,mode,definitions);bundle=QJsonObject{{"format","jingliang-merge-v1"},{"mode",mode},{"bundle_id",QUuid::createUuid().toString(QUuid::Id128)}};}
 else{checkedPath(QFileInfo(file).absolutePath(),file,true);if(QFileInfo(file).size()>128*1024*1024)fail("合区包超过128MiB");bundle=strictJson(readBytes(file)).object();}if(bundle["format"]!="jingliang-merge-v1"||bundle["mode"]!=mode||!QRegularExpression("^[0-9a-f]{32}$").match(bundle["bundle_id"].toString()).hasMatch())fail("合区包格式或模式不符");auto source=legacy.isEmpty()?unpackTables(bundle["tables"].toObject()):legacy;normalizeTianlongBlobs(source);auto expected=mergeTables();auto sorted=expected;sorted.sort();if(source.keys()!=sorted)fail("合区表清单不完整");validateLinks(source,mode);Database db(password);db.query("LOCK TABLES "+locks(expected,databases).join(','));Unlock unlock{db};MigrationPlan plan;plan.bundleId=bundle["bundle_id"].toString();plan.mode=mode;plan.coverage=coverage;plan.source=source;plan.baseline=migrationSnapshot(db,expected,databases);Occupied occupied(db,expected,databases);for(auto t:expected){if(source[t].columns!=plan.baseline[t].columns)fail(t+"字段结构不同");plan.incoming[t]={};}QMap<QString,QVector<QVariant>> reserved;
 auto next=[&](const QString&t,const QString&c)->qlonglong{qlonglong n=0;for(auto r:plan.baseline[t].rows+plan.incoming[t])n=qMax(n,recordGet(r,c).toLongLong());if(n>=9007199254740991LL)fail("自增编号超限");return n+1;};
 auto allocate=[&](const QString&t,const QString&c,const QVariant&old,int limit,const QString&label)->QVariant{
  if(old.type()!=QVariant::ByteArray||old.toByteArray().isEmpty()||old.toByteArray().contains('\0'))fail(label+"不符合GBK字段格式");
  const auto bytes=old.toByteArray();const auto original=QTextCodec::codecForName("GBK")->toUnicode(bytes);if(gbk(original)!=bytes||original.size()>limit)fail(label+"不是有效GBK或超出字段长度");
  auto &used=reserved[t+'.'+c];QVector<QVariant> sourceNames;for(const auto &row:source[t].rows)sourceNames<<recordGet(row,c);
  auto claim=[&](const QByteArray &candidate){if(occupied(t,c,candidate,used)||(candidate!=bytes&&occupied.reserved(t,c,candidate,sourceNames)))return false;used<<candidate;if(candidate!=bytes)plan.mappings.append(QJsonObject{{"field",label},{"old",original},{"new",QTextCodec::codecForName("GBK")->toUnicode(candidate)}});return true;};
  if(claim(bytes))return bytes;
  if(label=="PTID"){
   const QByteArray alphabet="abcdefghijklmnopqrstuvwxyz0123456789";
   for(int n=0;n<10;++n){QByteArray candidate="ptid";for(int k=0;k<16;++k)candidate+=alphabet[choose(alphabet.size())];if(claim(candidate))return candidate;}
   return QVariant();
  }
  auto base=original;
  if(bytes.size()>=10){if(label=="账号"){while(gbk(base).size()>9)base.chop(1);}else base=base.left(9);}
  while(base.size()+1>limit)base.chop(1);
  for(char first:{'a','A'})for(int n=0;n<26;++n){auto candidate=gbk(base)+char(first+n);if(claim(candidate))return candidate;}
  return QVariant();
 };
 QMap<QString,QVector<Record>> sourceRows;
 auto append=[&](const QString &table,const Record &changed,const Record &original){plan.incoming[table]<<changed;sourceRows[table]<<original;};
 QMap<QByteArray,QVariant> accounts,logins,names,ids,indices,heroNames,heroIndices,corpsIds,gildIds;
 if(mode=="multi")for(auto row:source["account.normal"].rows){auto n=row;auto pt=allocate("account.normal","pt_id",recordGet(row,"pt_id"),20,"PTID"),uid=allocate("account.normal","uid",recordGet(row,"uid"),15,"账号");if(pt.isNull()||uid.isNull()){retainFailure(plan,"account.normal",row,pt.isNull()?"PTID候选耗尽":"账号名称候选耗尽");continue;}accounts[key(recordGet(row,"pt_id"))]=pt;logins[key(recordGet(row,"pt_id"))]=uid;recordSet(n,"id",next("account.normal","id"));recordSet(n,"pt_id",pt);recordSet(n,"uid",uid);append("account.normal",n,row);}else{auto existing=uniqueRows(plan.baseline["account.normal"].rows,"pt_id");for(auto row:source["mir3.user_index"].rows){auto pt=key(recordGet(row,"PTID"));if(!existing.contains(pt))fail("单账号模式要求目标已包含源PTID");accounts[pt]=pt;logins[pt]=recordGet(existing[pt],"uid");}}
 QSet<qlonglong> usedIds;for(auto row:plan.baseline["mir3.user_index"].rows)usedIds.insert(recordGet(row,"UserId").toLongLong());for(auto row:source["mir3.user_index"].rows){auto n=row;auto name=allocate("mir3.user_index","ChrName",recordGet(row,"ChrName"),15,"角色名");if(name.isNull()||!accounts.contains(key(recordGet(row,"PTID")))){retainFailure(plan,"mir3.user_index",row,name.isNull()?"角色名候选耗尽":"所属账号未成功分配");continue;}auto idx=next("mir3.user_index","idx"),uid=mode=="single"?recordGet(row,"UserId").toLongLong():180001000000000LL+idx;
 if(mode=="multi")while(usedIds.contains(uid)){if(idx>=9007199254740991LL)fail("自增编号超限");uid=180001000000000LL+(++idx);}
 if(mode=="single"&&usedIds.contains(uid)){QSet<qlonglong> blocked=usedIds;for(auto sourceRow:source["mir3.user_index"].rows)blocked.insert(recordGet(sourceRow,"UserId").toLongLong());uid=0;for(qlonglong base:{180001000000000LL,190001000000000LL}){for(int n=1;n<=1000000;++n)if(!blocked.contains(base+n)){uid=base+n;break;}if(uid)break;}if(!uid){retainFailure(plan,"mir3.user_index",row,"UserId候选耗尽");continue;}}else if(usedIds.contains(uid)){retainFailure(plan,"mir3.user_index",row,"天龙多账号UserID候选被占用");continue;}usedIds.insert(uid);names[key(recordGet(row,"ChrName"))]=name;ids[key(recordGet(row,"UserId"))]=uid;indices[key(recordGet(row,"ChrName"))]=idx;recordSet(n,"idx",idx);recordSet(n,"UserId",uid);recordSet(n,"ChrName",name);recordSet(n,"PTID",mapped(accounts,recordGet(row,"PTID")));recordSet(n,"LoginID",mapped(logins,recordGet(row,"PTID")));append("mir3.user_index",n,row);}
 for(auto row:source["mir3.user_data"].rows){const auto original=row;auto old=key(recordGet(row,"ChrName"));recordSet(row,"Idx",mapped(indices,old));recordSet(row,"ChrName",mapped(names,old));append("mir3.user_data",row,original);}usedIds.clear();for(auto row:plan.baseline["mir3.hero_index"].rows)usedIds.insert(recordGet(row,"heroId").toLongLong());for(auto row:source["mir3.hero_index"].rows){const auto original=row;auto old=key(recordGet(row,"HeroName"));auto name=allocate("mir3.hero_index","HeroName",recordGet(row,"HeroName"),15,"英雄名");if(name.isNull()||!names.contains(key(recordGet(row,"MasterName")))){retainFailure(plan,"mir3.hero_index",row,name.isNull()?"英雄名候选耗尽":"所属角色未成功分配");continue;}auto idx=next("mir3.hero_index","idx"),id=recordGet(row,"heroId").toLongLong();usedIds.insert(id);heroNames[old]=name;heroIndices[old]=idx;recordSet(row,"idx",idx);recordSet(row,"heroId",id);recordSet(row,"HeroName",name);recordSet(row,"MasterName",mapped(names,recordGet(row,"MasterName")));append("mir3.hero_index",row,original);}for(auto row:source["mir3.hero_data"].rows){const auto original=row;auto old=key(recordGet(row,"HeroName"));recordSet(row,"Idx",mapped(heroIndices,old));recordSet(row,"HeroName",mapped(heroNames,old));append("mir3.hero_data",row,original);}
 for(auto t:{"mir3.user_storage","gamedata.ybconsume"}){QSet<QByteArray> seen;for(auto row:source[t].rows){const auto original=row;if(!accounts.contains(key(recordGet(row,"PTID")))){retainFailure(plan,t,row,"所属账号未成功分配");continue;}auto pt=mapped(accounts,recordGet(row,"PTID"));if(seen.contains(key(pt)))fail(QString(t)+"源包包含重复PTID");seen.insert(key(pt));
 if(occupied(t,"PTID",pt)){
  
  // TianLong uses INSERT for these unique-PTID tables, logs a duplicate-key
  // failure and continues. Preserve the target row and retain the source row.
  plan.skipped<<QString(t)+"：PTID="+display(pt)+" 已存在，保留目标记录";
  plan.conflicts.append(QJsonObject{{"table",QString(t)},{"ptid",migrationValue(pt)},{"source_row",rowJson(row)},{"resolution","keep_target"}});
  continue;
 }
 recordSet(row,"Idx",next(t,"Idx"));recordSet(row,"PTID",pt);append(t,row,original);}}
 for(auto t:{"gamedata.corps","gamedata.gild"})for(auto row:source[t].rows){const auto original=row;bool corps=QString(t).endsWith(".corps");auto id=recordGet(row,"ID").toLongLong();QSet<qlonglong> blocked;for(auto r:plan.baseline[t].rows+plan.incoming[t])blocked.insert(recordGet(r,"ID").toLongLong());if(blocked.contains(id)){for(auto r:source[t].rows)blocked.insert(recordGet(r,"ID").toLongLong());QStringList prefixes=mode=="single"?(corps?QStringList{"23565","24565"}:QStringList{"25566","26566"}):(corps?QStringList{"23565"}:QStringList{"23566"});id=0;for(int phase=0;phase<prefixes.size();++phase){int attempts=mode=="multi"?10:phase==0?100:200;for(int n=0;n<attempts;++n){auto candidate=prefixes[phase];for(int digit=0;digit<14;++digit)candidate+=QChar('0'+choose(10));auto value=candidate.toLongLong();if(!blocked.contains(value)){id=value;break;}}if(id)break;}if(!id){retainFailure(plan,t,row,corps?"战队ID候选耗尽":"行会ID候选耗尽");continue;}plan.mappings.append(QJsonObject{{"field",corps?"战队ID":"行会ID"},{"old",QString::number(recordGet(row,"ID").toLongLong())},{"new",QString::number(id)}});}(corps?corpsIds:gildIds)[key(recordGet(row,"ID"))]=id;recordSet(row,"ID",id);for(auto f:corps?QStringList{"OwnerID","ViceOwner1ID","ViceOwner2ID"}:QStringList{"OwnerCorpsID","ViceOwnerID"}){auto old=key(recordGet(row,f));if(!old.isEmpty()&&old!="0")recordSet(row,f,mapped(corps?ids:corpsIds,old));}append(t,row,original);}
 for(auto row:source["gamedata.gildmember"].rows){const auto original=row;recordSet(row,"Idx",next("gamedata.gildmember","Idx"));recordSet(row,"GildID",mapped(gildIds,recordGet(row,"GildID")));recordSet(row,"CorpsID",mapped(corpsIds,recordGet(row,"CorpsID")));append("gamedata.gildmember",row,original);}
 for(auto row:source["gamedata.corpsmember"].rows){const auto original=row;recordSet(row,"Idx",next("gamedata.corpsmember","Idx"));recordSet(row,"CorpsID",mapped(corpsIds,recordGet(row,"CorpsID")));recordSet(row,"MemberID",mapped(ids,recordGet(row,"MemberID")));recordSet(row,"MemberName",mapped(names,recordGet(row,"MemberName")));append("gamedata.corpsmember",row,original);}
 for(auto row:source["gamedata.relation"].rows){const auto original=row;recordSet(row,"Idx",next("gamedata.relation","Idx"));for(auto prefix:{QString("First"),QString("Sec")}){recordSet(row,prefix+"PlayerID",mapped(ids,recordGet(row,prefix+"PlayerID")));recordSet(row,prefix+"ChrName",mapped(names,recordGet(row,prefix+"ChrName")));}append("gamedata.relation",row,original);}
 for(auto row:source["gamedata.yb_user_data"].rows){const auto original=row;recordSet(row,"Idx",next("gamedata.yb_user_data","Idx"));recordSet(row,"UserID",mapped(ids,recordGet(row,"UserID")));recordSet(row,"ChrName",mapped(names,recordGet(row,"ChrName")));recordSet(row,"PTID",mapped(accounts,recordGet(row,"PTID")));append("gamedata.yb_user_data",row,original);}
 for(auto row:source["gamedata.awardcodes"].rows){const auto original=row;auto old=key(recordGet(row,"OwnerChrName"));auto name=mapped(names,old);recordSet(row,"AwardCode",name);recordSet(row,"OwnerPlayerID",mapped(ids,recordGet(row,"OwnerPlayerID")));recordSet(row,"OwnerChrName",name);append("gamedata.awardcodes",row,original);}
 DependencyIndex available(plan.baseline);
 for(auto table:mergeTables()){
  QVector<Record> kept;
  for(int i=0;i<plan.incoming[table].size();++i){
   const auto &row=plan.incoming[table][i];
   const auto error=dependencyFailure(table,row,available);
   if(!error.isEmpty()){retainFailure(plan,table,sourceRows[table][i],error,row);continue;}
   kept<<row;available.add(table,row);
  }
  plan.incoming[table]=kept;
 }
 if(!stopped())fail("服务已启动，合区预览中止");
 return plan;
}
QString migrationOutcome(const QString &folder){
 auto report=readJson(pathJoin(folder,"operation.json")).object();
 if(report["state"]!="tables_swapped")return "合区结果尚未确认，请查看："+folder;
 const auto failures=report["failures"].toArray();
 return (failures.isEmpty()?QString("合区完成"):QString("合区完成，%1 条未合入或保留目标记录；请查看源区冲突记录.json").arg(failures.size()))+"，恢复材料："+folder;
}

QString applyMigration(const QString&password,const QString&root,const MigrationPlan&plan,const std::function<bool()>&stopped,const QMap<QString,QString>&map){
 if(!stopped())fail("请先停止游戏和中央服务");
 QStringList targets=plan.baseline.keys();auto all=mergeTables();all.sort();if(targets!=all&&targets!=QStringList{"account.normal"})fail("迁移表集合不支持");if(plan.incoming.keys()!=targets||!QRegularExpression("^[0-9a-f]{32}$").match(plan.bundleId).hasMatch())fail("迁移计划不完整");auto backups=checkedPath(root,pathJoin(root,"backups"));for(auto dir:QDir(backups).entryInfoList({"merge-*"},QDir::Dirs|QDir::NoDotAndDotDot)){auto file=checkedPath(root,pathJoin(dir.absoluteFilePath(),"operation.json"));if(!QFileInfo::exists(file))continue;auto old=readJson(file).object();if(!QStringList{"tables_swapped","swap_submitted","outcome_unknown"}.contains(old["state"].toString()))continue;
  if(old["bundle_id"]==plan.bundleId)fail("此迁移批次已提交或结果未知，不能重复导入："+file);
  const auto snapshot=checkedPath(root,pathJoin(dir.absoluteFilePath(),"source-package.json"));
  if(!plan.source.isEmpty()&&old["mode"]==plan.mode&&QFileInfo::exists(snapshot)){
   if(QFileInfo(snapshot).size()>128*1024*1024)fail("已提交合区源记录超过大小限制");
   const auto saved=unpackTables(strictJson(readBytes(snapshot)).object());bool same=saved.keys()==plan.source.keys();
   if(same)for(auto it=saved.cbegin();it!=saved.cend();++it)if(!equalTable(it.value(),plan.source[it.key()])){same=false;break;}
   if(same)fail("此合区源数据已提交或结果未知，不能重复导入："+file);
  }}
 auto folder=uniqueDirectory(backups,"merge-");auto stage="jl_merge_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")+'_'+QUuid::createUuid().toString(QUuid::Id128).left(8);auto record=pathJoin(folder,"operation.json");QJsonObject report{{"bundle_id",plan.bundleId},{"mode",plan.mode},{"coverage",plan.coverage},{"counts",plan.counts()},{"mappings",plan.mappings},{"skipped",QJsonArray::fromStringList(plan.skipped)},{"failures",failureSummary(plan.conflicts)},{"partial",!plan.conflicts.isEmpty()},{"stage_database",stage},{"tables",QJsonArray::fromStringList(targets)},{"state","preparing"}};auto save=[&]{writeBytes(record,QJsonDocument(report).toJson());};save();
 QMap<QString,QVector<MergeTrigger>> triggers;QMap<int,QString> localStages;
 QStringList sideTables;MigrationTables sideBaseline,sideExpected;
 try{
 if(!plan.source.isEmpty()){auto bytes=QJsonDocument(tablesJson(plan.source)).toJson(QJsonDocument::Compact);if(bytes.size()>128*1024*1024)fail("合区源记录超过128MiB");writeBytes(pathJoin(folder,"source-package.json"),bytes);}
 if(!plan.conflicts.isEmpty())writeBytes(pathJoin(folder,"源区冲突记录.json"),QJsonDocument(plan.conflicts).toJson());
 if(!plan.mappings.isEmpty())writeBytes(pathJoin(folder,"重复数据.txt"),QJsonDocument(plan.mappings).toJson());
 {Database inspect(password);for(int i=0;i<targets.size();++i){auto p=targets[i].split('.');auto schemaName=map.value(p[0],p[0]);auto found=mergeTriggers(inspect,schemaName,p[1]);if(!found.isEmpty()){triggers[targets[i]]=found;localStages[i]=schemaName;}}}
 for(const auto &list:triggers)for(const auto &trigger:list)for(const auto &side:trigger.insertTargets){
  auto name=side.schema+'.'+side.table;
  for(const auto &target:targets)if(tableName(target,map).compare(qualified(side.schema,side.table),Qt::CaseInsensitive)==0)fail("INSERT触发器写入其他合区主表，尚未验证");
  if(!sideTables.contains(name))sideTables<<name;
 }
 sideTables.sort();report["insert_side_tables"]=QJsonArray::fromStringList(sideTables);
 QJsonObject triggerRecord;for(auto it=triggers.cbegin();it!=triggers.cend();++it)triggerRecord[it.key()]=mergeTriggerRecord(it.value());report["triggers"]=triggerRecord;save();
 }catch(const std::exception &error){
  report["state"]="preparation_failed";report["error"]=errorText(error);save();throw;
 }
 auto stageSchema=[&](int i){return localStages.value(i,stage);};
 auto stageTable=[&](QString prefix,int i){return (localStages.contains(i)?stage+'_':QString())+prefix+QString::number(i).rightJustified(2,'0');};
 QStringList swaps,restore,lockNames=locks(targets,map);auto staged=[&](QString prefix,int i){return qualified(stageSchema(i),stageTable(prefix,i));};for(int i=0;i<targets.size();++i){auto current=tableName(targets[i],map);swaps<<current+" TO "+staged("old_",i)<<staged("new_",i)+" TO "+current;restore<<current+" TO "+staged("after_",i)<<staged("old_",i)+" TO "+current;lockNames<<staged("new_",i)+" WRITE";}
 auto sideStaged=[&](QString prefix,int i){return qualified(stage,prefix+"side_"+QString::number(i));};QMap<QString,QString> redirects;
 for(int i=0;i<sideTables.size();++i){auto current=tableName(sideTables[i]);swaps<<current+" TO "+sideStaged("old_",i)<<sideStaged("new_",i)+" TO "+current;restore<<current+" TO "+sideStaged("after_",i)<<sideStaged("old_",i)+" TO "+current;lockNames<<current+" READ"<<sideStaged("new_",i)+" WRITE";redirects[current]=sideStaged("new_",i);}
 writeBytes(pathJoin(folder,"恢复原数据.sql"),("RENAME TABLE "+restore.join(",\n")+";\n").toUtf8());writeBytes(pathJoin(folder,"恢复说明.txt"),QString("停止游戏和中央服务，确认operation.json为tables_swapped后才能执行恢复脚本。outcome_unknown需人工核实，不能重复迁移。原表和暂存表保留；INSERT外部表包含在同一恢复语句内。\n").toUtf8());bool submitted=false;
 try{Database db(password);if(key(db.query("SELECT GET_LOCK('JingLiangMerge',0)").rows[0][0])!="1")fail("已有迁移任务");for(auto t:targets){auto p=t.split('.');auto schemaName=map.value(p[0],p[0]);auto rows=db.query("SELECT ENGINE,TABLE_TYPE FROM information_schema.TABLES WHERE TABLE_SCHEMA=? AND TABLE_NAME=?",{schemaName,p[1]}).rows;if(rows.size()!=1||display(rows[0][0]).compare("MyISAM",Qt::CaseInsensitive)||display(rows[0][1])!="BASE TABLE")fail(t+"不是已验证的MyISAM普通表");if(mergeTriggerRecord(mergeTriggers(db,schemaName,p[1]))!=mergeTriggerRecord(triggers.value(t)))fail(t+"触发器在准备期间已改变");}db.query("CREATE DATABASE "+Database::ident(stage));for(int i=0;i<targets.size();++i)db.query("CREATE TABLE "+staged("new_",i)+" LIKE "+tableName(targets[i],map));for(int i=0;i<sideTables.size();++i)db.query("CREATE TABLE "+sideStaged("new_",i)+" LIKE "+tableName(sideTables[i]));db.query("SET SESSION sql_mode='STRICT_ALL_TABLES,NO_ENGINE_SUBSTITUTION'");db.query("LOCK TABLES "+lockNames.join(','));{Unlock unlock{db};if(!stopped())fail("服务已启动，迁移中止");auto current=migrationSnapshot(db,targets,map);for(auto t:targets)if(!equalTable(current[t],plan.baseline[t]))fail("预览后数据已变化，请重新预览："+t);
 auto expected=current;DependencyIndex available(current);
 QMap<QString,MigrationEncoding> encodings;for(const auto &t:targets){auto p=t.split('.');encodings[t]=MigrationEncoding(db,map.value(p[0],p[0]),p[1]);}
 sideBaseline=migrationSnapshot(db,sideTables);
 auto readSideStaged=[&]{MigrationTables result;for(int i=0;i<sideTables.size();++i){const auto name=sideTables[i];MigrationTable t;t.columns=sideBaseline[name].columns;for(const auto &values:db.query("SELECT * FROM "+sideStaged("new_",i)+" LIMIT 100001").rows){if(t.rows.size()>=100000)fail("INSERT外部表超过100000行");Record row;for(int c=0;c<t.columns.size();++c)row[t.columns[c].toObject()["name"].toString()]=values[c];t.rows<<row;}result[name]=t;}return result;};
 for(int i=0;i<targets.size();++i)db.query("INSERT INTO "+staged("new_",i)+" SELECT * FROM "+tableName(targets[i],map));
 for(int i=0;i<sideTables.size();++i)db.query("INSERT INTO "+sideStaged("new_",i)+" SELECT * FROM "+tableName(sideTables[i]));
 // Existing rows must not run INSERT triggers a second time. Install only
 // validated row-local INSERT triggers after copying the baseline, then lock
 // and verify both the originals and the copied rows before importing deltas.
 bool hasInsert=false;for(const auto &list:triggers)for(const auto &trigger:list)hasInsert|=trigger.event=="INSERT";
 if(hasInsert){
  db.query("UNLOCK TABLES");
  for(auto it=triggers.cbegin();it!=triggers.cend();++it){
   QVector<MergeTrigger> inserts;for(const auto &trigger:it.value())if(trigger.event=="INSERT")inserts<<trigger;
   if(!inserts.isEmpty()){int i=targets.indexOf(it.key());cloneMergeTriggers(db,inserts,staged("new_",i),stage+"_ins_"+QString::number(i)+'_',redirects);}
  }
  db.query("LOCK TABLES "+lockNames.join(','));
  if(!stopped())fail("服务已启动，迁移中止");
  auto live=migrationSnapshot(db,targets,map);
  auto liveSide=migrationSnapshot(db,sideTables),copiedSide=readSideStaged();
  for(const auto &name:sideTables)if(!equalTable(liveSide[name],sideBaseline[name])||!equalTable(copiedSide[name],sideBaseline[name]))fail("准备INSERT触发器时外部表已变化："+name);
  for(int i=0;i<targets.size();++i){
   auto t=targets[i];if(!equalTable(live[t],current[t]))fail("准备INSERT触发器时目标数据已变化："+t);
   MigrationTable copied;copied.columns=current[t].columns;
   for(const auto &values:db.query("SELECT * FROM "+staged("new_",i)).rows){Record row;for(int c=0;c<copied.columns.size();++c)row[copied.columns[c].toObject()["name"].toString()]=values[c];copied.rows<<encodings[t].read(row);}
   if(!equalTable(copied,current[t]))fail("准备INSERT触发器时暂存数据已变化："+t);
   auto p=t.split('.');if(mergeTriggerRecord(mergeTriggers(db,map.value(p[0],p[0]),p[1]))!=mergeTriggerRecord(triggers.value(t)))fail("准备期间INSERT触发器已变化："+t);
  }
 }
 auto order=plan.mode=="mongo_accounts"?targets:mergeTables();
 QJsonArray failures=plan.conflicts;QJsonObject inserted;
 auto retain=[&](const QString &table,const Record &row,const QString &reason,int code=0){
  QJsonObject entry{{"table",table},{"attempted_row",rowJson(row)},{"reason",reason},{"sql_error",code},{"resolution","not_imported"}};
  // Append each failure once; repeatedly rewriting all preceding blobs would
  // make large conflict batches quadratic in disk I/O.
  auto bytes=QJsonDocument(entry).toJson(QJsonDocument::Compact)+'\n';
  QFile journal(pathJoin(folder,"逐条失败记录.jsonl"));
  if(!journal.open(QIODevice::WriteOnly|QIODevice::Append)||journal.write(bytes)!=bytes.size()||!journal.flush())fail("合区失败记录无法持久化，已停止提交");
  failures.append(entry);
 };

 auto discardIncompleteIndex=[&](const QString &table,const Record &row){
  if(table!="mir3.user_data"&&table!="mir3.hero_data")return;
  const auto parent=table=="mir3.user_data"?QString("mir3.user_index"):QString("mir3.hero_index");
  const auto field=table=="mir3.user_data"?QString("ChrName"):QString("HeroName");
  auto idx=recordGet(row,"Idx"),name=recordGet(row,field);
  for(const auto &before:current[parent].rows)if(key(recordGet(before,"Idx"))==key(idx))return;
  for(int n=0;n<expected[parent].rows.size();++n){const auto candidate=expected[parent].rows[n];
   if(key(recordGet(candidate,"Idx"))!=key(idx)||key(recordGet(candidate,field))!=key(name))continue;
   auto result=db.query("DELETE FROM "+staged("new_",targets.indexOf(parent))+" WHERE Idx=? AND "+Database::ident(field)+"=?",{idx,encodings[parent].write(field,name)});
   if(result.affected!=1)fail("撤回未完整合入的索引失败");
   expected[parent].rows.removeAt(n);available.remove(parent,candidate);inserted[parent]=inserted[parent].toInt()-1;
   retain(parent,candidate,"角色/英雄数据未成功合入，已撤回本次新增索引");return;
  }
 };
 for(const auto &t:order){
  const auto target=staged("new_",targets.indexOf(t));
  QStringList names,quoted,marks;for(auto v:current[t].columns){auto name=v.toObject()["name"].toString();names<<name;quoted<<Database::ident(name);marks<<"?";}
  QStringList primary;QSet<QString> adjusted;
  for(const auto &trigger:triggers.value(t))if(trigger.event=="INSERT"){
   primary=trigger.insertKey;for(const auto &field:trigger.insertColumns)adjusted.insert(field);
  }
  int accepted=0;
  for(const auto &row:plan.incoming[t]){
   if(!stopped())fail("服务已启动，迁移中止");
   if(row.keys().size()!=names.size())fail("迁移数据字段数量不符");
   QVariantList values;for(auto name:names){if(!row.contains(name))fail("迁移行缺少字段");values<<encodings[t].write(name,row[name]);}
   auto dependency=dependencyFailure(t,row,available);
   if(!dependency.isEmpty()){if(!sideTables.isEmpty())fail("含INSERT外部写入的合区关联失败，整批不提交："+dependency);retain(t,row,dependency);continue;}
   try{
    auto result=db.query("INSERT INTO "+target+" ("+quoted.join(',')+") VALUES ("+marks.join(',')+")",values);
    if(result.affected!=1)fail("合区写入行数不符");
    if(!primary.isEmpty()){
     auto warnings=db.query("SHOW WARNINGS").rows;
     if(!warnings.isEmpty())fail("INSERT触发器执行产生数据库警告，未切换原表："+display(warnings[0][1])+" "+display(warnings[0][2]));
    }
   }catch(const DatabaseStatementError &error){
    if(!sideTables.isEmpty()||plan.mode=="mongo_accounts"||!rowError(error.code))throw;
    retain(t,row,errorText(error),error.code);discardIncompleteIndex(t,row);continue;
   }
   Record acceptedRow=row;
   if(!primary.isEmpty()){
    QStringList where;QVariantList identifiers;for(const auto &field:primary){where<<Database::ident(field)+" <=> ?";identifiers<<encodings[t].write(field,recordGet(row,field));}
    auto actual=db.query("SELECT * FROM "+target+" WHERE "+where.join(" AND "),identifiers).rows;
    if(actual.size()!=1||actual[0].size()!=names.size())fail("INSERT触发器写入后主键回读不唯一，未切换原表");
    for(int c=0;c<names.size();++c){
     auto type=current[t].columns[c].toObject()["type"].toString();auto value=typed(encodings[t].read(names[c],actual[0][c]),type);
     if(!adjusted.contains(names[c].toUpper())&&migrationValue(value)!=migrationValue(typed(row[names[c]],type)))fail("INSERT触发器改变了未声明字段，未切换原表");
     acceptedRow[names[c]]=value;
    }
    if(rowJson(acceptedRow)!=rowJson(row)){
     auto bytes=QJsonDocument(QJsonObject{{"table",t},{"input",rowJson(row)},{"stored",rowJson(acceptedRow)}}).toJson(QJsonDocument::Compact)+'\n';
     QFile journal(pathJoin(folder,"INSERT触发器调整记录.jsonl"));
     if(!journal.open(QIODevice::WriteOnly|QIODevice::Append)||journal.write(bytes)!=bytes.size()||!journal.flush())fail("INSERT触发器调整记录无法保存，未切换原表");
    }
   }
   expected[t].rows<<acceptedRow;available.add(t,acceptedRow);++accepted;
  }
  inserted[t]=accepted;
  MigrationTable observed;observed.columns=current[t].columns;
  for(auto row:db.query("SELECT * FROM "+target).rows){Record r;for(int c=0;c<names.size();++c)r[names[c]]=row[c];observed.rows<<encodings[t].read(r);}
  if(!equalTable(expected[t],observed))fail(t+"暂存数据回读不一致，未切换原表");
 }

 // Re-read every staged table after dependency removals, including parent
 // tables already checked earlier in the insertion order.
 for(const auto &t:order){
  MigrationTable observed;observed.columns=current[t].columns;
  for(const auto &values:db.query("SELECT * FROM "+staged("new_",targets.indexOf(t))).rows){Record row;for(int c=0;c<observed.columns.size();++c)row[observed.columns[c].toObject()["name"].toString()]=values[c];observed.rows<<encodings[t].read(row);}
  if(!equalTable(expected[t],observed))fail(t+"最终暂存数据回读不一致，未切换原表");
 }
 if(!failures.isEmpty())writeBytes(pathJoin(folder,"源区冲突记录.json"),QJsonDocument(failures).toJson());
 report["inserted_counts"]=inserted;report["failures"]=failureSummary(failures);report["partial"]=!failures.isEmpty();save();
 sideExpected=readSideStaged();
 if(!sideTables.isEmpty())writeBytes(pathJoin(folder,"INSERT外部表提交记录.json"),QJsonDocument(QJsonObject{{"before",tablesJson(sideBaseline)},{"after",tablesJson(sideExpected)}}).toJson(QJsonDocument::Compact));
 if(!stopped())fail("服务已启动，迁移中止");}
 // Redirected triggers must never survive commit: reinstall their original
 // body before the one RENAME TABLE statement publishes every affected table.
 if(!sideTables.isEmpty())for(auto it=triggers.cbegin();it!=triggers.cend();++it){
  QVector<MergeTrigger> inserts;for(const auto &trigger:it.value())if(trigger.event=="INSERT")inserts<<trigger;
  int i=targets.indexOf(it.key());auto prefix=stage+"_ins_"+QString::number(i)+'_';
  for(int n=0;n<inserts.size();++n)db.query("DROP TRIGGER "+qualified(inserts[n].schema,prefix+QString::number(n)));
  cloneMergeTriggers(db,inserts,staged("new_",i),prefix);
 }
 // Keep trigger-bearing tables in their own schema: MySQL cannot rename them
 // across databases. Install copied UPDATE/DELETE triggers only after staging
 // is complete, so preparation never invokes application side effects.
 for(auto it=triggers.cbegin();it!=triggers.cend();++it){int i=targets.indexOf(it.key());QVector<MergeTrigger> remaining;for(const auto &trigger:it.value())if(trigger.event!="INSERT")remaining<<trigger;if(!remaining.isEmpty())cloneMergeTriggers(db,remaining,staged("new_",i),stage+"_tr_"+QString::number(i)+'_');}
 if(!triggers.isEmpty()){
  db.query("LOCK TABLES "+lockNames.join(','));Unlock unlock{db};
  auto current=migrationSnapshot(db,targets,map);for(auto t:targets)if(!equalTable(current[t],plan.baseline[t]))fail("准备触发器时目标数据已变化："+t);
  auto liveSide=migrationSnapshot(db,sideTables);
  for(int i=0;i<sideTables.size();++i){auto name=sideTables[i];if(!equalTable(liveSide[name],sideBaseline[name]))fail("提交前INSERT外部表已变化："+name);MigrationTable observed;observed.columns=sideExpected[name].columns;for(const auto &values:db.query("SELECT * FROM "+sideStaged("new_",i)+" LIMIT 100001").rows){Record row;for(int c=0;c<observed.columns.size();++c)row[observed.columns[c].toObject()["name"].toString()]=values[c];observed.rows<<row;}if(!equalTable(observed,sideExpected[name]))fail("提交前INSERT暂存外部表已变化："+name);}
  for(auto t:targets){auto p=t.split('.');if(mergeTriggerRecord(mergeTriggers(db,map.value(p[0],p[0]),p[1]))!=mergeTriggerRecord(triggers.value(t)))fail("提交前触发器已变化："+t);}
 }
 if(!stopped())fail("服务已启动，迁移中止");report["state"]="swap_submitted";save();submitted=true;db.query("RENAME TABLE "+swaps.join(','));report["state"]="tables_swapped";save();db.query("SELECT RELEASE_LOCK('JingLiangMerge')");}
 catch(const std::exception&e){QString reason=errorText(e);report["error"]=reason;report["state"]="preparation_failed";if(submitted){report["state"]="outcome_unknown";try{Database probe(password);bool allSwapped=true,noneSwapped=true;for(int i=0;i<targets.size();++i){auto p=targets[i].split('.');auto schemaName=map.value(p[0],p[0]);auto exists=[&](QString d,QString n){return key(probe.query("SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA=? AND TABLE_NAME=?",{d,n}).rows[0][0])=="1";};bool cur=exists(schemaName,p[1]),fresh=exists(stageSchema(i),stageTable("new_",i)),old=exists(stageSchema(i),stageTable("old_",i));allSwapped&=cur&&!fresh&&old;noneSwapped&=cur&&fresh&&!old;}for(int i=0;i<sideTables.size();++i){auto parts=sideTables[i].split('.');auto exists=[&](const QString &d,const QString &n){return key(probe.query("SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA=? AND TABLE_NAME=?",{d,n}).rows[0][0])=="1";};bool cur=exists(parts[0],parts[1]),fresh=exists(stage,"new_side_"+QString::number(i)),old=exists(stage,"old_side_"+QString::number(i));allSwapped&=cur&&!fresh&&old;noneSwapped&=cur&&fresh&&!old;}report["state"]=allSwapped?"tables_swapped":noneSwapped?"not_swapped":"outcome_unknown";}catch(...){}}save();if(report["state"]!="tables_swapped")fail("迁移未确认完成（"+report["state"].toString()+"）："+reason+"；回退材料："+record);report["verified_after_disconnect"]=true;save();}return folder;
}
}

namespace jl {
QVector<Record> parseMongoAccounts(const QString&path){checkedPath(QFileInfo(path).absolutePath(),path,true);if(QFileInfo(path).size()>32*1024*1024)fail("normal.json超过32MiB");auto bytes=readBytes(path);if(bytes.startsWith("\xef\xbb\xbf"))bytes.remove(0,3);QJsonArray docs;if(bytes.trimmed().startsWith('['))docs=strictJson(bytes).array();else for(auto line:bytes.split('\n'))if(!line.trimmed().isEmpty()){docs.append(strictJson(line).object());if(docs.size()>100000)fail("账号超过100000条");}if(docs.isEmpty()||docs.size()>100000)fail("账号数量必须为1至100000");QVector<Record> result;QSet<QByteArray> uids,ptids;int number=0;for(auto doc:docs){++number;if(!doc.isObject())fail("账号必须是对象");auto o=doc.toObject();auto text=[&](const QString&field,int limit,bool required=false){auto v=o[field];QString s;if(v.isDouble()&&std::floor(v.toDouble())==v.toDouble()&&qAbs(v.toDouble())<=9007199254740991.0)s=QString::number(v.toDouble(),'f',0);else if(v.isString())s=v.toString();else if(!required&&(v.isNull()||v.isUndefined()))s="";else fail("第"+QString::number(number)+"条字段类型无效："+field);auto b=gbk(s);if(b.size()>limit||b.contains('\0')||(required&&b.isEmpty()))fail("账号字段长度或内容无效："+field);return b;};Record row;row["uid"]=text("normal_id",20,true);row["pt_id"]=text("pt_id",20,true);row["password"]=text("password",20,true);row["safecode"]=text("safecode",20);row["creat_ip"]=text("login_ip",16);auto time=o["create_time"];if(time.isObject()){auto wrapped=time.toObject();if(wrapped.size()!=1||!wrapped.contains("$date"))fail("账号日期包装无效");time=wrapped["$date"];if(time.isObject()){auto inner=time.toObject();if(inner.size()!=1||!inner["$numberLong"].isString())fail("账号日期数字无效");bool ok;auto ms=inner["$numberLong"].toString().toLongLong(&ok);if(!ok)fail("账号日期无效");time=double(ms);}}QDateTime date;if(time.isDouble()&&std::floor(time.toDouble())==time.toDouble())date=QDateTime::fromMSecsSinceEpoch(qlonglong(time.toDouble())).toLocalTime();else if(time.isString()){auto s=time.toString();if(s.size()>10&&s[10]==' ')s[10]='T';date=QDateTime::fromString(s,Qt::ISODateWithMs);if(!date.isValid())date=QDateTime::fromString(s,Qt::ISODate);date=date.toLocalTime();}if(!date.isValid()||date.date().year()<1000||date.date().year()>9999)fail("账号create_time无效");row["create_time"]=date.toString("yyyy-MM-dd HH:mm:ss");auto uid=key(row["uid"]),pt=key(row["pt_id"]);if(uids.contains(uid)||ptids.contains(pt))fail("账号normal_id或pt_id重复");uids.insert(uid);ptids.insert(pt);result<<row;}return result;}
QJsonObject databasePaths(){QJsonObject result{{"mysql",""},{"mongo",""},{"port",27017}};for(auto pair:QVector<QPair<QString,QString>>{{"MySQL","mysql"},{"MongoDB","mongo"}}){QSettings registry("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Services\\"+pair.first,QSettings::NativeFormat);auto command=registry.value("ImagePath").toString();auto match=QRegularExpression("^\\s*(?:\"([^\"]+\\.exe)\"|(.+?\\.exe)(?:\\s|$))",QRegularExpression::CaseInsensitiveOption).match(command);if(!match.hasMatch())continue;auto exe=match.captured(1).isEmpty()?match.captured(2):match.captured(1);QRegularExpression vars("%([^%]+)%");auto it=vars.globalMatch(exe);QVector<QRegularExpressionMatch> matches;while(it.hasNext())matches<<it.next();for(auto i=matches.crbegin();i!=matches.crend();++i)exe.replace(i->capturedStart(),i->capturedLength(),qEnvironmentVariable(i->captured(1).toLocal8Bit().constData()));auto directory=QFileInfo(exe).absoluteDir();if(pair.second=="mysql"&&directory.dirName().compare("bin",Qt::CaseInsensitive)==0)directory.cdUp();result[pair.second]=QDir::toNativeSeparators(directory.absolutePath()+"/");if(pair.second=="mongo"){auto config=QRegularExpression("(?:--config(?:=|\\s+)|-f\\s+)(\"[^\"]+\"|\\S+)").match(command);if(config.hasMatch()){auto path=config.captured(1);if(path.startsWith('"')&&path.endsWith('"'))path=path.mid(1,path.size()-2);if(QFileInfo::exists(path)&&QFileInfo(path).size()<1024*1024){auto port=QRegularExpression("^\\s*port\\s*[:=]\\s*(\\d+)\\s*(?:#.*)?$",QRegularExpression::MultilineOption).match(decode(readBytes(path)));int n=port.captured(1).toInt();if(n>0&&n<=65535)result["port"]=n;}}}}return result;}
QString exportMongo(const QString&tool,int port,const QString&directory,const std::function<bool()>&stopped){if(!stopped())fail("请先停止游戏和账号服务");auto exe=tool;if(QFileInfo(tool).isDir()){QStringList paths;for(auto p:{pathJoin(tool,"mongoexport.exe"),pathJoin(tool,"bin/mongoexport.exe")})if(QFileInfo::exists(p))paths<<p;if(paths.size()!=1)fail("请选择唯一包含mongoexport.exe的目录");exe=paths[0];}checkedPath(QFileInfo(exe).absolutePath(),exe,true);if(QFileInfo(exe).fileName().compare("mongoexport.exe",Qt::CaseInsensitive)||port<1||port>65535)fail("Mongo程序或端口无效");checkedPath(directory,directory,true);auto folder=uniqueDirectory(directory,"Mongo账号-");auto path=pathJoin(folder,"normal.json");auto record=pathJoin(folder,"export.json");QJsonObject report{{"state","exporting"},{"database","account"},{"collection","normal"}};writeBytes(record,QJsonDocument(report).toJson());try{auto r=run(exe,{"--host","127.0.0.1","--port",QString::number(port),"--db","account","--collection","normal","--out",path,"--type","json"},QFileInfo(exe).absolutePath(),120000);if(r.code)fail("mongoexport返回非零状态，请检查服务和认证配置");auto rows=parseMongoAccounts(path);report["state"]="exported";report["count"]=rows.size();writeBytes(record,QJsonDocument(report).toJson());return path;}catch(...){report["state"]="failed";writeBytes(record,QJsonDocument(report).toJson());throw;}}
MigrationPlan prepareMongo(const QString&password,const QString&path,const std::function<bool()>&stopped,const QMap<QString,QString>&databases){if(!stopped())fail("请先停止游戏和中央服务");auto rows=parseMongoAccounts(path);QString table="account.normal";Database db(password);db.query("LOCK TABLES "+tableName(table,databases)+" READ");Unlock unlock{db};MigrationPlan plan;plan.mode="mongo_accounts";plan.bundleId=QUuid::createUuid().toString(QUuid::Id128);plan.coverage="仅迁移Mongo account.normal中的账号；已有同名账号保持原数据，不修改密码。";plan.baseline=migrationSnapshot(db,{table},databases);plan.incoming[table]={};auto cols=db.query("SHOW FULL COLUMNS FROM "+tableName(table,databases)).rows;QSet<QString> names;for(auto c:cols)names.insert(display(c[0]));for(auto field:{"id","pt_id","uid","password","safecode","login_time","create_time"})if(!names.contains(field))fail("MySQL账号表缺少必要字段");Occupied occupied(db,{table},databases);qlonglong next=1;for(auto r:plan.baseline[table].rows)next=qMax(next,recordGet(r,"id").toLongLong()+1);QVector<QVariant> reservedUids,reservedPtids;for(auto item:rows){auto existing=db.query("SELECT pt_id FROM "+tableName(table,databases)+" WHERE uid=?",{item["uid"]}).rows;if(existing.size()>1)fail("目标存在重复账号");if(!existing.isEmpty()){plan.skipped<<display(item["uid"]);continue;}if(occupied(table,"pt_id",item["pt_id"]))fail("PTID被其他账号占用");if(occupied.reserved(table,"uid",item["uid"],reservedUids)||occupied.reserved(table,"pt_id",item["pt_id"],reservedPtids))fail("导入账号按目标排序规则存在重复uid或PTID");Record r;for(auto c:cols){auto name=display(c[0]),type=display(c[1]).toLower();if(!c[5].isNull())r[name]=typed(c[5],type);else if(display(c[3])=="YES")r[name]=QVariant();else if(type.contains("int"))r[name]=qlonglong(0);else if(type.contains("char")||type.contains("text")||type.contains("blob"))r[name]=QByteArray("");else if(type.contains("date"))r[name]=QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");else fail("未支持的账号字段类型："+name);}for(auto i=item.begin();i!=item.end();++i)if(names.contains(i.key()))r[i.key()]=i.value();r["id"]=next++;r["login_time"]=QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");plan.incoming[table]<<r;reservedUids<<item["uid"];reservedPtids<<item["pt_id"];}if(!stopped())fail("服务已启动，账号预览中止");return plan;}
}
