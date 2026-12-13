#include "engine_process.h"

namespace jl {
bool ProcessManager::startGameGate(bool beforeM2){
 gameGateWaitsForM2=false;
 QSet<quintptr> clicked;
 QElapsedTimer elapsed;elapsed.start();
 while(elapsed.elapsed()<15000){
  checkCancelled();
  for(const auto &p:matching("gg"))for(const auto &w:windows(p.pid)){
   if(w.text.contains("战神引擎-GameGate"))return true;
   if(!w.visible||!w.enabled)continue;
   const bool login=w.type=="WTWindow"&&w.text.contains("战神网关");
   const bool gateway=w.type=="ZhanshenGatewayMainWindow"&&w.text=="战神网关 · GameGate 2.0";
   // This gateway exits its connection attempt when GameServer is not yet
   // listening. Keep EXE launch order, then activate it after M2 is ready.
   if(gateway&&beforeM2){gameGateWaitsForM2=true;return false;}
   const bool info=w.type=="#32770"&&w.text=="信息：";
   if(!login&&!gateway&&!info)continue;
   QVector<HWND> candidates;
   for(const auto &child:windows(p.pid,w.handle)){
    auto text=child.text; text.remove('&');
    if(child.type!="Button"||!child.visible||!child.enabled)continue;
    if((login&&text=="登陆")||(gateway&&text=="启动网关")||(info&&(text=="确定"||text.compare("OK",Qt::CaseInsensitive)==0)))candidates<<child.handle;
   }
   if(candidates.size()!=1||clicked.contains(quintptr(candidates.first())))continue;
   if(!sameProcess(p))continue;
   auto button=candidates.first();
   if(info){const int control=GetDlgCtrlID(button);if(control<=0||GetParent(button)!=w.handle)continue;if(!PostMessageW(w.handle,WM_COMMAND,MAKEWPARAM(control,BN_CLICKED),reinterpret_cast<LPARAM>(button)))fail("发送网关信息确认失败");}
   else if(gateway){const int control=GetDlgCtrlID(button);if(control<=0||GetParent(button)!=w.handle)continue;if(!PostMessageW(w.handle,WM_COMMAND,MAKEWPARAM(control,BN_CLICKED),reinterpret_cast<LPARAM>(button)))fail("发送网关启动请求失败");}
   else if(!PostMessageW(button,BM_CLICK,0,0))fail("发送网关登录请求失败");
   clicked.insert(quintptr(button));
  }
  const int port=env.config()["GameGatePort"].toString().toInt();
  for(const auto &p:matching("gg"))if(tcpConnections(p.pid,quint16(port),true)>0)return true;
  QThread::msleep(300);
 }
 return false;
}
}
