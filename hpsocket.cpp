#include "hpsocket.h"
#include <windows.h>
#include <QtConcurrent>
#include <atomic>
#include <mutex>
#include <map>
namespace jl {
struct HpSocketServer::Impl {
 using Id=ULONG_PTR;
 using Accept=int (WINAPI*)(void*,Id,UINT_PTR);
 using Receive=int (WINAPI*)(void*,Id,const BYTE*,int);
 using Close=int (WINAPI*)(void*,Id,int,int);
 struct Connection {QByteArray header;QString peer;std::atomic<bool> closed{false};bool dispatched=false;QElapsedTimer age;};
 HMODULE module=nullptr;void *listener=nullptr,*server=nullptr;QString path;quint32 dllVersion=0;
 HttpHandler handler;QThreadPool pool;QTimer idleTimer;std::atomic<bool> stopping{false};QMutex connectionsMutex;
 QHash<Id,std::shared_ptr<Connection>> connections;
 static std::mutex registryMutex;static std::map<void*,Impl*> registry;
 void* (WINAPI *createListener)()=nullptr;void* (WINAPI *createServer)(void*)=nullptr;
 void (WINAPI *destroyServer)(void*)=nullptr;void (WINAPI *destroyListener)(void*)=nullptr;
 void (WINAPI *setAccept)(void*,Accept)=nullptr;void (WINAPI *setReceive)(void*,Receive)=nullptr;void (WINAPI *setClose)(void*,Close)=nullptr;
 BOOL (WINAPI *start)(void*,const char*,USHORT)=nullptr;BOOL (WINAPI *stop)(void*)=nullptr;
 BOOL (WINAPI *send)(void*,Id,const BYTE*,int)=nullptr;BOOL (WINAPI *disconnect)(void*,Id,BOOL)=nullptr;
 BOOL (WINAPI *pending)(void*,Id,int*)=nullptr;BOOL (WINAPI *remote)(void*,Id,char*,int*,USHORT*)=nullptr;
 const char* (WINAPI *error)(void*)=nullptr;
 void (WINAPI *setWorkers)(void*,DWORD)=nullptr;void (WINAPI *setMaximum)(void*,DWORD)=nullptr;
 DWORD (WINAPI *getVersion)()=nullptr;
 template<class T>void resolve(T &target,const char *name){target=reinterpret_cast<T>(GetProcAddress(module,name));if(!target)fail("天龙 HPSocket4C.dll 缺少接口："+QString::fromLatin1(name));}
 static Impl *find(void *sender){std::lock_guard<std::mutex> lock(registryMutex);auto i=registry.find(sender);return i==registry.end()?nullptr:i->second;}
 static int WINAPI accepted(void *sender,Id id,UINT_PTR){
  try{auto self=find(sender);if(!self||self->stopping)return 2;char ip[80]={};int length=80;USHORT port=0;
   if(!self->remote(sender,id,ip,&length,&port))return 2;
   auto state=std::make_shared<Connection>();state->peer=QString::fromLatin1(ip);state->age.start();
   QMutexLocker lock(&self->connectionsMutex);self->connections.insert(id,state);return 0;
  }catch(...){return 2;}
 }
 static int WINAPI received(void *sender,Id id,const BYTE *bytes,int length){
  try{auto self=find(sender);if(!self||self->stopping||length<0)return 2;std::shared_ptr<Connection> state;QByteArray request;
   {QMutexLocker lock(&self->connectionsMutex);state=self->connections.value(id);if(!state||state->closed)return 2;if(state->dispatched)return 0;
    if(state->age.elapsed()>10000||state->header.size()+length>65536)return 2;
    state->header.append(reinterpret_cast<const char*>(bytes),length);int end=state->header.indexOf("\r\n\r\n");if(end<0)return 0;
    request=state->header.left(end+4);state->header.clear();state->dispatched=true;
   }
   QtConcurrent::run(&self->pool,[self,id,state,request]{
    try{if(self->stopping||state->closed)return;
     HttpWriter write=[self,id,state](const QByteArray &data){
      if(self->stopping||state->closed)fail("HTTP连接已关闭");if(data.isEmpty())return;
      if(!self->send(self->server,id,reinterpret_cast<const BYTE*>(data.constData()),data.size()))fail("HPSocket发送失败");
      QElapsedTimer wait;wait.start();for(;;){if(self->stopping||state->closed)fail("HTTP连接已关闭");int size=0;if(!self->pending(self->server,id,&size))fail("HPSocket连接已断开");if(size==0)break;if(wait.elapsed()>10000)fail("HPSocket发送超时");QThread::msleep(2);}
     };
     self->handler(request,state->peer,write);
    }catch(...){}
    if(!self->stopping&&!state->closed)self->disconnect(self->server,id,FALSE);
   });return 0;
  }catch(...){return 2;}
 }
 static int WINAPI closed(void *sender,Id id,int,int){try{auto self=find(sender);if(self){QMutexLocker lock(&self->connectionsMutex);auto state=self->connections.take(id);if(state)state->closed=true;}}catch(...){}return 0;}
 Impl(const QString &library,quint16 port,HttpHandler callback,bool loopbackOnly):path(QFileInfo(library).absoluteFilePath()),handler(std::move(callback)){
  try{
   QFile input(path);if(!input.open(QIODevice::ReadOnly))fail("找不到天龙网络组件："+QDir::toNativeSeparators(path));auto dos=input.read(64);
   if(dos.size()!=64||dos.left(2)!="MZ")fail("HPSocket4C.dll 文件格式无效");quint32 offset=qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(dos.constData()+60));
   if(!input.seek(offset))fail("HPSocket4C.dll 文件头无效");auto pe=input.read(6);if(pe.size()!=6||pe.left(4)!=QByteArray("PE\0\0",4))fail("HPSocket4C.dll 文件头无效");
   auto machine=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(pe.constData()+4));if(machine!=(sizeof(void*)==4?0x14c:0x8664))fail("天龙 HPSocket4C.dll 与启动器位数不一致，请使用32位单文件版");input.close();
   module=LoadLibraryExW(reinterpret_cast<const wchar_t*>(path.utf16()),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);if(!module)fail("加载天龙 HPSocket4C.dll 失败："+QString::number(GetLastError()));
   resolve(createListener,"Create_HP_TcpServerListener");resolve(createServer,"Create_HP_TcpServer");resolve(destroyServer,"Destroy_HP_TcpServer");resolve(destroyListener,"Destroy_HP_TcpServerListener");
   resolve(setAccept,"HP_Set_FN_Server_OnAccept");resolve(setReceive,"HP_Set_FN_Server_OnReceive");resolve(setClose,"HP_Set_FN_Server_OnClose");resolve(start,"HP_Server_Start");resolve(stop,"HP_Server_Stop");
   resolve(send,"HP_Server_Send");resolve(disconnect,"HP_Server_Disconnect");resolve(pending,"HP_Server_GetPendingDataLength");resolve(remote,"HP_Server_GetRemoteAddress");resolve(error,"HP_Server_GetLastErrorDesc");
   resolve(setWorkers,"HP_Server_SetWorkerThreadCount");resolve(setMaximum,"HP_Server_SetMaxConnectionCount");resolve(getVersion,"HP_GetHPSocketVersion");dllVersion=getVersion();
   listener=createListener();if(!listener)fail("创建HPSocket监听器失败");server=createServer(listener);if(!server)fail("创建HPSocket服务失败");
   {std::lock_guard<std::mutex> lock(registryMutex);registry[server]=this;}
   pool.setMaxThreadCount(16);setWorkers(server,4);setMaximum(server,256);setAccept(listener,accepted);setReceive(listener,received);setClose(listener,closed);
   if(!start(server,loopbackOnly?"127.0.0.1":"0.0.0.0",port))fail("HPSocket中央服务启动失败："+decode(QByteArray(error(server))));
   QObject::connect(&idleTimer,&QTimer::timeout,[this]{QList<Id> expired;{QMutexLocker lock(&connectionsMutex);for(auto i=connections.cbegin();i!=connections.cend();++i)if(!i.value()->dispatched&&i.value()->age.elapsed()>10000)expired<<i.key();}for(auto id:expired)disconnect(server,id,TRUE);});idleTimer.start(1000);
  }catch(...){cleanup();throw;}
 }
 void cleanup(){stopping=true;idleTimer.stop();if(server&&stop)stop(server);pool.waitForDone();if(server){{std::lock_guard<std::mutex> lock(registryMutex);registry.erase(server);}if(destroyServer)destroyServer(server);server=nullptr;}if(listener&&destroyListener){destroyListener(listener);listener=nullptr;}if(module){FreeLibrary(module);module=nullptr;}}
 ~Impl(){cleanup();}
};
std::mutex HpSocketServer::Impl::registryMutex;std::map<void*,HpSocketServer::Impl*> HpSocketServer::Impl::registry;
HpSocketServer::HpSocketServer(const QString &library,quint16 port,HttpHandler handler,bool loopbackOnly):impl(new Impl(library,port,std::move(handler),loopbackOnly)){}
HpSocketServer::~HpSocketServer()=default;
QString HpSocketServer::libraryPath()const{return impl->path;}quint32 HpSocketServer::version()const{return impl->dllVersion;}
}
