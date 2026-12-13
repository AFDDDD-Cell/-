#include "central.h"
#include "engine_process.h"
#include <QtConcurrent>
#include <tlhelp32.h>
namespace jl {
QByteArray httpGet(const QUrl &url,const QMap<QByteArray,QByteArray> &headers,int timeout,int limit){QNetworkAccessManager manager;manager.setProxy(QNetworkProxy::NoProxy);QNetworkRequest request(url);request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);for(auto i=headers.cbegin();i!=headers.cend();++i)request.setRawHeader(i.key(),i.value());auto reply=manager.get(request);QEventLoop loop;QTimer timer;timer.setSingleShot(true);QObject::connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);QByteArray bytes;QObject::connect(reply,&QIODevice::readyRead,&loop,[&]{bytes+=reply->readAll();if(bytes.size()>limit){reply->abort();loop.quit();}});timer.start(timeout);loop.exec();if(!timer.isActive()){reply->abort();fail("HTTP请求超时");}bytes+=reply->readAll();int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();if(reply->error()!=QNetworkReply::NoError||status!=200)fail("HTTP请求失败："+QString::number(status));if(bytes.size()>limit)fail("HTTP响应过大");return bytes;}
QString sharedAccountCenter(const Environment &env){IniDoc ini(env.cfig());if(ini.get("config","mode","0")!="1"||ini.get("config","is1","1")!="0")return {};QHostAddress address(ini.get("config","1区IP"));int port=ini.get("config","1区端口","0").toInt();if(address.protocol()!=QAbstractSocket::IPv4Protocol||port<1||port>65535||address.isLoopback()||address.toString()==ini.get("config","AddressIP"))fail("非1区的账号中心配置无效或指向自身");return "http://"+address.toString()+':'+QString::number(port);}
bool trustedPeer(const Environment &env,const QString &ip){QHostAddress peer(ip);if(peer.isLoopback())return true;IniDoc ini(env.cfig());if(ini.get("config","mode","0")!="1"||ini.get("config","is1","1")!="1")return false;try{for(auto value:readJson(pathJoin(env.www,"serverlist.json")).object()["servers"].toArray()){QUrl url("http://"+value.toObject()["zoneip"].toString());if(QHostAddress(url.host())==peer)return true;}}catch(...){}return false;}
namespace {
QJsonObject forwarded(const QString &center,const QString &route,const QUrlQuery &query,const QString &peer={}){QUrl url(center+route);url.setQuery(query);QMap<QByteArray,QByteArray> headers{{"X-Launcher-Account-Hop","1"}};if(!peer.isEmpty())headers["X-Launcher-Client-IP"]=peer.toUtf8();auto bytes=httpGet(url,headers);QJsonParseError error;auto doc=QJsonDocument::fromJson(bytes,&error);if(error.error!=QJsonParseError::NoError||!doc.isObject())fail("1区账号响应格式错误");return doc.object();}
QString randomHex(int bytes){QByteArray value;for(int i=0;i<bytes;++i)value.append(char(QRandomGenerator::system()->generate()&255));return QString::fromLatin1(value.toHex());}
bool constantEqual(const QByteArray &a,const QByteArray &b){unsigned difference=unsigned(a.size()^b.size());int n=qMax(a.size(),b.size());for(int i=0;i<n;++i)difference|=quint8(i<a.size()?a[i]:0)^quint8(i<b.size()?b[i]:0);return !difference;}
}
QJsonObject accountApi(const Environment &env,const QString &password,const QString &route,const QUrlQuery &query,const QString &peer,const QString &database){
 auto uid=query.queryItemValue("id",QUrl::FullyDecoded),pw=query.queryItemValue("psw",QUrl::FullyDecoded),safe=query.queryItemValue("safecode",QUrl::FullyDecoded);
 auto registration=[](const QString &message){return QJsonObject{{"code",0},{"des",message}};};
 if(route=="/reg"){
  for(auto value:QVector<QPair<QString,QString>>{{pw,"密码"},{safe,"安全码"},{uid,"账号"}})
   if(value.first.size()<6||value.first.size()>12)return registration("注册失败！\r\n"+value.second+"不能小于6位，不能大于12位");
  QRegularExpression allowed("^[A-Za-z0-9!@#$]+$");
  if(!allowed.match(uid).hasMatch()||!allowed.match(pw).hasMatch()||!allowed.match(safe).hasMatch())return registration("注册失败！\r\n不能使用除英文、数字、以及!@#$以外的字符");
 }
 auto center=sharedAccountCenter(env);if(!center.isEmpty())return forwarded(center,route,query,peer);
 Database db(password,database);auto columns=schema(db,database,"normal");QSet<QString> fields;for(auto column:columns)fields.insert(column.name.toLower());
 if(route=="/reg"){
  db.query("LOCK TABLES normal WRITE");
  try{
   auto finish=[&](const QString &message){db.query("UNLOCK TABLES");return registration(message);};
   int limit=IniDoc(env.cfig()).get("config","RegisterLimit","20").toInt();if(limit<1||limit>255)fail("注册限制必须为1至255");
   if(fields.contains("creat_ip")){
    auto count=display(db.query("SELECT COUNT(*) FROM normal WHERE creat_ip=?",{peer}).rows[0][0]).toInt();
    if(count>=limit)return finish(QString("注册失败！\r\n您最多只能注册%1个账号").arg(limit));
   }
   if(!db.query("SELECT id FROM normal WHERE uid=? LIMIT 1",{uid}).rows.isEmpty())return finish("注册失败！\r\n该账号已被注册，请换一个");
   for(auto column:columns)if(column.name.compare("uid",Qt::CaseInsensitive)==0)columnValue(column,uid);
   QString pt;for(int attempt=0;attempt<5;++attempt){pt.clear();for(int i=0;i<20;++i)pt+=QChar('0'+QRandomGenerator::system()->bounded(10));if(db.query("SELECT id FROM normal WHERE pt_id=? LIMIT 1",{pt}).rows.isEmpty())break;pt.clear();}
   if(pt.isEmpty())fail("无法生成账号标识");
   QString names="pt_id,uid,password,safecode,login_time,create_time",values="?,?,?,?,NOW(),NOW()";QVariantList parameters{pt,uid,pw,safe};
   if(fields.contains("accountstate")){names+=",accountState";values+=",0";}
   if(fields.contains("creat_ip")){names+=",creat_ip";values+=",?";parameters<<peer;}
   db.query("INSERT INTO normal ("+names+") VALUES ("+values+")",parameters);
   return finish("注册成功！祝您游戏愉快！");
  }catch(...){try{db.query("UNLOCK TABLES");}catch(...){}throw;}
 }
 auto state=fields.contains("accountstate")?QString("accountState"):QString("0");
 auto result=db.query("SELECT pt_id,password,"+state+" FROM normal WHERE uid=? LIMIT 1",{uid});
 if(result.rows.isEmpty())return {{"code",-108},{"des","用户名不存在"}};
 auto row=result.rows[0];if(display(row[2]).toLongLong())return {{"code",-108},{"des","您的账号已被停封！有任何问题请联系客服！"}};
 if(!constantEqual(row[1].toByteArray(),pw.toLatin1()))return {{"code",-108},{"des","密码不正确！"}};
 auto list=readJson(pathJoin(env.www,"serverlist.json")).object();
 auto ticket=randomHex(16);auto now=QDateTime::currentSecsSinceEpoch();auto updated=db.query("UPDATE ticket SET ticket=?,create_time=? WHERE pt_id=?",{ticket,now,row[0]});
 if(!updated.affected)db.query("INSERT INTO ticket (pt_id,ticket,create_time) VALUES (?,?,?)",{row[0],ticket,now});
 if(fields.contains("login_ip"))db.query("UPDATE normal SET login_ip=? WHERE pt_id=?",{peer,row[0]});
 return {{"code",0},{"list",list},{"last","nil"},{"phone","0"},{"ticket",ticket},{"des","您的账号已经被封!"}};
}
QString verifyTicket(const Environment &env,const QString &password,const QUrlQuery &query,const QString &database){auto ticket=query.queryItemValue("ticket",QUrl::FullyDecoded);if(ticket.isEmpty()||ticket.size()>50)return {};auto center=sharedAccountCenter(env);if(!center.isEmpty()){auto id=forwarded(center,"/verify",query)["userid"].toString();if(id.isEmpty()||id.size()>64)fail("1区票据响应缺少账号标识");return id;}Database db(password,database);auto result=db.query("SELECT pt_id FROM ticket WHERE ticket=? LIMIT 1",{ticket});return result.rows.isEmpty()?QString():display(result.rows[0][0]);}
namespace {
void socketWrite(const HttpWriter &write,const QByteArray &bytes){write(bytes);}
void replyHttp(const HttpWriter &socket,int code,const QByteArray &body,const QByteArray &type="application/json; charset=utf-8",bool sendBody=true){auto status=code==200?"OK":code==403?"Forbidden":code==404?"Not Found":code==503?"Service Unavailable":"Error";QByteArray header="HTTP/1.1 "+QByteArray::number(code)+' '+status+"\r\nContent-Type: "+type+"\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n";socketWrite(socket,header);if(sendBody)socketWrite(socket,body);}
void serveRequest(const QByteArray &request,QString peer,Environment env,const HttpWriter &socket){try{auto lines=request.left(request.indexOf("\r\n\r\n")).split('\n');auto requestLine=lines[0].trimmed().split(' ');if(requestLine.size()!=3){replyHttp(socket,400,"Invalid request","text/plain");return;}QByteArray method=requestLine[0];QUrl url=QUrl::fromEncoded(requestLine[1]);auto route=url.path(QUrl::FullyDecoded);QUrlQuery query(url);QMap<QByteArray,QByteArray> headers;for(int i=1;i<lines.size();++i){int at=lines[i].indexOf(':');if(at>0)headers[lines[i].left(at).trimmed().toLower()]=lines[i].mid(at+1).trimmed();}if(peer.startsWith("::ffff:"))peer=peer.mid(7);if(QStringList{"/account","/reg","/verify"}.contains(route)&&headers.contains("x-launcher-account-hop")&&!sharedAccountCenter(env).isEmpty()){replyHttp(socket,508,"Account forwarding loop");return;}
 if(method=="GET"&&route=="/verify"){if(!trustedPeer(env,peer)){replyHttp(socket,403,"Unregistered game server");return;}auto id=verifyTicket(env,env.password(),query);if(id.isEmpty()){replyHttp(socket,404,"Invalid ticket");return;}replyHttp(socket,200,QJsonDocument(QJsonObject{{"userid",id},{"phone",""},{"secondpwd",""}}).toJson(QJsonDocument::Compact)+"\n","text/html; charset=utf-8");}
 else if(method=="GET"&&route=="/account"&&QHostAddress(peer).isLoopback()&&url.query().section('&',0,0).section('=',0,0)=="ver"&&query.hasQueryItem("ver")&&query.hasQueryItem("id")&&query.hasQueryItem("psw")){socketWrite(socket,"HTTP/1.1 200 OK\r\nServer: nginx/1.13.5\r\nContent-Type: text/html\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n35\r\n{\"code\":1011000,\"RemainDays\":8888,\"AllowCount\":8888}\r\n0\r\n\r\n");}
 else if(method=="GET"&&(route=="/reg"||route=="/account")){if(headers.contains("x-launcher-client-ip")&&headers.contains("x-launcher-account-hop")&&trustedPeer(env,peer)){QHostAddress forwardedIp(QString::fromLatin1(headers["x-launcher-client-ip"]));if(forwardedIp.isNull())fail("转发来源IP无效");peer=forwardedIp.toString();}QJsonObject result;try{result=accountApi(env,env.password(),route,query,peer);}catch(...){result={{"code",-500},{"des","账号数据库暂不可用"}};}replyHttp(socket,200,QJsonDocument(result).toJson(QJsonDocument::Compact));}
 else if(method=="POST"&&route=="/account"){auto list=readJson(pathJoin(env.www,"serverlist.json")).object();if(!list["servers"].isArray()||!list["verinfo"].isArray())fail("服务器列表格式错误");replyHttp(socket,200,QJsonDocument(QJsonObject{{"serverlist",list},{"last",""}}).toJson(QJsonDocument::Compact));}
 else if(method=="GET"||method=="HEAD"){QString base,relative;if(QStringList{"/project.manifest","/version.manifest","/serverlist.json","/serverlist.txt"}.contains(route)){base=env.www;relative=route.mid(1);}else if(route.startsWith("/downloadconfig/")){base=env.clientConfig;relative=route.mid(16);}else if(route.startsWith("/rs/")){base=pathJoin(env.www,"assets/rs");relative=route.mid(4);}else if(route.startsWith("/assets/")||route.startsWith("/assets3/")||route.startsWith("/Logo/")||route.startsWith("/DownLoad/")){base=env.www;relative=route.mid(1);}else{replyHttp(socket,404,"Not found");return;}QString path;try{path=checkedPath(base,pathJoin(base,relative),true);}catch(...){replyHttp(socket,403,"Invalid path");return;}QFile file(path);if(!QFileInfo(path).isFile()||!file.open(QIODevice::ReadOnly)){replyHttp(socket,404,"Not found");return;}auto mime=QMimeDatabase().mimeTypeForFile(path).name().toLatin1();socketWrite(socket,"HTTP/1.1 200 OK\r\nContent-Type: "+mime+"\r\nContent-Length: "+QByteArray::number(file.size())+"\r\nConnection: close\r\n\r\n");if(method=="GET")while(!file.atEnd())socketWrite(socket,file.read(65536));}
 else replyHttp(socket,404,"Not found");
 }catch(...){try{replyHttp(socket,503,"Service unavailable","text/plain");}catch(...){}}}

}
QJsonObject centralCredentialChecks(const Environment &env){
 // Exercise the actual HTTP dispatcher without opening any listening port.
 // The account name is checked absent; this path returns before any UPDATE.
 Database db(env.password(),"account");QString uid;
 for(int attempt=0;attempt<5;++attempt){uid="JL"+QUuid::createUuid().toString(QUuid::Id128).left(18);if(db.query("SELECT id FROM normal WHERE uid=? LIMIT 1",{uid}).rows.isEmpty())break;uid.clear();}
 if(uid.isEmpty())fail("无法生成只读账号检查标识");
 QTemporaryDir fixture;if(!fixture.isValid())fail("无法创建中央认证检查目录");Environment isolated(fixture.path());
 auto ini=pathJoin(isolated.dbserver,"DBService.ini"),lua=pathJoin(isolated.lcWin,"config/application.lua");
 writeBytes(lua,"m.password = \"unrelated-login-password\"\n");
 auto request="GET /account?id="+uid.toLatin1()+"&psw=unused123 HTTP/1.1\r\nHost: localhost\r\n\r\n";
 auto response=[&]{QByteArray bytes;serveRequest(request,"127.0.0.1",isolated,[&](const QByteArray &part){bytes+=part;});auto at=bytes.indexOf("\r\n\r\n");if(at<0)fail("中央认证响应不完整");return QJsonDocument::fromJson(bytes.mid(at+4)).object();};
 // No real password is written to the fixture. Redirect only the DBServer
 // source to the existing configuration, then restore an invalid source.
 writeBytes(ini,"[Setup]\nDBPassword=known-invalid-fixture-password\n");
 if(response()["code"].toInt()!=-500)fail("中央认证故障检查未命中预期错误");
 isolated.dbserver=env.dbserver;if(response()["code"].toInt()!=-108)fail("中央服务未采用当前DBService密码");
 isolated.dbserver=pathJoin(isolated.mud,"DBServer");if(response()["code"].toInt()!=-500)fail("中央服务仍复用前一次认证凭据");
 return {{"ok",true},{"checks",QJsonArray{"错误配置返回认证失败","下一请求使用DBService当前密码且不采用Lua旧密码","配置来源再次改变后不缓存成功凭据"}},{"player_writes",false},{"listener_started",false}};
}
CentralService::CentralService(){host=new QObject;host->moveToThread(&thread);QObject::connect(&thread,&QThread::finished,host,&QObject::deleteLater);thread.start();}
CentralService::~CentralService(){try{if(!reused)stop();}catch(...){}thread.quit();thread.wait();}
namespace {
ProcessIdentity nginxMaster(const Environment &env,const QString &exe,quint16 port){
 auto file=checkedPath(env.root,pathJoin(env.lcWin,"logs/nginx.pid"));if(!QFileInfo::exists(file))return {};
 auto pid=QString::fromLatin1(readBytes(file)).trimmed().toUInt();if(!pid)return {};
 auto list=processes(exe);ProcessIdentity master;for(auto p:list)if(p.pid==pid)master=p;if(!master.pid)return {};
 QSet<DWORD> children;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return {};PROCESSENTRY32 entry{};entry.dwSize=sizeof(entry);if(Process32First(snapshot,&entry))do{if(entry.th32ParentProcessID==pid)children.insert(entry.th32ProcessID);}while(Process32Next(snapshot,&entry));CloseHandle(snapshot);
 for(auto p:list)if((p.pid==pid||children.contains(p.pid))&&tcpConnections(p.pid,port,true)>0&&sameProcess(p)&&sameProcess(master))return master;
 return {};
}
}
bool CentralService::start(const Environment &env,const QString &socketLibrary,bool loopbackOnly){
 QMutexLocker stateLock(&stateMutex);
 sharedAccountCenter(env);int desired=IniDoc(env.cfig()).get("config","CentralPort","8088").toInt();if(desired<1||desired>65535)fail("中央端口无效");
 QVector<quint16> requested{quint16(desired)};IniDoc config(env.cfig());
 for(int i=1;i<=3;++i){bool ok=false;int value=config.get("config","prot"+QString::number(i),"0").toInt(&ok);if(!ok||value<0||value>65535)fail("通讯网关端口无效");if(value){if(requested.contains(quint16(value)))fail("中央端口和通讯网关端口不能重复");requested<<quint16(value);}}
 if(running()&&boundPorts==requested&&boundLoopback==loopbackOnly)return true;
 if(server||externalPid||reused)stop();
 if(!QDir(env.www).exists())fail("找不到www目录");
 auto nginx=findNginx(env);
 if(portOpen(quint16(desired))){
  if(loopbackOnly)fail("隔离测试端口被其他程序占用，不能复用外部服务");
  auto bytes=httpGet(QUrl("http://127.0.0.1:"+QString::number(desired)+"/project.manifest"),{},2000,8*1024*1024);if(bytes!=readBytes(pathJoin(env.www,"project.manifest")))fail("中央端口被其他程序占用");
  auto identity=nginx.isEmpty()?ProcessIdentity():nginxMaster(env,nginx,quint16(desired));
  // A compatible response permits reuse, but control requires a verified master and listening child.
  for(int i=1;i<requested.size();++i)if(httpGet(QUrl("http://127.0.0.1:"+QString::number(requested[i])+"/project.manifest"),{},2000,8*1024*1024)!=readBytes(pathJoin(env.www,"project.manifest")))fail("通讯端口未提供当前服务端服务");
  if(identity.pid){externalExe=nginx;externalPrefix=env.lcWin;externalPid=identity.pid;externalCreated=identity.created;}
  boundPorts=requested;boundLoopback=false;port=quint16(desired);reused=true;return true;
 }
 QString error;auto library=socketLibrary.isEmpty()?pathJoin(env.root,"HPSocket4C.dll"):socketLibrary;
 QMetaObject::invokeMethod(host,[&]{try{auto handler=[env](const QByteArray &request,const QString &peer,const HttpWriter &write){serveRequest(request,peer,env,write);};server=new HpSocketServer(library,quint16(desired),handler,loopbackOnly);for(int i=1;i<requested.size();++i)extraServers<<new HpSocketServer(library,requested[i],handler,loopbackOnly);}catch(const std::exception &e){for(auto extra:extraServers)delete extra;extraServers.clear();delete server;server=nullptr;error=errorText(e);}},Qt::BlockingQueuedConnection);
 if(!error.isEmpty())fail(error);
 boundPorts=requested;boundLoopback=loopbackOnly;port=quint16(desired);reused=false;return true;
}
void CentralService::stop(){QMutexLocker stateLock(&stateMutex);if(externalPid){ProcessIdentity identity{externalPid,externalCreated,externalExe};if(sameProcess(identity)){auto pidFile=pathJoin(externalPrefix,"logs/nginx.pid");if(!QFileInfo::exists(pidFile)||QString::fromLatin1(readBytes(pidFile)).trimmed().toUInt()!=externalPid)fail("nginx主进程记录已变化，未发送停止请求");auto result=run(externalExe,{"-p",externalPrefix,"-s","quit"},QFileInfo(externalExe).absolutePath(),10000);if(result.code)fail("nginx正常停止请求失败："+decode(result.err));QElapsedTimer wait;wait.start();while(wait.elapsed()<12000&&sameProcess(identity))QThread::msleep(100);if(sameProcess(identity))fail("nginx未退出，请检查服务状态");}externalPid=0;externalCreated=0;externalExe.clear();externalPrefix.clear();boundPorts.clear();reused=false;port=0;return;}if(reused&&portOpen(port))fail("中央服务由其他启动器提供，请在对应启动器停止");QMetaObject::invokeMethod(host,[&]{for(auto extra:extraServers)delete extra;extraServers.clear();delete server;server=nullptr;},Qt::BlockingQueuedConnection);boundPorts.clear();reused=false;port=0;}
QString CentralService::socketLibraryPath()const{QMutexLocker stateLock(&stateMutex);return server?server->libraryPath():QString();}
quint32 CentralService::socketLibraryVersion()const{QMutexLocker stateLock(&stateMutex);return server?server->version():0;}
bool CentralService::running()const{QMutexLocker stateLock(&stateMutex);if(reused)return portOpen(port);return server!=nullptr;}
}
