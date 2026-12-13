#include "window.h"
namespace jl {
void LauncherWindow::initializeDatabase(){
 if((validation&&!validationMysql)||!env.valid())return;
 if(taskActive()){QTimer::singleShot(500,this,[this]{initializeDatabase();});return;}
 const auto e=env;const auto pwd=password();const auto simulate=validationMysql;
 mainJob(DatabaseTask,[e,pwd,simulate]{if(simulate)return simulate();startMysql(e);Database db(pwd,"mir3");db.query("SELECT 1");return QString("[MySQL]服务启动成功。");},[this](QString result){mergeMultiAvailable=true;syncMergeButtons();programStatus(result);});
}
std::function<void()> LauncherWindow::holdControls(QObject *trigger,int fallback){
 int id=trigger?trigger->property("referenceId").toInt():fallback;
 if(!id)id=fallback;
 QVector<int> ids;
 if(id==730||id==740)ids={730,740};
 else if(QVector<int>{1370,1380,1390,2210}.contains(id))ids={1370,1380,1390,2210};
 else if(QVector<int>{610,690,700,710,850,860,870,880,910,2690,2770,2930,2940,3020,3110,3260,3270,3380,3390,3500,3510,3520,3530,4000}.contains(id))ids={id};
 QVector<QPair<QPointer<QWidget>,bool>> before;
 for(int target:ids)if(auto widget=findChild<QWidget*>("reference_"+QString::number(target))){before.push_back({widget,widget->isEnabled()});widget->setProperty("taskHeld",true);widget->setEnabled(false);}
 return [this,before]{for(auto entry:before)if(entry.first){entry.first->setProperty("taskHeld",false);entry.first->setEnabled(entry.second);}syncMergeButtons();};
}
// Native initialization, radio events, and the MySQL-ready callback each write
// different button states. Keep those states separate from temporary task locks.
void LauncherWindow::syncMergeButtons(){
 if(!singleAccount)return;
 for(int id:{3500,3510,3520,3530})if(auto b=findChild<QPushButton*>("reference_"+QString::number(id)))
  b->setEnabled((id>=3520?mergeSingleAvailable:mergeMultiAvailable)&&!b->property("taskHeld").toBool());
}
bool LauncherWindow::canMainTask(MainTask task){
 if(task==Stop&&pendingStop&&!mainTasks.contains(Start))return true;
 if(busy||playersBusy){log("当前操作尚未结束");return false;}
 for(auto grid:grids)if(grid->busy){log("数据操作进行中");return false;}
 for(auto check:busyChecks)if(check()){log("后台任务进行中");return false;}
 for(auto panel:logPanels)if(panel->busy){log("日志查询或导出进行中");return false;}
 if(mainTasks.contains(task)){log("该操作正在进行中");return false;}
 // Keep independent inspection and service controls responsive. File/database
 // changes and engine operations that share configuration are serialized.
 auto changes=[](MainTask t){return t==DatabaseTask||t==Configuration;};
 for(auto active:mainTasks){
  if(task==Inspect||active==Inspect)continue;
  if(changes(task)||changes(active)||
     ((task==Start||task==Stop||task==Gate)&&(active==Start||active==Stop||active==Gate))){
   log("相关操作尚未结束，请等待完成后重试");return false;
  }
 }
 return true;
}
void LauncherWindow::syncMainButtons(){
 const bool service=mainTasks.contains(Service),starting=mainTasks.contains(Start);
 const bool stopping=mainTasks.contains(Stop)||pendingStop;
 centralButton->setEnabled(!service);
 centralButton->setText(service&&!serviceReady?"启动中":serviceReady?"停止服务":"启动服务");
 if(auto start=findChild<QPushButton*>("reference_830")){
  start->setEnabled(serviceReady&&!starting&&!stopping);
  start->setText(starting&&!stopping?"正在启动引擎":"一键启动引擎");
 }
 if(auto stop=findChild<QPushButton*>("reference_1310")){
  stop->setEnabled(!stopping);stop->setText(stopping?"正在关闭引擎":"一键关闭引擎");
 }
 if(cancelTask)cancelTask->setVisible(starting&&!stopping);
}
void LauncherWindow::finishMainTask(MainTask task){
 mainTasks.remove(task);
 if(task==Service)serviceReady=manager->central.running();
 if(task==Start&&pendingStop){
  const bool force=pendingStopForce;
  // The start worker has returned: shutdown can now safely use the manager.
  stopEngines(force);
  pendingStop=false;
 }
 syncMainButtons();
}
void LauncherWindow::mainJob(MainTask task,const std::function<QString()> &work,const std::function<void(QString)> &done){
 if(!canMainTask(task))return;
 auto restore=holdControls(sender());
 mainTasks.insert(task);syncMainButtons();
 background(this,work,[this,done](QString result){log(result);if(done)done(result);},
  [this,task](QString error){
   log("操作失败："+error);
   if(task==Start&&pendingStop)return;
   ReferenceMessageBox::warning(this,"操作失败",error);
  },[this,task,restore]{restore();finishMainTask(task);});
}
void LauncherWindow::stopEngines(bool force){
 mainJob(Stop,[this,force]{manager->stopAll(force);return QString("当前服务端引擎已停止");});
}
}
