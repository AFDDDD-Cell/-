#pragma once
#include "core.h"
namespace jl {
using HttpWriter=std::function<void(const QByteArray&)>;
using HttpHandler=std::function<void(const QByteArray&,const QString&,const HttpWriter&)>;
class HpSocketServer {
public:
 explicit HpSocketServer(const QString &library,quint16 port,HttpHandler handler,bool loopbackOnly=false);
 ~HpSocketServer();
 HpSocketServer(const HpSocketServer&)=delete;
 HpSocketServer& operator=(const HpSocketServer&)=delete;
 QString libraryPath()const;quint32 version()const;
private:
 struct Impl;std::unique_ptr<Impl> impl;
};
}
