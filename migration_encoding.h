#pragma once
#include "migration.h"

namespace jl {
// Merge packages and TianLong SQL use GBK text. Binary/blob payloads and legacy
// latin1 byte containers must remain byte-for-byte intact.
class MigrationEncoding {
 QMap<QString,QByteArray> codecs;
 QVariant convert(const QString&,const QVariant&,bool)const;
public:
 MigrationEncoding()=default;
 MigrationEncoding(Database&,const QString&,const QString&);
 QVariant read(const QString &field,const QVariant &value)const{return convert(field,value,false);}
 QVariant write(const QString &field,const QVariant &value)const{return convert(field,value,true);}
 Record read(Record)const;
};
}
