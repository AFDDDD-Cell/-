#include "tianlong_merge.h"
#include <algorithm>
#include <array>
#include <memory>
#include <QtEndian>

namespace jl {
namespace {
constexpr int limitBytes=128*1024*1024;
const QByteArray fileKey="c7NvL#MqW2U!tfQZ$at2j$cNb@2J&8ai";
struct Stream {
 std::array<unsigned char,256> s;unsigned char i=0,j=0;
 explicit Stream(const QByteArray &key){for(int n=0;n<256;++n)s[n]=n;unsigned char k=0;for(int n=0;n<256;++n){k=static_cast<unsigned char>(k+s[n]+static_cast<unsigned char>(key[n%key.size()]));std::swap(s[n],s[k]);}}
 unsigned char byte(){++i;j=static_cast<unsigned char>(j+s[i]);std::swap(s[i],s[j]);return s[static_cast<unsigned char>(s[i]+s[j])];}
 void skip(int n){while(n-->0)byte();}
 void apply(char *p,int n){while(n-->0)*p++^=byte();}
};
QByteArray raw(const QVariant &v){return v.type()==QVariant::ByteArray?v.toByteArray():gbk(v.toString());}
QString text(const QVariant &v){return QTextCodec::codecForName("GBK")->toUnicode(raw(v));}
QString field(const Record &row,const QString &name){for(auto it=row.begin();it!=row.end();++it)if(it.key().compare(name,Qt::CaseInsensitive)==0)return it.key();fail("天龙合区字段不存在："+name);}
QString stringLiteral(const QVariant &v){if(v.isNull())return "NULL";auto s=text(v);s.replace('\\',"\\\\");s.replace('\0',"\\0");s.replace('\n',"\\n");s.replace('\r',"\\r");s.replace(QChar(26),"\\Z");s.replace('\'',"\\'");return '\''+s+'\'';}
QString literal(const QVariant &v,const QString &type){if(v.isNull())return "NULL";if(type.contains("blob",Qt::CaseInsensitive)||type.contains("binary",Qt::CaseInsensitive)){auto b=raw(v);return b.isEmpty()?"''":"0x"+QString::fromLatin1(b.toHex());}return stringLiteral(v);}
bool originalBlob(const QString &table,const QString &column){
 auto n=column.toLower();
 return (table=="mir3.user_data"&&(n=="data"||n=="scriptdata"))||(table=="mir3.hero_data"&&(n=="data"||n=="dyndata"))||(table=="mir3.user_storage"&&n=="data");
}
QStringList names(const MigrationTable &t){QStringList out;for(auto c:t.columns)out<<c.toObject()["name"].toString();return out;}
QString component(const QByteArray &v){auto s=QTextCodec::codecForName("GBK")->toUnicode(v);if(s.isEmpty()||s=="."||s==".."||s.contains(QRegularExpression("[<>:\"/\\\\|?*\\x00-\\x1f,]"))||s.endsWith('.')||s.endsWith(' ')||gbk(s)!=v||s.size()>80||QRegularExpression("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|$)",QRegularExpression::CaseInsensitiveOption).match(s).hasMatch())fail("天龙合区PTID不能作为目录名");return s;}
void storeFile(const QString &root,const QString &relative,const QByteArray &plain){auto path=checkedPath(root,pathJoin(root,relative));if(!QDir().mkpath(QFileInfo(path).absolutePath()))fail("无法建立合区子目录");if(QFileInfo::exists(path))fail("合区文件已存在："+relative);writeBytes(path,tianlongMergeCrypt(plain));if(tianlongMergeCrypt(readBytes(path))!=plain)fail("天龙合区文件回读不一致");}
QByteArray loadFile(const QString &root,const QString &relative,qint64 &total){auto p=checkedPath(root,pathJoin(root,relative),true);QFileInfo info(p);if(!info.isFile()||info.size()>limitBytes||(total+=info.size())>limitBytes)fail("天龙合区文件缺失或大小超限："+relative);auto bytes=tianlongMergeCrypt(readBytes(p));if(bytes.contains('\0'))fail("天龙合区文件解码失败："+relative);auto decoded=QTextCodec::codecForName("GBK")->toUnicode(bytes);if(gbk(decoded)!=bytes)fail("天龙合区文件不是有效GBK："+relative);return bytes;}

// Only the original INSERT/SELECT grammar is interpreted. No package SQL is
// submitted to MySQL; literals, identifiers and expressions remain distinct.
struct Token{QString word;QVariant value;bool isLiteral=false;};
QVector<Token> tokens(const QByteArray &bytes){
 auto s=QTextCodec::codecForName("GBK")->toUnicode(bytes);if(gbk(s)!=bytes)fail("SQL不是有效GBK");QVector<Token> out;
 for(int p=0;p<s.size();){if(out.size()>=1000000)fail("天龙合区SQL单文件标记数超限");auto c=s[p];if(c.isSpace()){++p;continue;}
  if(c=='\''){++p;QString value;bool closed=false;while(p<s.size()){c=s[p++];if(c=='\''){if(p<s.size()&&s[p]=='\''){++p;value+='\'';continue;}closed=true;break;}if(c=='\\'){if(p>=s.size())fail("SQL转义未结束");c=s[p++];if(c=='0')c=QChar(0);else if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='b')c='\b';else if(c=='Z')c=QChar(26);else if(c=='_'||c=='%')value+='\\';}value+=c;}if(!closed)fail("SQL字符串未结束");out<<Token{{},gbk(value),true};continue;}
  if(c=='`'){++p;QString id;while(p<s.size()&&s[p]!='`')id+=s[p++];if(p>=s.size()||!QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(id).hasMatch())fail("SQL标识符无效");++p;out<<Token{id.toLower(),{},false};continue;}
  if(c.isDigit()||c=='-'){int start=p++;while(p<s.size()&&(s[p].isLetterOrNumber()||s[p]=='.'||s[p]=='+'||s[p]=='-'))++p;auto v=s.mid(start,p-start);if(v.startsWith("0x",Qt::CaseInsensitive)){auto hex=v.mid(2).toLatin1();if(hex.isEmpty()||hex.size()%2||!QRegularExpression("^[0-9a-fA-F]+$").match(QString::fromLatin1(hex)).hasMatch())fail("SQL二进制十六进制无效");out<<Token{{},QByteArray::fromHex(hex),true};}else{if(!QRegularExpression("^-?[0-9]+(?:\\.[0-9]+)?(?:[eE][+-]?[0-9]+)?$").match(v).hasMatch())fail("SQL数值无效");out<<Token{{},v,true};}continue;}
  if(c.isLetter()||c=='_'){int start=p++;while(p<s.size()&&(s[p].isLetterOrNumber()||s[p]=='_'))++p;auto word=s.mid(start,p-start).toLower();if(word=="null")out<<Token{{},QVariant(),true};else out<<Token{word,{},false};continue;}
  if(QString("(),.=;").contains(c)){out<<Token{QString(c),{},false};++p;continue;}fail("天龙合区SQL含未支持的字符");
 }return out;
}
struct Query;
struct Expr{QVariant value;QString column;std::shared_ptr<Query> query;};
struct Query{QVector<Expr> select;QString table,alias,where;QVariant equal;QVector<std::shared_ptr<Query>> joins;};
class Reader {
 QVector<Token> ts;int pos=0;MigrationTables &tables;QMap<QString,qlonglong> nextIds;
 QString peek()const{return pos<ts.size()&&!ts[pos].isLiteral?ts[pos].word:QString();}
 bool take(const QString &w){if(peek()!=w)return false;++pos;return true;}
 void expect(const QString &w){if(!take(w))fail("天龙合区SQL缺少："+w);}
 QString id(){if(pos>=ts.size()||ts[pos].isLiteral||!QRegularExpression("^[a-z_][a-z0-9_]*$").match(ts[pos].word).hasMatch())fail("SQL字段标识符无效");return ts[pos++].word;}
 QString column(){auto s=id();if(take("."))s+='.'+id();return s;}
 QString table(){auto n=column();if(!mergeTables().contains(n))fail("SQL表不在合区范围："+n);return n;}
 QVariant constant(){if(pos>=ts.size()||!ts[pos].isLiteral)fail("SQL条件必须是常量");return ts[pos++].value;}
 Expr expr(int depth){if(depth>8)fail("SQL查询嵌套过深");Expr e;if(pos<ts.size()&&ts[pos].isLiteral)e.value=constant();else if(take("(")){e.query=query(depth+1);expect(")");}else e.column=column();return e;}
 std::shared_ptr<Query> query(int depth){if(depth>8)fail("SQL查询嵌套过深");expect("select");auto q=std::make_shared<Query>();do{q->select<<expr(depth);}while(take(","));if(take("from")){q->table=table();q->alias=q->table.section('.',1);if(take("as"))q->alias=id();while(take("inner")){expect("join");expect("(");auto joined=query(depth+1);expect(")");take("as");joined->alias=id();q->joins<<joined;}if(take("where")){q->where=column();expect("=");q->equal=constant();}}return q;}
 QVariant lookup(const Record &row,const QString &name){if(row.contains(name))return row[name];auto lower=name.toLower();if(lower.contains('.'))fail("SQL查询字段不存在："+name);QVariant result;int found=0;for(auto i=row.begin();i!=row.end();++i)if(i.key().section('.',-1)==lower){result=i.value();++found;}if(found!=1)fail("SQL查询字段不存在或不唯一："+name);return result;}
 QVariant evaluate(const Expr &e,const Record &row){if(e.query){if(e.query->select.size()!=1)fail("SQL关联子查询必须返回一列");auto rows=select(*e.query);if(rows.isEmpty())return {};if(rows.size()!=1)fail("SQL关联子查询返回多行");return rows[0][0];}return e.column.isEmpty()?e.value:lookup(row,e.column);}
 QVector<QVariantList> select(const Query &q){
  QVector<Record> rows;if(q.table.isEmpty())rows<<Record();else for(auto r:tables[q.table].rows){Record qualified;for(auto i=r.begin();i!=r.end();++i)qualified[q.alias+'.'+i.key().toLower()]=i.value();if(!q.where.isEmpty()){auto value=lookup(qualified,q.where);if(value.isNull()||q.equal.isNull()||raw(value)!=raw(q.equal))continue;}rows<<qualified;}
  for(auto j:q.joins){auto other=select(*j);if(other.size()>1)fail("SQL关联子查询返回多行");if(other.isEmpty()){rows.clear();break;}for(auto &r:rows)for(int n=0;n<j->select.size();++n){auto name=j->select[n].column.section('.',-1);if(name.isEmpty())fail("SQL关联字段必须有名称");r[j->alias+'.'+name]=other[0][n];}}
  QVector<QVariantList> result;for(auto r:rows){QVariantList values;for(auto e:q.select)values<<evaluate(e,r);result<<values;}return result;
 }
 void append(const QString &name,const QStringList &columns,const QVariantList &values){
  if(columns.size()!=values.size())fail("SQL字段和值数量不同");auto &t=tables[name];Record row;QSet<QString> supplied;
  for(auto c:t.columns){auto col=c.toObject();auto type=col["type"].toString().toLower();row[col["name"].toString()]=type.contains("int")?QVariant(qlonglong(0)):QVariant(QByteArray(""));}
  for(int i=0;i<columns.size();++i){auto actual=field(row,columns[i]);if(supplied.contains(actual))fail("SQL重复字段");supplied.insert(actual);row[actual]=values[i];}
  auto autoField=name=="account.normal"?QString("id"):(name=="gamedata.corps"||name=="gamedata.gild"||name=="gamedata.awardcodes")?QString():QString("idx");
  for(auto c:t.columns){auto col=c.toObject();auto f=col["name"].toString(),type=col["type"].toString().toLower();auto v=row[f];if(type.contains("int")){if(v.isNull()&&f.compare(autoField,Qt::CaseInsensitive)!=0){row[f]=QVariant();continue;}bool ok=false;auto n=QString::fromLatin1(raw(v)).toLongLong(&ok);if(raw(v).isEmpty()||v.isNull()){n=0;ok=true;}if(!ok)fail("SQL整数字段无效："+f);if(f.compare(autoField,Qt::CaseInsensitive)==0){if(n==0)n=++nextIds[name];else nextIds[name]=qMax(nextIds[name],n);}row[f]=n;}else if(!v.isNull())row[f]=raw(v);}
  if(t.rows.size()>=100000)fail("天龙合区表超过100000行");t.rows<<row;
 }
public:
 explicit Reader(MigrationTables &t):tables(t){}
 void run(const QByteArray &sql,bool multi=false,const QStringList &allowed=mergeTables()){
  struct Pending{QString table;QStringList columns;std::shared_ptr<Query> query;};QVector<Pending> pending;
  ts=tokens(sql);pos=0;
  while(pos<ts.size()){
   if(take(";"))continue;expect("insert");expect("into");auto target=table();if(!allowed.contains(target))fail("SQL文件包含不属于该文件的表："+target);
   QStringList columns;if(take("(")){do{columns<<id();}while(take(","));expect(")");}else columns=names(tables[target]);
   QVector<QVariantList> rows;
   if(take("values")){expect("(");QVariantList values;do{values<<evaluate(expr(0),{});}while(take(","));expect(")");rows<<values;}
   else{auto statement=query(0);rows=select(*statement);if(rows.isEmpty())pending<<Pending{target,columns,statement};}
   if(pos<ts.size()&&peek()!=";"&&peek()!="insert")fail("SQL语句尾含未支持的操作");
   for(auto values:rows)append(target,columns,values);
   if(multi&&target=="mir3.user_index"&&!rows.isEmpty()){auto &row=tables[target].rows.last();recordSet(row,"UserId",180001000000000LL+recordGet(row,"Idx").toLongLong());}
  }
  // Original exports interleave each role with its relationships. A relationship
  // can name a later role in the same file; resolve it after those indices exist.
  // Truly missing references still produce zero rows and never become NULL links.
  bool progress=true;while(progress&&!pending.isEmpty()){
   progress=false;for(int i=0;i<pending.size();){auto rows=select(*pending[i].query);if(rows.isEmpty()){++i;continue;}
    for(auto values:rows)append(pending[i].table,pending[i].columns,values);
    pending.removeAt(i);progress=true;
   }
  }
 }
};
}

