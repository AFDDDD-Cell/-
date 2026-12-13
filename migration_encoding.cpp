#include "migration_encoding.h"

namespace jl {
MigrationEncoding::MigrationEncoding(Database &db,const QString &database,const QString &table){
 for(const auto &row:db.query("SHOW FULL COLUMNS FROM "+qualified(database,table)).rows){
  if(row[2].isNull())continue;
  auto charset=display(row[2]).section('_',0,0).toLower();
  if(charset=="latin1"||charset=="binary"||charset=="gbk")continue;
  auto codec=charset=="utf8"||charset=="utf8mb4"?QByteArray("UTF-8"):charset.toLatin1();
  if(!QTextCodec::codecForName(codec))fail("合区字段字符集尚不支持："+charset);
  codecs[display(row[0]).toLower()]=codec;
 }
}
QVariant MigrationEncoding::convert(const QString &field,const QVariant &value,bool writing)const{
 if(value.isNull()||!codecs.contains(field.toLower()))return value;
 auto storage=QTextCodec::codecForName(codecs[field.toLower()]),canonical=QTextCodec::codecForName("GBK");
 auto from=writing?canonical:storage,to=writing?storage:canonical;
 auto bytes=value.type()==QVariant::ByteArray?value.toByteArray():gbk(value.toString());
 QTextCodec::ConverterState readState(QTextCodec::IgnoreHeader);auto text=from->toUnicode(bytes.constData(),bytes.size(),&readState);
 QTextCodec::ConverterState writeState(QTextCodec::IgnoreHeader);auto encoded=to->fromUnicode(text.constData(),text.size(),&writeState);
 if(readState.invalidChars||writeState.invalidChars||from->fromUnicode(text)!=bytes||to->toUnicode(encoded)!=text)fail("合区字段无法无损转换字符集："+field);
 return encoded;
}
Record MigrationEncoding::read(Record row)const{for(auto it=row.begin();it!=row.end();++it)it.value()=read(it.key(),it.value());return row;}
}
