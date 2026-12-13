#include <winsock2.h>
#include "engine_process.h"
#include "shutdown.h"
#include <tlhelp32.h>
#include <iphlpapi.h>
#include <winsvc.h>
#include <memory>
namespace jl {
namespace {
struct Handle {HANDLE h=nullptr;explicit Handle(HANDLE h=nullptr):h(h){}~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}operator HANDLE()const{return h;}};
struct ServiceHandle {SC_HANDLE h=nullptr;explicit ServiceHandle(SC_HANDLE h=nullptr):h(h){}~ServiceHandle(){if(h)CloseServiceHandle(h);}operator SC_HANDLE()const{return h;}};
QString norm(QString p){return QDir::cleanPath(QDir::fromNativeSeparators(p)).toLower();}
QString globalIni(){return pathJoin(qEnvironmentVariable("WINDIR","C:/Windows"),"my.ini");}
QString serviceCommand(const Environment &e){return '"'+QDir::toNativeSeparators(e.mysqlTool("mysqld.exe"))+"\" MySQL";}
quint64 creation(HANDLE h){FILETIME a,b,c,d;if(!GetProcessTimes(h,&a,&b,&c,&d))return 0;return (quint64(a.dwHighDateTime)<<32)|a.dwLowDateTime;}
QString processPath(HANDLE h){wchar_t buf[32768];DWORD n=32768;if(!QueryFullProcessImageNameW(h,0,buf,&n))return {};return QString::fromWCharArray(buf,int(n));}
void serviceControl(DWORD code){ServiceHandle manager(OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT));ServiceHandle service(OpenServiceW(manager,L"MySQL",SERVICE_START|SERVICE_STOP|SERVICE_QUERY_STATUS));if(!service.h)fail("无法打开 MySQL 服务："+QString::number(GetLastError()));if(code==SERVICE_CONTROL_STOP){SERVICE_STATUS status;if(!ControlService(service,code,&status)&&GetLastError()!=ERROR_SERVICE_NOT_ACTIVE)fail("停止 MySQL 服务失败");}else if(!StartServiceW(service,0,nullptr)&&GetLastError()!=ERROR_SERVICE_ALREADY_RUNNING)fail("启动 MySQL 服务失败："+QString::number(GetLastError()));}
void setServicePath(const QString &p){ServiceHandle manager(OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT));ServiceHandle service(OpenServiceW(manager,L"MySQL",SERVICE_CHANGE_CONFIG));if(!service.h||!ChangeServiceConfigW(service,SERVICE_NO_CHANGE,SERVICE_AUTO_START,SERVICE_NO_CHANGE,reinterpret_cast<LPCWSTR>(p.utf16()),nullptr,nullptr,nullptr,nullptr,nullptr,nullptr))fail("更新 MySQL 服务路径失败："+QString::number(GetLastError()));}
bool mysqlIdle(){auto s=mysqlService();if(s.exists&&s.state!=SERVICE_STOPPED)return false;for(const auto &p:processes())if(QFileInfo(p.path).fileName().startsWith("mysqld",Qt::CaseInsensitive))return false;return !portOpen(3306);}
void ensureMysqlOwned(const Environment &e){if(processes(e.mysqlTool("mysqld.exe")).isEmpty())fail("3306 端口不属于当前服务端 MySQL");bool owned=false;for(const auto &p:processes(e.mysqlTool("mysqld.exe")))owned|=tcpConnections(p.pid,3306,true)>0;if(!owned)fail("当前服务端 MySQL 尚未监听 3306");}
}
QVector<ProcessIdentity> processes(const QString &exactPath){QVector<ProcessIdentity> out;Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));if(snap.h==INVALID_HANDLE_VALUE)fail("无法枚举进程");PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);if(Process32FirstW(snap,&entry))do{Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ProcessID));if(!h.h)continue;auto path=processPath(h);if(path.isEmpty()||(!exactPath.isEmpty()&&norm(path)!=norm(QFileInfo(exactPath).absoluteFilePath())))continue;out.push_back({entry.th32ProcessID,creation(h),path,entry.th32ParentProcessID});}while(Process32NextW(snap,&entry));return out;}
bool sameProcess(const ProcessIdentity &p){Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,p.pid));return h.h&&WaitForSingleObject(h,0)==WAIT_TIMEOUT&&p.created&&creation(h)==p.created&&norm(processPath(h))==norm(p.path);}
namespace {
struct WindowEnumContext {DWORD pid;QVector<WindowInfo> result;};
BOOL CALLBACK collectWindows(HWND w,LPARAM param){auto &ctx=*reinterpret_cast<WindowEnumContext*>(param);DWORD owner=0;GetWindowThreadProcessId(w,&owner);if(owner!=ctx.pid)return TRUE;wchar_t type[256],text[4096];GetClassNameW(w,type,256);GetWindowTextW(w,text,4096);RECT r{};GetWindowRect(w,&r);ctx.result.push_back({w,QString::fromWCharArray(type),QString::fromWCharArray(text),bool(IsWindowVisible(w)),bool(IsWindowEnabled(w)),QRect(r.left,r.top,r.right-r.left,r.bottom-r.top)});return TRUE;}
}
QVector<WindowInfo> windows(DWORD pid,HWND parent){WindowEnumContext ctx{pid,{}};if(parent)EnumChildWindows(parent,collectWindows,reinterpret_cast<LPARAM>(&ctx));else EnumWindows(collectWindows,reinterpret_cast<LPARAM>(&ctx));return ctx.result;}