QByteArray tianlongMergeCrypt(const QByteArray &bytes){
 // Original 0x4db5a0: 4096-byte blocks, key-stream word + transformed
 // password digest + (word XOR block index), then discard 36 stream bytes.
 // MD5 here derives the legacy encryption key; no file digest is calculated.
 auto derived=QCryptographicHash::hash(fileKey,QCryptographicHash::Md5).toHex();for(int n=0;n<32;n+=2){char value=derived[n];derived[n]=derived[n+1];derived[n+1]=value;}std::reverse(derived.begin(),derived.end());
 Stream master(fileKey);auto result=bytes;for(int at=0,block=0;at<result.size();at+=4096,++block){quint32 word=0;for(int n=0;n<4;++n)word|=quint32(master.byte())<<(8*n);QByteArray key(40,0);qToLittleEndian<quint32>(word,reinterpret_cast<uchar*>(key.data()));std::copy(derived.begin(),derived.end(),key.begin()+4);qToLittleEndian<quint32>(word^quint32(block),reinterpret_cast<uchar*>(key.data()+36));Stream cipher(key);cipher.skip(36);cipher.apply(result.data()+at,qMin(4096,result.size()-at));}return result;
}

void normalizeTianlongBlobs(MigrationTables &tables){
 // Original 0x420884 emits NULL for the zero-length binary fields supplied by
 // the five export call sites. Text fields and other binary columns retain ''.
 for(auto it=tables.begin();it!=tables.end();++it)for(auto &row:it->rows)
  for(auto v=row.begin();v!=row.end();++v)if(originalBlob(it.key(),v.key())&&raw(v.value()).isEmpty())v.value()=QVariant();
}

