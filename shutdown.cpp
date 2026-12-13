#include "shutdown.h"
#include <memory>
#include <vector>

namespace jl {
namespace {
struct Pending {
 ProcessIdentity identity;HANDLE handle=nullptr;QSet<quintptr> initialDialogs,sentClose,clicked;
 ~Pending(){if(handle)CloseHandle(handle);}
};
bool dialogClass(const QString &name){return name=="#32770"||name=="TMessageForm";}
QString caption(HWND window){
 wchar_t buffer[2048]{};DWORD_PTR result=0;
 if(!SendMessageTimeoutW(window,WM_GETTEXT,2048,reinterpret_cast<LPARAM>(buffer),SMTO_ABORTIFHUNG|SMTO_BLOCK,150,&result))return {};
 return QString::fromWCharArray(buffer);
}
QString buttonName(QString name){
 name.remove('&');name=name.trimmed().toLower();
 name.remove(QRegularExpression("[（(][a-z][）)]$"));return name.trimmed();
}
HWND closeConfirmation(const WindowInfo &dialog,DWORD pid,bool appearedAfterRequest){
 if(!dialog.visible||!dialog.enabled||!dialogClass(dialog.type))return nullptr;
 QString text=dialog.text;QVector<HWND> positive;bool no=false,cancel=false;
 for(const auto &child:windows(pid,dialog.handle)){
  if(!child.visible)continue;
  auto value=caption(child.handle);text+='\n'+value;
  if(!child.enabled||!QStringList{"Button","TButton","TBitBtn"}.contains(child.type))continue;
  auto label=buttonName(value);
  if(QStringList{"yes","是","确定","ok","关闭"}.contains(label))positive<<child.handle;
  no|=QStringList{"no","否"}.contains(label);
  cancel|=QStringList{"cancel","取消"}.contains(label);
 }
 if(positive.size()!=1)return nullptr;
 const QRegularExpression closeText("关闭服务器|关闭服务端|停止服务器|退出程序|关闭程序|停止服务|结束程序|退出网关|关闭网关|确定退出|确认退出|确定关闭|确认关闭|是否(?:要)?退出|是否(?:要)?关闭|(?:close|stop|shut down).{0,24}(?:server|gateway)|exit.{0,16}(?:program|application)",QRegularExpression::CaseInsensitiveOption);
 if(closeText.match(text).hasMatch()&&(no||cancel||appearedAfterRequest))return positive.first();
 // The original gateway also uses an informational acknowledgement while
 // closing. Accept only a newly created, single-OK native message box.
 if(appearedAfterRequest&&dialog.type=="#32770"&&QStringList{"信息：","警告"}.contains(dialog.text)&&!no&&!cancel&&QStringList{"ok","确定"}.contains(buttonName(caption(positive.first()))))return positive.first();
 // Delphi's TLabel may be windowless. Only accept this exact dialog shape
 // when it appeared in the target process after our explicit close request.
 if(appearedAfterRequest&&dialog.type=="TMessageForm"&&dialog.text=="Confirm"&&no&&cancel&&buttonName(caption(positive.first()))=="yes")return positive.first();
 return nullptr;
}
bool mainWindow(const WindowInfo &window){
 if(dialogClass(window.type)||window.type=="TApplication"||window.text.isEmpty())return false;
 if(!(GetWindowLongPtrW(window.handle,GWL_STYLE)&WS_CAPTION))return false;
 auto owner=GetWindow(window.handle,GW_OWNER);
 if(!owner)return true;
 wchar_t type[128]{};GetClassNameW(owner,type,128);
 return QString::fromWCharArray(type)=="TApplication";
}
}

void closeEngineProcesses(const QVector<ProcessIdentity> &targets,const std::function<void(QString)> &status,int timeoutMs){
 std::vector<std::unique_ptr<Pending>> pending;
 for(const auto &identity:targets){
  auto p=std::make_unique<Pending>();p->identity=identity;
  p->handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,identity.pid);
  if(!p->handle){if(sameProcess(identity))fail("无法等待引擎退出："+identity.path);continue;}
  FILETIME created,exit,kernel,user;
  if(!GetProcessTimes(p->handle,&created,&exit,&kernel,&user))fail("无法核对关闭目标："+identity.path);
  if(((quint64(created.dwHighDateTime)<<32)|created.dwLowDateTime)!=identity.created)continue;
  for(const auto &w:windows(identity.pid))if(dialogClass(w.type))p->initialDialogs.insert(quintptr(w.handle));
  pending.push_back(std::move(p));
 }
 if(pending.empty())return;
 QElapsedTimer elapsed;elapsed.start();qint64 nextStatus=0;
 while(true){
  QStringList remaining;
  for(const auto &p:pending){
   auto wait=WaitForSingleObject(p->handle,0);
   if(wait==WAIT_OBJECT_0)continue;
   if(wait!=WAIT_TIMEOUT)fail("读取引擎退出状态失败："+p->identity.path);
   remaining<<QFileInfo(p->identity.path).fileName()+" (PID "+QString::number(p->identity.pid)+")";
   auto views=windows(p->identity.pid);bool modal=false;
   for(const auto &w:views){
    if(!w.visible||!dialogClass(w.type))continue;
    modal=true;
    auto button=closeConfirmation(w,p->identity.pid,!p->sentClose.isEmpty()&&!p->initialDialogs.contains(quintptr(w.handle)));
    if(!button||p->clicked.contains(quintptr(w.handle)))continue;
    DWORD owner=0;GetWindowThreadProcessId(button,&owner);
    if(owner!=p->identity.pid||!sameProcess(p->identity))continue;
    // Deliver the verified button's command asynchronously. BM_CLICK can
    // silently do nothing for an inactive native dialog. Never retry a
    // submitted command while its handler may still be saving data.
    wchar_t buttonClass[128]{};GetClassNameW(button,buttonClass,128);
    if(QString::fromWCharArray(buttonClass).startsWith('T')){
     // Delphi buttons in the original are activated through mouse messages.
     if(!PostMessageW(button,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,5))||!PostMessageW(button,WM_LBUTTONUP,0,MAKELPARAM(5,5)))fail("发送关闭确认失败");
    }else{
     const int control=GetDlgCtrlID(button);
     if(control<=0||GetParent(button)!=w.handle)continue;
     if(!PostMessageW(w.handle,WM_COMMAND,MAKEWPARAM(control,BN_CLICKED),reinterpret_cast<LPARAM>(button)))fail("发送关闭确认失败");
    }
    p->clicked.insert(quintptr(w.handle));
    status(QFileInfo(p->identity.path).fileName()+"：已确认正常关闭，等待保存和退出");
   }
   // A modeless companion panel can use #32770 as well. An enabled engine
   // window must still receive WM_CLOSE; a true modal dialog disables it.
   if(modal){bool enabledMain=false;for(const auto &w:views)enabledMain|=mainWindow(w)&&w.enabled;if(!enabledMain)continue;}
   // A gateway can retain its hidden bootstrap next to the visible business
   // window. Close the visible window first, and never switch to the bootstrap
   // after that window disappears while the process is still saving/exiting.
   // Engines with only a hidden main window still receive a normal close.
   if(!p->sentClose.isEmpty())continue;
   bool visibleMain=false;
   for(const auto &w:views)visibleMain|=mainWindow(w)&&w.visible;
   for(const auto &w:views){
    if(!mainWindow(w)||!w.enabled||(visibleMain&&!w.visible))continue;
    if(!sameProcess(p->identity))continue;
    if(!PostMessageW(w.handle,WM_CLOSE,0,0))fail("发送正常关闭请求失败："+p->identity.path);
    p->sentClose.insert(quintptr(w.handle));
   }
  }
  if(remaining.isEmpty())return;
  if(elapsed.elapsed()>=timeoutMs)fail("正常关闭未完成，已保留进程；请检查未处理的确认框或保存状态："+remaining.join("、"));
  if(elapsed.elapsed()>=nextStatus){status("正在正常关闭："+remaining.join("、")+QString("；已等待 %1 秒").arg(elapsed.elapsed()/1000));nextStatus=elapsed.elapsed()+5000;}
  QThread::msleep(100);
 }
}

bool requestProcessTermination(HANDLE process,const std::function<bool()> &request,DWORD timeoutMs){
 const auto initial=WaitForSingleObject(process,0);
 if(initial==WAIT_OBJECT_0)return true;
 if(initial!=WAIT_TIMEOUT)return false;
 // A parent can release its child between this check and TerminateProcess.
 // The termination request may then fail although the process is exiting.
 request();
 return WaitForSingleObject(process,timeoutMs)==WAIT_OBJECT_0;
}

void stopEngineSequence(const std::function<void(const QString&)> &stop,const std::function<bool(const QString&)> &running){
 QStringList failures;
 auto attempt=[&](const QString &key){try{stop(key);}catch(const std::exception &e){failures<<errorText(e);}};
 attempt("pangu");attempt("m2");
 if(running("m2")){
  failures<<"M2 尚未退出，已保留 DBServer、ItemLogServer 和其余服务，避免中断保存";
  fail(failures.join('\n'));
 }
 for(auto key:{"lg","gg","itemlog","db"})attempt(key);
 if(!failures.isEmpty())fail(failures.join('\n'));
}
}
