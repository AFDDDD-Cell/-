#include "log_encoding.h"
#include "maintenance.h"

namespace jl {
QMap<QString,QByteArray> logColumnCodecs(Database &db,const QString &table){
 QMap<QString,QByteArray> result;
 for(const auto &row:db.query("SHOW FULL COLUMNS FROM "+table).rows){
  if(row[2].isNull())continue;
  auto charset=display(row[2]).section('_',0,0).toLower();
  auto codec=charset=="utf8"||charset=="utf8mb4"?QByteArray("UTF-8"):
   charset=="latin1"||charset=="binary"?QByteArray("GBK"):charset.toLatin1();
  if(!QTextCodec::codecForName(codec))fail("日志字段字符集尚不支持："+charset);
  result[display(row[0]).toLower()]=codec;
 }
 return result;
}
QByteArray logKeywordBytes(const QString &word,const QByteArray &name){
 auto codec=QTextCodec::codecForName(name.isEmpty()?QByteArray("GBK"):name);
 if(!codec)fail("日志字段字符集尚不支持："+QString::fromLatin1(name));
 QTextCodec::ConverterState state(QTextCodec::IgnoreHeader);
 auto bytes=codec->fromUnicode(word.constData(),word.size(),&state);
 if(state.invalidChars||codec->toUnicode(bytes)!=word)fail("查询文字无法用日志字段字符集表示");
 return bytes;
}
QString encodedTextEquals(const QString &column,const QString &text,const QByteArray &codec,QVariantList &params){
 const auto field="CAST("+Database::ident(column)+" AS BINARY)";
 params<<logKeywordBytes(text,codec);
 QString result=field+"=?";
 if(codec=="UTF-8"&&decode(gbk(text))==text){
  result+=" OR "+field+"=CAST(CONVERT(CONVERT(? USING latin1) USING utf8) AS BINARY)";
  params<<gbk(text);
 }
 return '('+result+')';
}
QString logValueText(const QVariant &value,const QByteArray &codec){
 if(codec.isEmpty()||value.isNull())return display(value);
 auto text=QTextCodec::codecForName(codec)->toUnicode(value.toByteArray());
 if(codec!="UTF-8")return text;
 auto latin=QTextCodec::codecForName("Windows-1252"),chinese=QTextCodec::codecForName("GBK");
 QTextCodec::ConverterState toLatin(QTextCodec::IgnoreHeader),fromGbk(QTextCodec::IgnoreHeader);
 auto original=latin->fromUnicode(text.constData(),text.size(),&toLatin);
 if(toLatin.invalidChars||latin->toUnicode(original)!=text)return text;
 auto recovered=chinese->toUnicode(original.constData(),original.size(),&fromGbk);
 if(fromGbk.invalidChars||chinese->fromUnicode(recovered)!=original)return text;
 return QRegularExpression("[\\x{3400}-\\x{9fff}]").match(recovered).hasMatch()?recovered:text;
}
namespace {
QByteArray containsPattern(QByteArray bytes){
 // Binary LIKE treats each byte independently, including GBK trail bytes.
 bytes.replace("!","!!");bytes.replace("%","!%");bytes.replace("_","!_");
 return '%'+bytes+'%';
}
}
LogPage readLogTablePage(Database &db,const QString &database,const QString &table,const QString &word,int offset){
 auto target=qualified(database,table);auto cols=schema(db,database,table);auto codecs=logColumnCodecs(db,target);
 QString sql="SELECT * FROM "+target;QVariantList params;QStringList conditions,keys;LogPage result;
 for(const auto &c:cols){
  result.columns<<c.name;if(c.primary)keys<<Database::ident(c.name);
  if(word.isEmpty())continue;
  const auto field="CAST("+Database::ident(c.name)+" AS BINARY)";const auto codec=codecs.value(c.name.toLower(),"GBK");
  conditions<<field+" LIKE ? ESCAPE '!'";params<<containsPattern(logKeywordBytes(word,codec));
  if(codec=="UTF-8"&&decode(gbk(word))==word){
   conditions<<field+" LIKE CAST(CONVERT(CONVERT(? USING latin1) USING utf8) AS BINARY) ESCAPE '!'";
   params<<containsPattern(gbk(word));
  }
 }
 if(!conditions.isEmpty())sql+=" WHERE "+conditions.join(" OR ");
 if(!keys.isEmpty())sql+=" ORDER BY "+keys.join(',');
 sql+=" LIMIT 201 OFFSET "+QString::number(qMax(0,offset));auto rows=db.query(sql,params).rows;
 result.more=rows.size()>200;
 for(int i=0;i<qMin(200,rows.size());++i){
  QStringList values;for(int j=0;j<rows[i].size();++j)values<<logValueText(rows[i][j],codecs.value(cols[j].name.toLower()));
  result.rows<<values;
 }
 result.note="实时日志；新增或清理后请重新查询";return result;
}
}