void writeTianlongMerge(const QString &directory,const QString &mode,const MigrationTables &tables){
 if(mode!="multi"&&mode!="single")fail("天龙合区模式无效");QMap<QString,QByteArray> files;QMap<QByteArray,QString> accountDirs;QMap<QByteArray,QByteArray> rolePtids;
 for(auto name:{"usql","corps","gilds","ptid"})files[name]={};
 if(mode=="single")for(auto name:{"role","hero","uids"})files[name]={};
 auto line=[&](const QString &path,const QString &s){if(s.contains('\r')||s.contains('\n'))fail("天龙合区名单包含换行");files[path]+=gbk(s)+"\r\n";};
 if(mode=="multi")for(auto row:tables["account.normal"].rows){auto pt=raw(recordGet(row,"pt_id"));auto folder=component(pt);accountDirs[pt]=folder;line("ptid",text(pt)+','+text(recordGet(row,"uid")));for(auto name:{"uidSQL","roleSQL","role"})files[folder+'/'+name]={};}
 for(auto row:tables["mir3.user_index"].rows){auto name=raw(recordGet(row,"ChrName")),pt=raw(recordGet(row,"PTID"));rolePtids[name]=pt;line(mode=="single"?"role":accountDirs.value(pt)+"/role",text(name));if(mode=="single")line("uids",text(recordGet(row,"UserId")));}
 if(mode=="single"){QSet<QByteArray> seen;for(auto row:tables["mir3.user_index"].rows){auto pt=raw(recordGet(row,"PTID"));if(!seen.contains(pt)){seen.insert(pt);line("ptid",text(pt));}}for(auto row:tables["mir3.hero_index"].rows)line("hero",text(recordGet(row,"HeroName")));}
 for(auto row:tables["gamedata.corps"].rows)line("corps",text(recordGet(row,"ID")));
 for(auto row:tables["gamedata.gild"].rows)line("gilds",text(recordGet(row,"ID")));
 QMap<QByteArray,QVariant> roleNames;for(auto row:tables["mir3.user_index"].rows)roleNames[raw(recordGet(row,"UserId"))]=recordGet(row,"ChrName");
 auto roleName=[&](const QVariant &id){if(!roleNames.contains(raw(id)))fail("合区角色编号引用不完整");return roleNames[raw(id)];};
 for(auto table:QStringList{"account.normal","mir3.user_index","mir3.hero_index","mir3.user_data","mir3.hero_data","gamedata.awardcodes","gamedata.corps","gamedata.gild","gamedata.gildmember","gamedata.corpsmember","gamedata.relation","gamedata.yb_user_data","mir3.user_storage","gamedata.ybconsume"})for(auto row:tables[table].rows){
  // Preserve the original SELECT/INNER JOIN semantics: a missing associated
  // role produces zero rows, rather than a VALUES row containing a NULL key.
  QString from,where;QStringList joins;
  QMap<QString,QString> expressions;
  auto roleSelect=[&](const QVariant &name){from="mir3.user_index";where="ChrName="+stringLiteral(name);};
  if(table=="mir3.user_data"){roleSelect(recordGet(row,"ChrName"));expressions["idx"]="idx";expressions["chrname"]="ChrName";}
  else if(table=="mir3.hero_data"){from="mir3.hero_index";where="HeroName="+stringLiteral(recordGet(row,"HeroName"));expressions["idx"]="idx";expressions["heroname"]="HeroName";}
  else if(table=="gamedata.awardcodes"){roleSelect(recordGet(row,"OwnerChrName"));expressions["awardcode"]="ChrName";expressions["ownerplayerid"]="UserId";expressions["ownerchrname"]="ChrName";}
  else if(table=="gamedata.corps"){
   roleSelect(roleName(recordGet(row,"OwnerID")));expressions["ownerid"]="user_index.UserId";
   for(int n=1;n<=2;++n){auto column=QString("ViceOwner%1ID").arg(n),alias=QString("Vice%1").arg(n);auto value=recordGet(row,column);
    if(value.isNull()||raw(value).isEmpty()||raw(value)=="0")expressions[column.toLower()]="'0'";
    else{expressions[column.toLower()]=alias+".UserId";joins<<"INNER JOIN (SELECT UserId FROM mir3.user_index WHERE ChrName="+stringLiteral(roleName(value))+") AS "+alias;}
   }
  }
  else if(table=="gamedata.corpsmember"){roleSelect(recordGet(row,"MemberName"));expressions["memberid"]="UserId";}
  else if(table=="gamedata.relation"){
   roleSelect(recordGet(row,"FirstChrName"));expressions["firstplayerid"]="user_index.UserId";expressions["secplayerid"]="Sec.UserId";
   joins<<"INNER JOIN (SELECT UserId FROM mir3.user_index WHERE ChrName="+stringLiteral(recordGet(row,"SecChrName"))+") AS Sec";
  }
  else if(table=="gamedata.yb_user_data"){roleSelect(recordGet(row,"ChrName"));expressions["userid"]="UserId";}
  QStringList values;auto cols=names(tables[table]);for(auto col:tables[table].columns){auto c=col.toObject();auto n=c["name"].toString(),lower=n.toLower();auto v=recordGet(row,n);auto sql=originalBlob(table,n)&&raw(v).isEmpty()?QString("NULL"):literal(v,c["type"].toString());
   if(lower=="idx"||(table=="account.normal"&&lower=="id"))sql="''";
   if(expressions.contains(lower))sql=expressions[lower];
   values<<sql;
  }
  QString target="usql";
  if(mode=="multi"&&table=="account.normal")target=accountDirs.value(raw(recordGet(row,"pt_id")))+"/uidSQL";
  else if(mode=="multi"&&table=="mir3.user_index")target=accountDirs.value(raw(recordGet(row,"PTID")))+"/roleSQL";
  else if(mode=="multi"&&table=="mir3.hero_index")target=accountDirs.value(rolePtids.value(raw(recordGet(row,"MasterName"))))+"/roleSQL";
  auto tail=from.isEmpty()?" values ("+values.join(',')+")":" SELECT "+values.join(',')+" FROM "+from+(joins.isEmpty()?QString():" "+joins.join(' '))+" WHERE "+where;
  line(target,"insert into "+table+" ("+cols.join(',')+")"+tail+";");
 }
 qint64 total=0;for(auto it=files.begin();it!=files.end();++it){total+=it->size();if(total>limitBytes)fail("天龙合区包超过128MiB");storeFile(directory,it.key(),it.value());}
}