bool clickWindow(HWND w){DWORD_PTR result=0;return SendMessageTimeoutW(w,BM_CLICK,0,0,SMTO_ABORTIFHUNG,2000,&result)!=0;}
int tcpConnections(DWORD pid,quint16 port,bool listening){ULONG size=0;auto status=GetExtendedTcpTable(nullptr,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_ALL,0);if(status!=ERROR_INSUFFICIENT_BUFFER)return 0;QByteArray bytes(int(size),0);status=GetExtendedTcpTable(bytes.data(),&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_ALL,0);if(status!=NO_ERROR)return 0;auto *table=reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(bytes.data());int count=0;for(DWORD i=0;i<table->dwNumEntries;++i){const auto &r=table->table[i];auto raw=listening?r.dwLocalPort:r.dwRemotePort;quint16 p=quint16(((raw&0xff)<<8)|((raw>>8)&0xff));if(r.dwOwningPid==pid&&p==port&&r.dwState==DWORD(listening?MIB_TCP_STATE_LISTEN:MIB_TCP_STATE_ESTAB))++count;}return count;}
bool processHung(DWORD pid){for(const auto &w:windows(pid))if(w.visible&&IsHungAppWindow(w.handle))return true;return false;}
ProcessIdentity launchProgram(const QString &exe,const QStringList &args,bool visible){if(!QFileInfo(exe).isFile())fail("程序不存在："+exe);auto existing=processes(exe);if(!existing.isEmpty())return existing.first();QProcess p;p.setProgram(exe);p.setArguments(args);p.setWorkingDirectory(QFileInfo(exe).absolutePath());p.setCreateProcessArgumentsModifier([visible](QProcess::CreateProcessArguments *a){a->flags|=CREATE_NEW_PROCESS_GROUP;a->inheritHandles=false;a->startupInfo->dwFlags&=~STARTF_USESTDHANDLES;a->startupInfo->hStdInput=nullptr;a->startupInfo->hStdOutput=nullptr;a->startupInfo->hStdError=nullptr;if(!visible){a->flags|=CREATE_NO_WINDOW;a->startupInfo->dwFlags|=STARTF_USESHOWWINDOW;a->startupInfo->wShowWindow=SW_HIDE;}});qint64 pid=0;if(!p.startDetached(&pid))fail("启动失败："+exe+" "+p.errorString());for(int i=0;i<10;++i){for(const auto &identity:processes(exe))if(identity.pid==DWORD(pid))return identity;QThread::msleep(50);}fail("程序启动后已退出："+exe);}
ServiceInfo mysqlService(){ServiceHandle manager(OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT));if(!manager.h)fail("无法读取 Windows 服务");ServiceHandle service(OpenServiceW(manager,L"MySQL",SERVICE_QUERY_CONFIG|SERVICE_QUERY_STATUS));if(!service.h){if(GetLastError()==ERROR_SERVICE_DOES_NOT_EXIST)return {};fail("无法读取 MySQL 服务："+QString::number(GetLastError()));}DWORD needed=0;QueryServiceConfigW(service,nullptr,0,&needed);QByteArray b(int(needed),0);if(!needed||!QueryServiceConfigW(service,reinterpret_cast<QUERY_SERVICE_CONFIGW*>(b.data()),needed,&needed))fail("无法读取 MySQL 服务路径");SERVICE_STATUS_PROCESS state{};if(!QueryServiceStatusEx(service,SC_STATUS_PROCESS_INFO,reinterpret_cast<LPBYTE>(&state),sizeof(state),&needed))fail("无法读取 MySQL 服务状态");return {true,state.dwCurrentState,QString::fromWCharArray(reinterpret_cast<QUERY_SERVICE_CONFIGW*>(b.data())->lpBinaryPathName)};}
bool mysqlServiceOwned(const Environment &e,const ServiceInfo &s){auto m=QRegularExpression("^\\s*(?:\"([^\"]+)\"|(.+?mysqld(?:\\.exe)?))(?=\\s|$)",QRegularExpression::CaseInsensitiveOption).match(s.binary);if(!m.hasMatch())return false;auto p=m.captured(1).isEmpty()?m.captured(2):m.captured(1);if(!p.endsWith(".exe",Qt::CaseInsensitive))p+=".exe";return norm(QFileInfo(p).canonicalFilePath())==norm(QFileInfo(e.mysqlTool("mysqld.exe")).canonicalFilePath())&&!QFileInfo(p).canonicalFilePath().isEmpty();}
bool mysqlConfigMatches(const Environment &e){IniDoc d(globalIni());return norm(d.get("mysqld","basedir").remove('"'))==norm(e.mysql)&&norm(d.get("mysqld","datadir").remove('"'))==norm(pathJoin(e.mysql,"data"));}
QMap<QString,QByteArray> mysqlConfigurationFiles(const Environment &e,const QString &systemIni){
 QMap<QString,QByteArray> files;
 const auto base=QDir::toNativeSeparators(e.mysql)+"\\";
 auto patch=[&](IniDoc &doc){doc.set("mysqld","basedir",base);doc.set("mysqld","datadir",base+"data\\");return doc.serialized();};
 IniDoc system(":/resources/mysql-default.ini");files[systemIni]=patch(system);
 const auto local=pathJoin(e.mysql,"my.ini");
 if(QFileInfo::exists(local)){IniDoc doc(local);files[local]=patch(doc);}
 return files;
}
static void applyMysqlConfiguration(const Environment &e,const ServiceInfo *relocate){
 if(!mysqlIdle())fail("数据库仍在运行，不能修改 MySQL 配置");
 checkedPath(e.root,e.mysqlTool("mysqld.exe"),true);
 auto system=checkedPath(e.root,pathJoin(e.mysql,"data/mysql"),true);
 if(QDir(system).entryList(QDir::Files).isEmpty())fail("当前服务端缺少 MySQL 系统库");
 checkedPath(e.root,pathJoin(e.mysql,"my.ini"));
 checkedPath(QFileInfo(globalIni()).absolutePath(),globalIni());
 auto files=mysqlConfigurationFiles(e,globalIni());QMap<QString,QByteArray> before;QSet<QString> existed;
 for(auto it=files.begin();it!=files.end();){if(QFileInfo::exists(it.key())){existed.insert(it.key());before[it.key()]=readBytes(it.key());if(before[it.key()]==it.value()){it=files.erase(it);continue;}}++it;}
 if(files.isEmpty()&&!relocate)return;
 const auto backup=uniqueDirectory(checkedPath(e.root,pathJoin(e.root,"backups")),"mysql-config-");QJsonArray entries;int index=0;
 for(auto it=files.cbegin();it!=files.cend();++it){auto name=QString::number(index++)+"-my.ini";if(existed.contains(it.key()))writeBytes(pathJoin(backup,name),before[it.key()]);entries.append(QJsonObject{{"path",it.key()},{"existed",existed.contains(it.key())},{"backup",name}});}
 writeBytes(pathJoin(backup,"files.json"),QJsonDocument(entries).toJson());QStringList changed;bool serviceChanged=false;
 if(relocate)writeBytes(pathJoin(backup,"service-path.txt"),relocate->binary.toUtf8());
 auto checkService=[&]{if(relocate){auto current=mysqlService();if(!current.exists||current.state!=SERVICE_STOPPED||current.binary!=relocate->binary)fail("MySQL 服务配置发生变化，迁移中止");}};
 try{
  if(!mysqlIdle())fail("数据库状态发生变化，配置更新中止");
  checkService();
  for(auto it=files.cbegin();it!=files.cend();++it){checkedPath(it.key()==globalIni()?QFileInfo(globalIni()).absolutePath():e.root,it.key());if(QFileInfo::exists(it.key())!=existed.contains(it.key())||(existed.contains(it.key())&&readBytes(it.key())!=before[it.key()]))fail("配置已被其他程序修改："+it.key());writeBytes(it.key(),it.value());changed<<it.key();}
  if(!mysqlConfigMatches(e))fail("MySQL 配置路径复核失败");
  if(relocate){if(!mysqlIdle())fail("数据库状态发生变化，服务路径迁移中止");checkService();serviceChanged=true;setServicePath(serviceCommand(e));if(!mysqlServiceOwned(e,mysqlService()))fail("MySQL 服务路径复核失败");}
 }
 catch(const std::exception &error){auto reason=errorText(error);if(serviceChanged)try{auto current=mysqlService();if(!current.exists||current.state!=SERVICE_STOPPED)fail("服务状态已变化，保留现场");if(current.binary!=relocate->binary){if(current.binary!=serviceCommand(e))fail("服务路径发生外部改动，保留现场");setServicePath(relocate->binary);}}catch(const std::exception &ex){reason+="；服务路径回退失败："+errorText(ex);}for(auto it=changed.crbegin();it!=changed.crend();++it)try{if(!mysqlIdle())fail("数据库已启动，保留当前配置");checkedPath(*it==globalIni()?QFileInfo(globalIni()).absolutePath():e.root,*it,true);if(readBytes(*it)!=files[*it])fail("配置发生外部改动，保留现场");if(existed.contains(*it))writeBytes(*it,before[*it]);else if(!QFile::remove(*it))fail("无法移除本次新建配置");}catch(const std::exception &ex){reason+="；回退失败："+errorText(ex);}fail(reason+"；回退材料："+backup);}
 appendOperation("MySQL 配置已按当前服务端生成；回退材料："+backup);
}
void prepareMysqlConfiguration(const Environment &e){applyMysqlConfiguration(e,nullptr);}
void installMysql(const Environment &e){auto s=mysqlService();if(s.exists){if(!mysqlServiceOwned(e,s))fail("MySQL 服务属于其他目录，请先执行路径迁移");if(s.state==SERVICE_STOPPED){if(norm(s.binary)!=norm(serviceCommand(e)))relocateMysql(e);else prepareMysqlConfiguration(e);}return;}prepareMysqlConfiguration(e);auto result=run(e.mysqlTool("mysqld.exe"),{"--install","MySQL"},pathJoin(e.mysql,"bin"),60000);if(result.code)fail("注册 MySQL 服务失败："+decode(result.out+result.err));setServicePath(serviceCommand(e));if(!mysqlServiceOwned(e,mysqlService()))fail("MySQL 服务路径复核失败");}
void uninstallMysql(const Environment &e){auto s=mysqlService();if(!s.exists)return;if(!mysqlServiceOwned(e,s))fail("不能卸载其他目录的 MySQL 服务");if(s.state!=SERVICE_STOPPED)fail("请先停止 MySQL 服务");ServiceHandle manager(OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT));ServiceHandle service(OpenServiceW(manager,L"MySQL",DELETE));if(!service.h||!DeleteService(service))fail("卸载 MySQL 服务失败："+QString::number(GetLastError()));}
void relocateMysql(const Environment &e){auto original=mysqlService();if(!original.exists){installMysql(e);return;}applyMysqlConfiguration(e,&original);}
void startMysql(const Environment &e){static QMutex mutex;QMutexLocker lock(&mutex);if(portOpen(3306)){ensureMysqlOwned(e);return;}auto s=mysqlService();if(s.exists&&(!mysqlServiceOwned(e,s)||norm(s.binary)!=norm(serviceCommand(e)))){relocateMysql(e);s=mysqlService();}prepareMysqlConfiguration(e);if(!s.exists){try{installMysql(e);}catch(const std::exception &ex){appendOperation(errorText(ex));}s=mysqlService();}if(s.exists){if(!mysqlServiceOwned(e,s))fail("MySQL 服务路径已变化，启动中止");serviceControl(SERVICE_CONTROL_CONTINUE);}else launchProgram(e.mysqlTool("mysqld.exe"));for(int i=0;i<60;++i){if(portOpen(3306)){ensureMysqlOwned(e);return;}QThread::msleep(500);}fail("MySQL 启动后 30 秒内未就绪");}
void stopMysql(const Environment &e){auto s=mysqlService();if(!s.exists||s.state==SERVICE_STOPPED){if(!processes(e.mysqlTool("mysqld.exe")).isEmpty())fail("MySQL 由独立进程运行，请使用数据库正常关闭接口");return;}if(!mysqlServiceOwned(e,s))fail("不能停止其他目录的 MySQL 服务");serviceControl(SERVICE_CONTROL_STOP);for(int i=0;i<120;++i){if(mysqlService().state==SERVICE_STOPPED)return;QThread::msleep(500);}fail("MySQL 服务停止超时");}
ProcessManager::ProcessManager(Environment e,std::function<void(QString)> s,std::function<void(QString)> l):env(std::move(e)),status(std::move(s)),log(std::move(l)){if(!status)status=appendOperation;if(!log)log=appendOperation;}
QVector<ProcessIdentity> ProcessManager::matching(const QString &key)const{auto path=key=="pangu"?panguPath:env.exe(key);if(path.isEmpty())return {};if(key=="itemlog"){auto found=processes(path);found+=processes(pathJoin(QFileInfo(path).absolutePath(),"._cache_ItemLogServer.exe"));return found;}if(key!="gg")return processes(path);QMutexLocker lock(&gateMutex);gateFamily=gatewayFamily(processes(),path,gateFamily);return gateFamily;}
bool ProcessManager::running(const QString &key)const{return key=="nginx"?central.running():!matching(key).isEmpty();}
void ProcessManager::checkCancelled(){if(cancelled.load())fail("启动已取消");}
bool ProcessManager::waitPort(int port,int seconds){QElapsedTimer t;t.start();while(t.elapsed()<seconds*1000){checkCancelled();if(portOpen(quint16(port)))return true;QThread::msleep(300);}return false;}
void ProcessManager::start(const QString &key){checkCancelled();if(key=="nginx"){if(!central.start(env))fail("中央服务启动失败");return;}if(key=="itemlog"&&!matching(key).isEmpty()){log("ItemLogServer 已在运行");return;}auto p=launchProgram(env.exe(key),{},true);log(QFileInfo(p.path).fileName()+" 已启动，PID "+QString::number(p.pid));}
void ProcessManager::stop(const QString &key,bool force){
 if(key=="nginx"){central.stop();return;}
 auto list=matching(key);
 if(!force){closeEngineProcesses(list,status);if(!matching(key).isEmpty())fail(key+"：关闭期间仍有相关进程，已保留现场");status(key+"：已停止");return;}
 QStringList failures;
 for(const auto &p:list){
  Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE|PROCESS_TERMINATE,FALSE,p.pid));
  if(!h.h){if(sameProcess(p))failures<<"无法打开待结束程序："+p.path;continue;}
  if(creation(h)!=p.created||norm(processPath(h))!=norm(p.path))continue;
  DWORD error=0;
  if(!requestProcessTermination(h,[&]{if(TerminateProcess(h,1))return true;error=GetLastError();return false;},5000))
   failures<<QString("程序未退出：%1（系统错误 %2）").arg(p.path).arg(error);
 }
 if(!failures.isEmpty())fail(failures.join('\n'));
 if(!matching(key).isEmpty())fail(key+"：强制结束后仍有相关进程，请重新核对现场");
 status(key+"：已停止");
}
bool ProcessManager::startDatabaseEngine(){for(int i=0;i<50;++i){checkCancelled();if(portOpen(5100)&&portOpen(6000))return true;for(const auto &p:matching("db"))for(const auto &w:windows(p.pid)){if(w.type!="TForm1"||!w.visible)continue;QVector<WindowInfo> named,wide;for(auto c:windows(p.pid,w.handle)){if(!c.visible||!c.enabled||(c.type!="TButton"&&c.type!="TBitBtn"))continue;if(c.text.contains("START ENGINE",Qt::CaseInsensitive)||c.text.contains("启动引擎"))named<<c;if(c.rect.width()>=80&&c.rect.width()>c.rect.height()*1.4)wide<<c;}auto candidates=named.isEmpty()?wide:named;if(candidates.size()==1)return clickWindow(candidates.first().handle);}QThread::msleep(500);}return false;}
bool ProcessManager::startItemLogEngine(){auto count=[this](){int n=0;for(auto p:matching("itemlog"))n+=tcpConnections(p.pid,3306,false);return n;};if(count()>=2)return true;bool clicked=false;for(int i=0;i<40&&!clicked;++i){checkCancelled();for(auto p:matching("itemlog"))for(auto w:windows(p.pid)){if(!w.visible||w.type!="TForm1"||!w.text.contains("itemlog",Qt::CaseInsensitive))continue;QVector<WindowInfo> buttons;for(auto c:windows(p.pid,w.handle))if(c.visible&&c.enabled&&c.type=="TBitBtn")buttons<<c;if(buttons.size()>1)fail("ItemLogServer 有多个按钮，无法确定 START");if(buttons.size()==1)clicked=clickWindow(buttons.first().handle);}if(!clicked)QThread::msleep(500);}for(int i=0;i<24&&clicked;++i){checkCancelled();if(count()>=2)return true;QThread::msleep(500);}return false;}
void ProcessManager::prepareM2Monitor(){cursors.clear();if(running("m2"))return;QDir d(pathJoin(env.gs,"log"));for(const auto &info:d.entryInfoList({"*.log","*.txt"},QDir::Files))cursors[info.absoluteFilePath()]={info.size(),{},info.birthTime()};}
bool ProcessManager::m2Loaded(){
 for(const auto &p:matching("m2"))for(const auto &w:windows(p.pid))for(const auto &child:windows(p.pid,w.handle)){
  if(!child.type.contains("RichEdit",Qt::CaseInsensitive))continue;
  wchar_t buffer[65536]{};DWORD_PTR result=0;
  if(SendMessageTimeoutW(child.handle,WM_GETTEXT,65536,reinterpret_cast<LPARAM>(buffer),SMTO_ABORTIFHUNG|SMTO_BLOCK,250,&result)&&QString::fromWCharArray(buffer).contains("系统参数初始化完毕"))return true;
 }
 QDir d(pathJoin(env.gs,"log"));for(const auto &info:d.entryInfoList({"*.log","*.txt"},QDir::Files)){auto &c=cursors[info.absoluteFilePath()];if(info.size()<c.offset||info.birthTime()!=c.created){c.offset=0;c.tail.clear();c.created=info.birthTime();}QFile f(info.absoluteFilePath());if(!f.open(QIODevice::ReadOnly)||!f.seek(c.offset))continue;auto bytes=c.tail+f.read(262144);c.offset=f.pos();c.tail=bytes.right(256);for(auto codec:{"GBK","UTF-8"}){auto t=QTextCodec::codecForName(codec)->toUnicode(bytes);if(t.contains("系统参数初始化完毕")||t.contains("加载商城热销榜")||t.contains("载入商城热销商品列表"))return true;}}return false;}
