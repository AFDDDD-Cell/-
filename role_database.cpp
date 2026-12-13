#include "role_database.h"
#include "log_encoding.h"
namespace jl {
TableData roleForEdit(Database &db,const QString &name,const QVariant &userId,const QVariant &ptid,const QString &database){
 TableData data{database,"user_index",schema(db,database,"user_index"),{}};auto table=qualified(database,"user_index");
 QVariantList params;auto condition=encodedTextEquals("ChrName",name,logColumnCodecs(db,table).value("chrname"),params);
 data.rows=db.query("SELECT * FROM "+table+" WHERE "+condition,params).rows;
 if(data.rows.size()!=1)fail("角色记录不存在或不唯一，请重新加载");
 int id=-1,pt=-1;for(int i=0;i<data.columns.size();++i){if(data.columns[i].name.compare("UserId",Qt::CaseInsensitive)==0)id=i;if(data.columns[i].name.compare("PTID",Qt::CaseInsensitive)==0)pt=i;}
 if(id<0||pt<0||databaseUnsignedId(data.rows[0][id])!=databaseUnsignedId(userId)||data.rows[0][pt]!=ptid)fail("角色数据库身份已变化，请重新加载");
 return data;
}
QByteArray linkedRoleName(Database &db,const QString &name,const QVariant &raw,const QByteArray &sourceCodec,const QByteArray &targetCodec){
 if(logValueText(raw,sourceCodec)!=name)fail("角色原始姓名与显示不一致");
 if(sourceCodec==targetCodec)return raw.toByteArray();
 if(targetCodec!="UTF-8")return logKeywordBytes(name,targetCodec);
 // DBServer uses GBK over latin1 on legacy servers. Keep that convention across a charset change.
 return db.query("SELECT CAST(CONVERT(CONVERT(? USING latin1) USING utf8) AS BINARY)",{logKeywordBytes(name,"GBK")}).rows[0][0].toByteArray();
}
YuanbaoEdit::YuanbaoEdit(Database &database,const QString &name,quint64 id,qint64 before,const QString &gameDatabase,const QString &roleDatabase):db(database),table(qualified(gameDatabase,"yb_user_data")),userId(id){
 const auto rolesTable=qualified(roleDatabase,"user_index");
 auto roleCodec=logColumnCodecs(db,rolesTable).value("chrname"),balanceCodec=logColumnCodecs(db,table).value("chrname");
 QVariantList roleParams;auto roleCondition=encodedTextEquals("ChrName",name,roleCodec,roleParams);
 QVariantList balanceParams;auto balanceCondition=encodedTextEquals("ChrName",name,balanceCodec,balanceParams);balanceParams<<userId;
 db.query("LOCK TABLES "+rolesTable+" READ,"+table+" WRITE");locked=true;
 try{
  auto roles=db.query("SELECT PTID,UserId,ChrName FROM "+rolesTable+" WHERE "+roleCondition+" AND COALESCE(IsDelete,0)=0",roleParams).rows;
  if(roles.size()!=1||databaseUnsignedId(roles[0][1])!=userId)fail("角色数据库身份已变化");
  ptid=roles[0][0];
  existing=db.query("SELECT UserID,PTID,ChrName,YBNum,GHomePayTotal,LastModifyYBNumTime FROM "+table+" WHERE "+balanceCondition+" OR UserID=?",balanceParams).rows;
  if(existing.size()>1||(!existing.isEmpty()&&(databaseUnsignedId(existing[0][0])!=userId||existing[0][1]!=ptid||logValueText(existing[0][2],balanceCodec)!=name||display(existing[0][3]).toLongLong()!=before)))fail("元宝数据库身份或余额已变化，请刷新");
  storedName=existing.isEmpty()?linkedRoleName(db,name,roles[0][2],roleCodec,balanceCodec):existing[0][2].toByteArray();
 }catch(...){try{db.query("UNLOCK TABLES");}catch(...){}locked=false;throw;}
}
YuanbaoEdit::~YuanbaoEdit(){if(locked)try{db.query("UNLOCK TABLES");}catch(...){} }
QJsonArray YuanbaoEdit::originalRows()const{QJsonArray rows;for(const auto &row:existing){QJsonArray packed;for(const auto &value:row)packed.append(packValue(value));rows.append(packed);}return rows;}
void YuanbaoEdit::commit(qint64 after){
 if(after<0||after>2147483647LL)fail("元宝数量超出支持范围");
 const QString where="CAST(ChrName AS BINARY)=? AND UserID=?";
 if(existing.isEmpty())db.query("INSERT INTO "+table+" (UserID,PTID,ChrName,YBNum,GHomePayTotal,LastModifyYBNumTime) VALUES (?,?,?,?,0,now())",{userId,ptid,storedName,after});
 else if(db.query("UPDATE "+table+" SET YBNum=?,LastModifyYBNumTime=now() WHERE "+where+" AND YBNum=? AND CAST(PTID AS BINARY)=?",{after,storedName,userId,display(existing[0][3]).toLongLong(),ptid}).affected!=1)fail("元宝余额在提交期间变化，未覆盖");
 auto rows=db.query("SELECT UserID,PTID,ChrName,YBNum,GHomePayTotal FROM "+table+" WHERE "+where,{storedName,userId}).rows;
 if(rows.size()!=1||databaseUnsignedId(rows[0][0])!=userId||rows[0][1]!=ptid||rows[0][2].toByteArray()!=storedName||display(rows[0][3]).toLongLong()!=after||(!existing.isEmpty()&&rows[0][4]!=existing[0][4]))fail("元宝数据库回读不一致");
}
}