MigrationTables readTianlongMerge(const QString &directory,const QString &mode,const MigrationTables &schema){
 if(mode!="multi"&&mode!="single")fail("天龙合区模式无效");MigrationTables tables=schema;for(auto &t:tables)t.rows.clear();qint64 total=0;Reader reader(tables);
 // The original Windows text writer emits CR CR LF, while older exported
 // packages and our binary writer use CR LF. Only strip line terminators;
 // spaces inside account and character names must remain significant.
 auto list=[&](const QString &name){auto bytes=loadFile(directory,name,total);QList<QByteArray> result;for(auto line:bytes.split('\n')){while(line.endsWith('\r'))line.chop(1);if(!line.isEmpty())result<<line;}return result;};
 auto ptids=list("ptid");auto corps=list("corps"),gilds=list("gilds");QList<QByteArray> roles,heroes,uids;
 if(mode=="multi"){if(QFileInfo::exists(pathJoin(directory,"hero"))||QFileInfo::exists(pathJoin(directory,"uids")))fail("单账号包不能用于多账号合区");QSet<QByteArray> seen;for(auto line:ptids){auto pair=line.split(',');if(pair.size()!=2||seen.contains(pair[0]))fail("天龙多账号PTID名单无效");seen.insert(pair[0]);auto folder=component(pair[0]);roles+=list(folder+"/role");auto before=tables["account.normal"].rows.size();reader.run(loadFile(directory,folder+"/uidSQL",total),false,{"account.normal"});if(tables["account.normal"].rows.size()!=before+1||raw(recordGet(tables["account.normal"].rows.last(),"pt_id"))!=pair[0]||raw(recordGet(tables["account.normal"].rows.last(),"uid"))!=pair[1])fail("天龙账号名单与SQL不一致");reader.run(loadFile(directory,folder+"/roleSQL",total),true,{"mir3.user_index","mir3.hero_index"});}}
 else{roles=list("role");heroes=list("hero");uids=list("uids");for(auto pt:ptids)if(pt.contains(','))fail("多账号包不能用于单账号合区");}
 auto allowed=mergeTables();allowed.removeAll("account.normal");if(mode=="multi")allowed.removeAll("mir3.user_index");reader.run(loadFile(directory,"usql",total),false,allowed);
 auto matchList=[&](QList<QByteArray> declared,const QString &table,const QString &column){QList<QByteArray> actual;for(auto row:tables[table].rows)actual<<raw(recordGet(row,column));std::sort(declared.begin(),declared.end());std::sort(actual.begin(),actual.end());if(actual!=declared)fail("天龙辅助名单与SQL不一致："+table+'.'+column);};
 matchList(roles,"mir3.user_index","ChrName");matchList(corps,"gamedata.corps","ID");matchList(gilds,"gamedata.gild","ID");if(mode=="single"){matchList(heroes,"mir3.hero_index","HeroName");matchList(uids,"mir3.user_index","UserId");}
 validateLinks(tables,mode);return tables;
}

