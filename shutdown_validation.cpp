#include "shutdown.h"
#include <QtWidgets>
#include <memory>

namespace jl {
namespace {
QString fixtureMode,fixtureDirectory;
HWND fixtureMain=nullptr;
std::unique_ptr<QTcpServer> fixtureGate;
void saved(){
 if(fixtureMode=="slow")Sleep(13000);
 writeBytes(pathJoin(fixtureDirectory,"saved"),"saved before exit");
 if(fixtureMain)DestroyWindow(fixtureMain);
 if(fixtureMode=="dual-main-linger")return;
 PostQuitMessage(0);
}
LRESULT CALLBACK bootstrapProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_CLOSE){writeBytes(pathJoin(fixtureDirectory,"bootstrap-closed"),"unexpected hidden bootstrap close");DestroyWindow(w);return 0;}
 return DefWindowProcW(w,m,a,b);
}
LRESULT CALLBACK moveDialog(int code,WPARAM w,LPARAM l){
 if(code==HCBT_ACTIVATE)SetWindowPos(reinterpret_cast<HWND>(w),nullptr,-30000,-30000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
 return CallNextHookEx(nullptr,code,w,l);
}
LRESULT CALLBACK fixtureProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_COMMAND&&LOWORD(a)==1002&&fixtureMode=="gateway2"){
  auto port=readBytes(pathJoin(fixtureDirectory,"gate-port")).trimmed().toUShort();
  fixtureGate=std::make_unique<QTcpServer>();
  if(fixtureGate->listen(QHostAddress::LocalHost,port)){
   writeBytes(pathJoin(fixtureDirectory,"gate-started"),"started");
   SetWindowTextW(GetDlgItem(w,1002),L"停止网关");
  }
  return 0;
 }
 if(m==WM_CLOSE){SetTimer(w,1,200,nullptr);return 0;}
 if(m==WM_TIMER){
  KillTimer(w,1);
  if(fixtureMode=="delphi"){
   auto dialog=CreateWindowExW(0,L"TMessageForm",L"Confirm",WS_OVERLAPPED|WS_CAPTION|WS_VISIBLE,-30000,-30000,300,150,w,nullptr,GetModuleHandleW(nullptr),nullptr);
   for(int i=0;i<3;++i)CreateWindowExW(0,L"TButton",i==0?L"&Yes":i==1?L"&No":L"Cancel",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,10+i*90,50,80,25,dialog,reinterpret_cast<HMENU>(INT_PTR(i+1)),GetModuleHandleW(nullptr),nullptr);
   EnableWindow(w,FALSE);return 0;
  }
  auto hook=SetWindowsHookExW(WH_CBT,moveDialog,nullptr,GetCurrentThreadId());
  const bool unknown=fixtureMode=="unknown",info=fixtureMode=="info";
  const bool gatewayConfirm=fixtureMode=="gateway-confirm";
  int result=MessageBoxW(w,unknown?L"删除所有角色？":info?L"网关已经停止，请确认。":gatewayConfirm?L"服务器正在运行,是否要退出?":L"关闭服务器？(Yes = 关闭)",(info||gatewayConfirm)?L"信息：":L"Confirm",info?MB_OK:gatewayConfirm?MB_YESNO:MB_YESNOCANCEL);
  UnhookWindowsHookEx(hook);
  if(result==IDYES||result==IDOK)saved();
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==1){DestroyWindow(w);saved();return 0;}
 if(m==WM_DESTROY&&w==fixtureMain){if(fixtureMode!="dual-main-linger")PostQuitMessage(0);return 0;}
 return DefWindowProcW(w,m,a,b);
}
struct Child {
 QProcess process;ProcessIdentity identity;
 ~Child(){if(process.state()!=QProcess::NotRunning){process.kill();process.waitForFinished(5000);}}
};
bool removeStoppedFixture(QTemporaryDir &directory){
 const auto path=QDir::cleanPath(directory.path());QElapsedTimer timer;timer.start();
 do{
  for(const auto &p:processes())if(QDir::fromNativeSeparators(p.path).startsWith(path+'/',Qt::CaseInsensitive))return false;
  if(directory.remove())return true;
  QThread::msleep(100);
 }while(timer.elapsed()<5000);
 return false;
}
std::unique_ptr<Child> spawn(const QString &mode,const QString &directory,const QString &program=QCoreApplication::applicationFilePath()){
 auto child=std::make_unique<Child>();
 auto environment=QProcessEnvironment::systemEnvironment();environment.insert("QT_QPA_PLATFORM","offscreen");
 child->process.setProcessEnvironment(environment);
 child->process.setProgram(program);
 child->process.setArguments({"--shutdown-child",mode,directory});
 child->process.start();if(!child->process.waitForStarted(5000))fail("模拟进程启动失败");
 const auto marker=pathJoin(directory,"ready-"+mode);
 QElapsedTimer timer;timer.start();
 while(!QFileInfo::exists(marker)&&timer.elapsed()<5000)QThread::msleep(25);
 if(!QFileInfo::exists(marker))fail("模拟窗口未就绪");
 for(auto p:processes(program))if(p.pid==DWORD(child->process.processId()))child->identity=p;
 if(!child->identity.created)fail("无法取得模拟进程身份");
 return child;
}
}
int shutdownFixtureChild(const QStringList &args){
 int at=args.indexOf("--shutdown-child");if(at<0||at+2>=args.size())return 3;
 fixtureMode=args[at+1];fixtureDirectory=args[at+2];
 if(fixtureMode=="orphan"){
  writeBytes(pathJoin(fixtureDirectory,"ready-orphan"),"ready");
  for(int i=0;i<600;++i){if(QFileInfo::exists(pathJoin(fixtureDirectory,"release-orphan")))return 0;Sleep(100);}return 4;
 }
 if(fixtureMode=="wrapper"){
  qint64 pid=0;auto child=pathJoin(fixtureDirectory,"20261212GGService.vmp.exe");
  if(!QProcess::startDetached(child,{"--shutdown-child","orphan",fixtureDirectory},fixtureDirectory,&pid))return 11;
  writeBytes(pathJoin(fixtureDirectory,"orphan-pid"),QByteArray::number(pid));
 }
 if(fixtureMode=="helper"){
  writeBytes(pathJoin(fixtureDirectory,"ready-helper"),"ready");
  for(int i=0;i<450;++i){if(QFileInfo::exists(pathJoin(fixtureDirectory,"saved")))return 0;Sleep(100);}return 4;
 }
 WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=fixtureProc;wc.lpszClassName=L"JingLiangShutdownFixture";
 if(!RegisterClassW(&wc))return 5;
 wc.lpszClassName=L"TMessageForm";if(!RegisterClassW(&wc))return 6;
 WNDCLASSW button{};if(!GetClassInfoW(nullptr,L"BUTTON",&button))return 7;
 button.hInstance=wc.hInstance;button.lpszClassName=L"TButton";if(!RegisterClassW(&button))return 8;
 const wchar_t *mainClass=L"JingLiangShutdownFixture",*mainTitle=L"Fixture Engine";
 if(fixtureMode=="gateway2"){
  wc.lpszClassName=L"ZhanshenGatewayMainWindow";if(!RegisterClassW(&wc))return 10;
  mainClass=wc.lpszClassName;mainTitle=L"战神网关 · GameGate 2.0";
 }
 fixtureMain=CreateWindowExW(WS_EX_TOOLWINDOW,mainClass,mainTitle,WS_OVERLAPPEDWINDOW|(fixtureMode=="hidden"?0:WS_VISIBLE),-30000,-30000,350,180,nullptr,nullptr,wc.hInstance,nullptr);
 if(!fixtureMain)return 9;
 if(fixtureMode.startsWith("dual-main")){
  WNDCLASSW bootstrap{};bootstrap.hInstance=wc.hInstance;bootstrap.lpfnWndProc=bootstrapProc;bootstrap.lpszClassName=L"JingLiangHiddenBootstrap";
  if(!RegisterClassW(&bootstrap))return 12;
  if(!CreateWindowExW(WS_EX_TOOLWINDOW,bootstrap.lpszClassName,L"Hidden bootstrap",WS_OVERLAPPEDWINDOW,-30000,-30000,350,180,nullptr,nullptr,wc.hInstance,nullptr))return 13;
 }
 if(fixtureMode=="companion")CreateWindowExW(WS_EX_TOOLWINDOW,L"#32770",L"M2 companion",WS_OVERLAPPED|WS_CAPTION|WS_VISIBLE,-30000,-30000,200,100,nullptr,nullptr,wc.hInstance,nullptr);
 if(fixtureMode=="gateway2")CreateWindowExW(0,L"BUTTON",L"启动网关",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,10,30,100,25,fixtureMain,reinterpret_cast<HMENU>(INT_PTR(1002)),wc.hInstance,nullptr);
 writeBytes(pathJoin(fixtureDirectory,"ready-"+fixtureMode),"ready");
 MSG message;while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}return 0;
}
QJsonObject shutdownFixtureChecks(const QString &directory){
 QDir().mkpath(directory);QJsonArray checks;bool passed=true;
 auto record=[&](QString name,bool ok,QString detail={}){checks.append(QJsonObject{{"name",name},{"ok",ok},{"detail",detail}});passed&=ok;};
 for(auto mode:{QString("native"),QString("delphi"),QString("slow"),QString("unknown"),QString("info"),QString("companion"),QString("gateway-confirm"),QString("hidden"),QString("dual-main"),QString("dual-main-linger")}){
  QTemporaryDir temp(pathJoin(directory,"shutdown-XXXXXX"));if(!temp.isValid())fail("无法创建隔离目录");
  try{
   auto child=spawn(mode,temp.path());std::unique_ptr<Child> helper;
   QVector<ProcessIdentity> targets;
   if(mode=="delphi"){helper=spawn("helper",temp.path());targets<<helper->identity;}
   targets<<child->identity;QElapsedTimer time;time.start();bool timedOut=false;QString message;
   try{closeEngineProcesses(targets,[](QString){},(mode=="unknown"||mode=="dual-main-linger")?1700:25000);}catch(const std::exception &e){timedOut=true;message=errorText(e);}
   const bool didSave=QFileInfo::exists(pathJoin(temp.path(),"saved"));
   bool ok=mode=="unknown"?(timedOut&&sameProcess(child->identity)&&!didSave):(!timedOut&&!sameProcess(child->identity)&&didSave);
   if(mode=="dual-main-linger")ok=timedOut&&sameProcess(child->identity)&&didSave;
   if(mode.startsWith("dual-main")){
    const bool bootstrapClosed=QFileInfo::exists(pathJoin(temp.path(),"bootstrap-closed"));
    ok&=!bootstrapClosed;message+=QString("; hidden bootstrap close received=%1").arg(bootstrapClosed);
   }
   if(helper)ok&=!sameProcess(helper->identity);
   if(mode=="slow")ok&=time.elapsed()>=13000;
   record(mode,ok,message);child.reset();helper.reset();
  }catch(const std::exception &e){record(mode,false,errorText(e));}
  const auto temporaryPath=temp.path();const bool removed=temp.remove();record(mode+" cleanup",removed&&!QFileInfo::exists(temporaryPath));
 }
 QStringList calls;
 {
  QTemporaryDir temp(pathJoin(directory,"force-race-XXXXXX"));
  if(!temp.isValid())fail("无法创建退出竞态隔离目录");
  auto child=spawn("helper",temp.path());
  HANDLE handle=OpenProcess(SYNCHRONIZE,FALSE,child->identity.pid);
  if(!handle)fail("无法等待退出竞态模拟进程");
  const bool refused=requestProcessTermination(handle,[]{return false;},50);
  record("refused termination never reports a live process as stopped",!refused&&sameProcess(child->identity));
  const bool raced=requestProcessTermination(handle,[&]{writeBytes(pathJoin(temp.path(),"saved"),"parent released child");return false;},5000);
  record("failed termination request accepts independently completed exit",raced&&!sameProcess(child->identity));
  bool requested=false;
  record("already exited process does not request termination again",requestProcessTermination(handle,[&]{requested=true;return false;},50)&&!requested);
  CloseHandle(handle);child.reset();auto path=temp.path();record("force race cleanup",temp.remove()&&!QFileInfo::exists(path));
 }
 stopEngineSequence([&](const QString &key){calls<<key;},[](const QString&){return false;});
 record("original shutdown order; central retained",calls==QStringList{"pangu","m2","lg","gg","itemlog","db"},calls.join(" -> "));
 calls.clear();bool failed=false;
 try{stopEngineSequence([&](const QString &key){calls<<key;if(key=="m2")fail("simulated save still running");},[](const QString &key){return key=="m2";});}catch(...){failed=true;}
 record("M2 save failure preserves database and logs",failed&&calls==QStringList{"pangu","m2"},calls.join(" -> "));
 {
  QTemporaryDir temp(pathJoin(directory,"gateway-XXXXXX"));
  if(!temp.isValid())fail("无法创建网关测试目录");
  QTcpServer probe;if(!probe.listen(QHostAddress::LocalHost,0))fail("无法获取网关测试端口");
  auto port=probe.serverPort();probe.close();
  writeBytes(pathJoin(temp.path(),"gate-port"),QByteArray::number(port));
  auto child=spawn("gateway2",temp.path());
  Environment env(temp.path());env.ggOverride=QCoreApplication::applicationFilePath();
  IniDoc config(env.cfig());config.set("config","GameGatePort",QString::number(port));config.save();
  ProcessManager manager(env);
  record("new gateway defers connection until M2 is ready",!manager.startGameGate(true)&&manager.gameGateWaitsForM2&&!QFileInfo::exists(pathJoin(temp.path(),"gate-started")));
  const bool started=manager.startGameGate();const int listening=tcpConnections(child->identity.pid,port,true);
  // The listener is created before the fixture writes its evidence file.
  // File publication can lag behind the actual readiness observed above.
  QElapsedTimer markerWait;markerWait.start();
  while(!QFileInfo::exists(pathJoin(temp.path(),"gate-started"))&&sameProcess(child->identity)&&markerWait.elapsed()<5000)QThread::msleep(25);
  const bool marker=QFileInfo::exists(pathJoin(temp.path(),"gate-started"));
  record("new gateway start command waits for its own listener",started&&listening>0&&marker,QString("started=%1 listener=%2 marker=%3 marker_wait_ms=%4").arg(started).arg(listening).arg(marker).arg(markerWait.elapsed()));
  closeEngineProcesses({child->identity},[](QString){},25000);
  record("new gateway normal exit releases listener",!sameProcess(child->identity)&&!portOpen(port)&&QFileInfo::exists(pathJoin(temp.path(),"saved")));
  child.reset();auto path=temp.path();record("new gateway cleanup",temp.remove()&&!QFileInfo::exists(path));
 }
 // A missing central service must reject before touching MySQL or any EXE.
 {
  QTemporaryDir temp(pathJoin(directory,"gateway-wrapper-XXXXXX"));if(!temp.isValid())fail("无法创建包装网关测试目录");
  auto root=pathJoin(temp.path(),"GGService.exe"),payload=pathJoin(temp.path(),"20261212GGService.vmp.exe");
  if(!QFile::copy(QCoreApplication::applicationFilePath(),root)||!QFile::copy(QCoreApplication::applicationFilePath(),payload))fail("无法创建自有网关模拟程序");
  auto wrapper=spawn("wrapper",temp.path(),root);Environment env(temp.path());env.ggOverride=root;ProcessManager manager(env);
  QElapsedTimer timer;timer.start();while(!QFileInfo::exists(pathJoin(temp.path(),"ready-orphan"))&&timer.elapsed()<5000)QThread::msleep(25);
  auto family=manager.matching("gg");record("gateway wrapper and verified payload are both tracked",family.size()==2);
  try{
   closeEngineProcesses({wrapper->identity},[](QString){},5000);
   record("gateway orphan remains tracked after wrapper exits",!sameProcess(wrapper->identity)&&manager.matching("gg").size()==1);
   manager.stop("gg",true);
   record("explicit force recovery terminates remembered orphan",manager.matching("gg").isEmpty());
  }catch(...){writeBytes(pathJoin(temp.path(),"release-orphan"),"release");throw;}
  writeBytes(pathJoin(temp.path(),"release-orphan"),"release");wrapper.reset();auto path=temp.path();record("gateway wrapper cleanup",removeStoppedFixture(temp)&&!QFileInfo::exists(path),path);
 }
 {
  QTemporaryDir temp(pathJoin(directory,"itemlog-cache-XXXXXX"));if(!temp.isValid())fail("无法创建日志缓存进程测试目录");
  Environment env(temp.path());QDir().mkpath(env.itemlogserver);
  auto cache=pathJoin(env.itemlogserver,"._cache_ItemLogServer.exe"),otherDirectory=pathJoin(temp.path(),"other-server");QDir().mkpath(otherDirectory);
  auto otherCache=pathJoin(otherDirectory,"._cache_ItemLogServer.exe");
  if(!QFile::copy(QCoreApplication::applicationFilePath(),cache)||!QFile::copy(QCoreApplication::applicationFilePath(),otherCache))fail("无法复制自有日志模拟程序");
  auto child=spawn("native",env.itemlogserver,cache),other=spawn("native",otherDirectory,otherCache);ProcessManager manager(env);
  auto found=manager.matching("itemlog");record("itemlog cache tracked only in selected server directory",found.size()==1&&found.first().pid==child->identity.pid);
  bool skipped=false;try{manager.start("itemlog");skipped=true;}catch(...){}
  record("running itemlog cache prevents duplicate original launch",skipped&&manager.matching("itemlog").size()==1);
  manager.stop("itemlog");record("normal itemlog stop closes owned cache and preserves other server",!sameProcess(child->identity)&&sameProcess(other->identity)&&QFileInfo::exists(pathJoin(env.itemlogserver,"saved")));
  child.reset();other.reset();auto path=temp.path();record("itemlog cache cleanup",removeStoppedFixture(temp)&&!QFileInfo::exists(path),path);
 }
 try{ProcessManager manager(Environment(pathJoin(directory,"absent-root")));manager.startAll();record("start requires service",false);}catch(const std::exception &e){record("start requires service",errorText(e).contains("服务未启动"),errorText(e));}
 return {{"ok",passed},{"checks",checks}};
}
}