bool ProcessManager::waitM2(){while(!cancelled.load()){if(!running("m2")){status("M2Server：已退出");return false;}if(m2Loaded())return true;QThread::msleep(500);}status("M2Server：监控已取消");return false;}
bool ProcessManager::startAll(const QString &pangu,const QString &eyeTool,bool resetCancellation){
 if(resetCancellation)cancelled=false;
 checkCancelled();
 if(!central.running())fail("服务未启动，请先点击启动服务");
 panguPath=pangu;
 start("db");startDatabaseEngine();
 if(!waitPort(5100,20))fail("DBServer 端口未就绪");
 status("DBServer：已启动");
 if(!waitPort(6000,15))log("DBServer 的 6000 端口尚未就绪");
 try{start("itemlog");status(startItemLogEngine()?"ItemLogServer：已启动":"ItemLogServer：已打开，尚未运行");}
 catch(const std::exception &e){status("ItemLogServer：启动失败");log(errorText(e));}
 start("lg");
 if(!waitPort(env.config()["LoginGatePort"].toString().toInt(),10))fail("LoginGate 端口未就绪");
 status("LoginGate：已启动");
 bool deferredGate=false;
 try{
  start("gg");
  if(startGameGate(true))status("GGService：已启动");
  else if(gameGateWaitsForM2){deferredGate=true;status("GGService：等待 M2 就绪");}
  else fail("GGService 尚未完成网关登录");
 }catch(const std::exception &e){status("GGService：启动失败");log(errorText(e));}
 prepareM2Monitor();start("m2");status("M2Server：加载中");
 if(!waitM2())return false;
 status("M2Server：启动完成");
 if(deferredGate){
  try{if(!startGameGate())fail("GGService 尚未完成网关启动");}
  catch(const std::exception &e){status("GGService：启动失败");log(errorText(e));}
 }
 if(!pangu.isEmpty()){
  try{launchProgram(pangu);status("盘古：已启动");}
  catch(const std::exception &e){status("盘古：启动失败");log(errorText(e));}
 }
 if(!eyeTool.isEmpty()){launchProgram(eyeTool);status("眼神程序：已启动");}
 bool gateListening=false;
 const auto gatePort=quint16(env.config()["GameGatePort"].toString().toInt());
 for(const auto &p:matching("gg"))gateListening|=tcpConnections(p.pid,gatePort,true)>0;
 status(gateListening?"GGService：已启动":"GGService：尚未就绪，请检查网关登录");
 return true;
}
void ProcessManager::stopAll(bool force,bool database){cancelled=true;stopEngineSequence([this,force](const QString &key){stop(key,force);},[this](const QString &key){return running(key);});if(database)stopMysql(env);}
}