QJsonArray tianlongMergeChecks(const QString &directory){
 QJsonArray checks;auto require=[&](bool ok,const QString &name){if(!ok)fail("天龙合区自检失败："+name);checks.append(name);};
 auto sample=gbk("insert into mir3.user_index values ('角色甲');\r\n");
 const unsigned char oracle[]={110,68,99,219,207,162,93,240,196,101,10,186,60,33,67,11,206,16,144,169,128,109,158,124,105,63,54,219,126,157,58,91,250,202,181,147,3,45,207,44,190,231,187,59,164,150,147,189};
 require(tianlongMergeCrypt(sample)==QByteArray(reinterpret_cast<const char*>(oracle),sizeof oracle),"文件加密与原版x86片段输出一致");
 QByteArray blocks(12345,0);for(int i=0;i<blocks.size();++i)blocks[i]=char(i*37+19);require(tianlongMergeCrypt(tianlongMergeCrypt(blocks))==blocks,"加密跨4096字节边界往返");
 const qlonglong big=2356500000000000001LL;require(migrationDecode(migrationValue(big)).toLongLong()==big,"19位战队编号JSON精确保留");
 MigrationTables schema;QMap<QString,QStringList> columns{
  {"account.normal",{"id","pt_id","uid","password"}},
  {"mir3.user_index",{"Idx","UserId","ChrName","PTID","LoginID","level","IsSelect"}},
  {"mir3.user_data",{"Idx","ChrName","Status","Data","ScriptData"}},
  {"mir3.hero_index",{"Idx","heroId","HeroName","MasterName"}},
  {"mir3.hero_data",{"Idx","HeroName","Status","Data","dynData"}},
  {"mir3.user_storage",{"Idx","PTID","Data"}},
  {"gamedata.awardcodes",{"AwardCode","OwnerPlayerID","OwnerChrName"}},
  {"gamedata.corps",{"ID","OwnerID","ViceOwner1ID","ViceOwner2ID"}},
  {"gamedata.gild",{"ID","OwnerCorpsID","ViceOwnerID"}},
  {"gamedata.gildmember",{"Idx","GildID","CorpsID"}},
  {"gamedata.corpsmember",{"Idx","CorpsID","MemberID","MemberName"}},
  {"gamedata.relation",{"Idx","FirstPlayerID","FirstChrName","SecPlayerID","SecChrName"}},
  {"gamedata.yb_user_data",{"Idx","UserID","PTID","ChrName","YBNum"}},
  {"gamedata.ybconsume",{"Idx","PTID","YBConsume"}}};
 for(auto i=columns.begin();i!=columns.end();++i){MigrationTable t;for(auto n:i.value()){bool string=QStringList{"pt_id","uid","password","ChrName","HeroName","MasterName","PTID","LoginID","AwardCode","OwnerChrName","MemberName","FirstChrName","SecChrName"}.contains(n);t.columns.append(QJsonObject{{"name",n},{"type",string?"varchar(31)":n.contains("Data")?"blob":"bigint(20)"}});}schema[i.key()]=t;}
 auto data=schema;
 data["account.normal"].rows<<Record{{"id",1},{"pt_id",QByteArray("pt1")},{"uid",gbk("账号甲")},{"password",gbk("a'\\b")}};
 for(int n=1;n<=2;++n){auto name=gbk(n==1?"角色甲":"角色乙");data["mir3.user_index"].rows<<Record{{"Idx",n},{"UserId",100+n},{"ChrName",name},{"PTID",QByteArray("pt1")},{"LoginID",gbk("账号甲")},{"level",30},{"IsSelect",1}};data["mir3.user_data"].rows<<Record{{"Idx",n},{"ChrName",name},{"Status",0},{"Data",QByteArray("a\0b",3)},{"ScriptData",QByteArray("")}};}
 data["mir3.hero_index"].rows<<Record{{"Idx",1},{"heroId",201},{"HeroName",gbk("英雄甲")},{"MasterName",gbk("角色甲")}};
 data["mir3.hero_data"].rows<<Record{{"Idx",1},{"HeroName",gbk("英雄甲")},{"Status",0},{"Data",blocks},{"dynData",QVariant()}};
 data["gamedata.relation"].rows<<Record{{"Idx",1},{"FirstPlayerID",101},{"FirstChrName",gbk("角色甲")},{"SecPlayerID",102},{"SecChrName",gbk("角色乙")}};
 for(auto mode:{QString("single"),QString("multi")}){auto source=data;if(mode=="single")source["account.normal"].rows.clear();auto folder=pathJoin(directory,"legacy-"+mode);writeTianlongMerge(folder,mode,source);auto decoded=readTianlongMerge(folder,mode,schema);require(decoded["mir3.user_index"].rows.size()==2&&recordGet(decoded["mir3.user_data"].rows[0],"Data").toByteArray()==QByteArray("a\0b",3)&&recordGet(decoded["mir3.hero_data"].rows[0],"Data").toByteArray()==blocks,"天龙"+mode+"目录SQL和二进制往返");if(mode=="multi")require(recordGet(decoded["account.normal"].rows[0],"password").toByteArray()==gbk("a'\\b"),"账号SQL引号与反斜杠往返");}
 for(auto mode:{QString("single"),QString("multi")}){
  auto folder=pathJoin(directory,"legacy-"+mode);QDirIterator files(folder,QDir::Files,QDirIterator::Subdirectories);
  while(files.hasNext()){auto path=files.next();auto bytes=tianlongMergeCrypt(readBytes(path));bytes.replace("\r\n","\r\r\n");writeBytes(path,tianlongMergeCrypt(bytes));}
  auto decoded=readTianlongMerge(folder,mode,schema);
  require(decoded["mir3.user_index"].rows.size()==2&&recordGet(decoded["mir3.user_index"].rows[0],"ChrName").toByteArray()==gbk("角色甲"),"原版整程序"+mode+"包CRCRLF名单及SQL可读");
 }
 // The original multi-account exporter writes heroes beside their owners in
 // roleSQL. This placement also lets its importer rewrite the owner on rename.
 const auto multiRoles=tianlongMergeCrypt(readBytes(pathJoin(directory,"legacy-multi/pt1/roleSQL")));
 const auto multiShared=tianlongMergeCrypt(readBytes(pathJoin(directory,"legacy-multi/usql")));
 require(multiRoles.contains("insert into mir3.hero_index")&&!multiShared.contains("insert into mir3.hero_index"),"多账号英雄索引随主人写入roleSQL，与天龙整程序包一致");
 auto multiDecoded=readTianlongMerge(pathJoin(directory,"legacy-multi"),"multi",schema);
 require(multiDecoded["mir3.hero_index"].rows.size()==1&&recordGet(multiDecoded["mir3.hero_index"].rows[0],"MasterName").toByteArray()==gbk("角色甲"),"原版多账号roleSQL同时读取角色和英雄索引");
 // Literal templates retained from original 0x419ac8 / 0x41b6b5.
 auto original=schema;original["mir3.user_index"].rows=data["mir3.user_index"].rows;Reader reader(original);
 reader.run(gbk("insert into Mir3.user_data (idx,ChrName,Status,Data,ScriptData) SELECT idx,ChrName,'0',0x610062,NULL FROM Mir3.user_index WHERE ChrName='角色甲'\r\ninsert into gameData.relation (idx,FirstPlayerID,FirstChrName,SecPlayerID,SecChrName) SELECT '',user_index.userID,'角色甲',Sec.userID,'角色乙' FROM mir3.user_index INNER JOIN (select UserId from mir3.user_index WHERE ChrName='角色乙') as Sec WHERE ChrName='角色甲'\r\n"));
 require(recordGet(original["mir3.user_data"].rows[0],"Data").toByteArray()==QByteArray("a\0b",3)&&recordGet(original["gamedata.relation"].rows[0],"SecPlayerID").toLongLong()==102,"原版INSERT SELECT与INNER JOIN模板解析");
 reader.run("insert into mir3.user_data (Idx,ChrName,Status,Data,ScriptData) values (NULL,'nullable',NULL,NULL,'')");
 const auto nullable=original["mir3.user_data"].rows.last();
 require(recordGet(nullable,"Idx").toLongLong()==2&&recordGet(nullable,"Status").isNull()&&recordGet(nullable,"Data").isNull()&&!recordGet(nullable,"ScriptData").isNull()&&recordGet(nullable,"ScriptData").toByteArray().isEmpty(),"SQL保留普通整数NULL及空二进制区别，仅自增字段NULL分配编号");
 reader.run("insert into mir3.user_data (Idx,ChrName,Status,Data,ScriptData) values ('','empty-subquery',(select Status from mir3.user_data where ChrName='missing'),NULL,'')");
 require(recordGet(original["mir3.user_data"].rows.last(),"Status").isNull(),"标量子查询无匹配返回NULL，与数据库语义一致");
 const auto beforeMissing=original["mir3.user_data"].rows.size();
 reader.run("insert into mir3.user_data (Idx,ChrName,Status,Data,ScriptData) SELECT idx,ChrName,0,NULL,NULL FROM mir3.user_index WHERE ChrName='missing'");
 require(original["mir3.user_data"].rows.size()==beforeMissing,"原版INSERT SELECT无关联记录时不生成孤立数据");
 auto forward=schema;Reader forwardReader(forward);
 forwardReader.run(gbk("insert into mir3.user_index (Idx,UserId,ChrName) values (1,101,'前角色');insert into gamedata.relation (Idx,FirstPlayerID,FirstChrName,SecPlayerID,SecChrName) SELECT '',user_index.UserId,'前角色',Sec.UserId,'后角色' FROM mir3.user_index INNER JOIN (SELECT UserId FROM mir3.user_index WHERE ChrName='后角色') AS Sec WHERE ChrName='前角色';insert into mir3.user_index (Idx,UserId,ChrName) values (2,102,'后角色');"));
 require(forward["gamedata.relation"].rows.size()==1&&recordGet(forward["gamedata.relation"].rows[0],"SecPlayerID").toLongLong()==102,"原版逐角色导出包保留对后续角色的关系引用");
 auto emptyBinary=data;normalizeTianlongBlobs(emptyBinary);
 require(recordGet(emptyBinary["mir3.user_data"].rows[0],"ScriptData").isNull()&&!recordGet(emptyBinary["mir3.user_data"].rows[0],"Data").isNull(),"仅原版导出二进制字段将零长度转NULL，非空数据保持原样");
 auto legacySql=tianlongMergeCrypt(readBytes(pathJoin(directory,"legacy-single/usql")));
 require(legacySql.contains(" SELECT ")&&legacySql.contains("INNER JOIN")&&!legacySql.contains("(SELECT idx")&&legacySql.contains("NULL"),"导出使用原版SELECT和JOIN模板及空二进制NULL语义");
 for(auto sql:{"DROP TABLE mir3.user_index","insert into mysql.user values ('x')","insert into mir3.user_index (Idx) values (1); DELETE FROM mir3.user_index","insert into mir3.user_index (Idx) values ((select sleep(1)))","insert into mir3.user_index (Idx) values (1) /*comment*/"}){bool rejected=false;try{auto copy=schema;Reader bad(copy);bad.run(sql);}catch(...){rejected=true;}require(rejected,"拒绝包内非合区SQL："+QString::fromLatin1(sql).left(48));}
 for(auto name:{"../escape","CON","pt1/child","pt1,uid"}){bool rejected=false;try{component(name);}catch(...){rejected=true;}require(rejected,"拒绝合区目录越界或保留名："+QString::fromLatin1(name));}
 return checks;
}
}
