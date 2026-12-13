#include "migration_insert.h"

namespace jl {
namespace {
// Parse a closed grammar before changing any table. MySQL executes the SQL;
// External writes are redirected to owned staging tables, including their reads.
// Never rewrite SQL by searching text inside literals or comments.
class InsertAssignments {
 struct Token {QString text;bool literal=false,quoted=false;int start=0,end=0;};
 QVector<Token> tokens;int pos=0,depth=0;QSet<QString> columns;
 Database &db;QSet<QString> sideColumns;bool sideExpressions=false;
 QByteArray original;MergeTrigger &trigger;
 [[noreturn]] void reject()const{fail("INSERT触发器超出已验证的行内赋值及受控外部INSERT/UPDATE/DELETE范围，原表未改变");}
 QString peek()const{return pos<tokens.size()?tokens[pos].text:QString();}
 bool take(const QString &s){if(pos<tokens.size()&&!tokens[pos].literal&&!tokens[pos].quoted&&peek()==s){++pos;return true;}return false;}
 void need(const QString &s){if(!take(s))reject();}
 QString field(){if(pos>=tokens.size()||tokens[pos].literal||!columns.contains(peek()))reject();return tokens[pos++].text;}
 QString identifier(){if(pos>=tokens.size()||tokens[pos].literal)reject();const auto &t=tokens[pos++];auto name=QString::fromLatin1(original.mid(t.start,t.end-t.start));if(t.quoted)name=name.mid(1,name.size()-2);Database::ident(name);return name;}
 void externalTable(bool readColumns=false){
  if(pos>=tokens.size()||trigger.insertTargets.size()>=16)reject();
  int start=tokens[pos].start;auto first=identifier(),schema=trigger.schema,table=first;
  if(take(".")){schema=first;table=identifier();}
  int end=tokens[pos-1].end;
  trigger.insertTargets.append({schema,table,start,end-start});
  sideColumns.clear();if(readColumns)for(const auto &column:jl::schema(db,schema,table))sideColumns.insert(column.name.toUpper());
 }
 void externalInsert(){
  need("INTO");externalTable();
  const auto target=trigger.insertTargets.last();
  if(take("(")){QSet<QString> names;do{auto name=identifier().toUpper();if(names.contains(name))reject();names.insert(name);}while(take(","));need(")");}
  if(take("VALUES")){need("(");int count=0;do{if(++count>256)reject();expression();}while(take(","));need(")");return;}
  need("SELECT");const int expressions=pos;int source=-1,level=0,afterSource=-1;
  // Resolve the single source before checking its column expressions. Table
  // occurrences remain in SQL order for the existing offset-based rewrite.
  for(int i=pos;i<tokens.size();++i){const auto &token=tokens[i];if(token.literal||token.quoted)continue;
   if(token.text=="(")++level;else if(token.text==")")--level;
   else if(!level&&(token.text==";"||token.text=="END"))break;
   else if(!level&&token.text=="FROM"){source=i;break;}
  }
  if(source>=0){
   pos=source+1;externalTable(true);afterSource=pos;const auto read=trigger.insertTargets.last();
   if(read.schema.compare(target.schema,Qt::CaseInsensitive)==0&&read.table.compare(target.table,Qt::CaseInsensitive)==0)reject();
   pos=expressions;sideExpressions=true;
  }
  int count=0;do{if(++count>256)reject();expression();}while(take(","));
  if(source>=0){if(pos!=source)reject();need("FROM");pos=afterSource;where();}
  sideExpressions=false;
 }
 void sideField(){if(pos>=tokens.size()||tokens[pos].literal||!sideColumns.contains(peek()))reject();++pos;}
 void where(){need("WHERE");int count=0;do{if(++count>32)reject();sideField();need("=");expression();}while(take("AND"));}
 void externalUpdate(){
  externalTable(true);sideExpressions=true;need("SET");int count=0;
  do{if(++count>256)reject();sideField();need("=");expression();}while(take(","));
  where();sideExpressions=false;
 }
 void externalDelete(){need("FROM");externalTable(true);sideExpressions=true;where();sideExpressions=false;}
 void atom(){
  if(++depth>32)reject();
  if(take("+")||take("-"))atom();
  else if(take("(")){expression();need(")");}
  else if(pos<tokens.size()&&tokens[pos].literal)++pos;
  else if(take("NULL")){}
  else if(take("NEW")){need(".");field();}
  else if(sideExpressions&&sideColumns.contains(peek()))sideField();
  else {
   static const QMap<QString,QPair<int,int>> functions{
    {"IFNULL",{2,2}},{"COALESCE",{2,32}},{"ABS",{1,1}},{"ROUND",{1,2}},
    {"LOWER",{1,1}},{"UPPER",{1,1}},{"TRIM",{1,1}},{"LENGTH",{1,1}},
    {"CHAR_LENGTH",{1,1}},{"CONCAT",{1,32}},{"REPLACE",{3,3}},
    {"LEAST",{2,32}},{"GREATEST",{2,32}}};
   auto name=peek();if(!functions.contains(name)||tokens[pos].quoted)reject();++pos;need("(");
   int count=1;expression();while(take(",")){if(++count>32)reject();expression();}need(")");
   auto range=functions[name];if(count<range.first||count>range.second)reject();
  }
  --depth;
 }
 void product(){atom();while(peek()=="*"||peek()=="/"){++pos;atom();}}
 void expression(){product();while(peek()=="+"||peek()=="-"){++pos;product();}}
public:
 InsertAssignments(Database &database,const QByteArray &body,const QSet<QString>&fields,MergeTrigger &definition):columns(fields),db(database),original(body),trigger(definition){
  if(body.size()>16384)reject();
  for(auto c:body)if(quint8(c)>127||c=='\0')reject();
  auto s=QString::fromLatin1(body);int i=0;
  while(i<s.size()){
   auto c=s[i];if(c.isSpace()){++i;continue;}
   if(s.mid(i,2)=="--"||s.mid(i,2)=="/*"||c=='#'||c=='\\'||c=='"')reject();
   if(c=='\''){
    int start=i++;bool closed=false;
    while(i<s.size()){
     if(s[i]=='\\')reject();
     if(s[i++]=='\''){if(i<s.size()&&s[i]=='\''){++i;continue;}closed=true;break;}
    }
    if(!closed)reject();
    tokens.append({s.mid(start,i-start),true,false,start,i});continue;
   }
   if(c.isDigit()){
    int start=i++;while(i<s.size()&&s[i].isDigit())++i;
    if(i<s.size()&&s[i]=='.'){++i;int digits=i;while(i<s.size()&&s[i].isDigit())++i;if(i==digits)reject();}
    tokens.append({s.mid(start,i-start),true,false,start,i});continue;
   }
   if(c.isLetter()||c=='_'||c=='`'){
    bool quoted=c=='`';int start=quoted?++i:i;
    while(i<s.size()&&(s[i].isLetterOrNumber()||s[i]=='_'))++i;
    auto name=s.mid(start,i-start);if(name.isEmpty())reject();Database::ident(name);
    if(quoted){if(i>=s.size()||s[i++]!='`')reject();}
    tokens.append({name.toUpper(),false,quoted,quoted?start-1:start,i});continue;
   }
   if(!QString(".,=()+-*/;").contains(c))reject();
   tokens.append({QString(c),false,false,i,i+1});++i;
  }
 }
 QStringList parse(){
  QStringList written;bool block=take("BEGIN");
  do{
   if(take("INSERT"))externalInsert();
   else if(take("UPDATE"))externalUpdate();
   else if(take("DELETE"))externalDelete();
   else {if(trigger.timing!="BEFORE")reject();need("SET");do{need("NEW");need(".");auto name=field();need("=");expression();if(!written.contains(name))written<<name;}while(take(","));}
   if(block)need(";");else take(";");
  }while(block&&(peek()=="SET"||peek()=="INSERT"||peek()=="UPDATE"||peek()=="DELETE"));
  if(block){need("END");take(";");}if(pos!=tokens.size())reject();return written;
 }
};
}
void validateMergeInsert(Database &db,const QString &table,MergeTrigger &trigger){
 if(trigger.timing!="BEFORE"&&trigger.timing!="AFTER")fail("INSERT触发器时机无效");
 trigger.insertKey.clear();trigger.insertColumns.clear();trigger.insertTargets.clear();
 QSet<QString> fields,protectedFields{
  "ID","IDX","PT_ID","UID","PTID","USERID","CHRNAME","LOGINID","HERONAME","HEROID","MASTERNAME",
  "AWARDCODE","OWNERCHRNAME","OWNERPLAYERID","OWNERID","VICEOWNER1ID","VICEOWNER2ID",
  "OWNERCORPSID","VICEOWNERID","GILDID","CORPSID","MEMBERID","MEMBERNAME",
  "FIRSTCHRNAME","FIRSTPLAYERID","SECCHRNAME","SECPLAYERID"};
 for(const auto &column:schema(db,trigger.schema,table))fields.insert(column.name.toUpper());
 for(const auto &index:db.query("SHOW INDEX FROM "+qualified(trigger.schema,table)).rows){
  auto name=display(index[4]);protectedFields.insert(name.toUpper());
  if(display(index[2])=="PRIMARY")trigger.insertKey<<name;
 }
 if(trigger.insertKey.isEmpty())fail("INSERT触发器表缺少可核验主键，原表未改变");
 trigger.insertColumns=InsertAssignments(db,trigger.body,fields,trigger).parse();
 for(const auto &name:trigger.insertColumns)if(protectedFields.contains(name))fail("INSERT触发器修改索引或角色关联字段，原表未改变："+name);
 for(const auto &target:trigger.insertTargets){
  if(QStringList{"mysql","information_schema","performance_schema","sys"}.contains(target.schema.toLower())||(target.schema.compare(trigger.schema,Qt::CaseInsensitive)==0&&target.table.compare(table,Qt::CaseInsensitive)==0))fail("INSERT触发器目标表不允许："+target.schema+'.'+target.table);
  auto info=db.query("SELECT ENGINE,TABLE_TYPE FROM information_schema.TABLES WHERE TABLE_SCHEMA=? AND TABLE_NAME=?",{target.schema,target.table}).rows;
  if(info.size()!=1||display(info[0][0]).compare("MyISAM",Qt::CaseInsensitive)||display(info[0][1])!="BASE TABLE")fail("INSERT触发器外部表必须是已验证的MyISAM普通表");
  if(!db.query("SELECT 1 FROM information_schema.TRIGGERS WHERE EVENT_OBJECT_SCHEMA=? AND EVENT_OBJECT_TABLE=?",{target.schema,target.table}).rows.isEmpty())fail("INSERT触发器外部表含级联触发器，尚未验证");
 }
}
}
