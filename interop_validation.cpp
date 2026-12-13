#include "window.h"
#include "migration.h"

namespace jl {
QJsonObject mergeInteropChecks(const QString &requestFile){
 const auto input=QDir::cleanPath(QDir::fromNativeSeparators(QFileInfo(requestFile).absoluteFilePath()));
 QString stage;QByteArray owner;
 for(const auto &candidate:QStringList{"D:/JingLiangValidation/V8-whole-program-20261209","C:/JingLiangValidation/V8-whole-program-101-20261209"}){
  if(!input.startsWith(candidate+"/evidence/",Qt::CaseInsensitive))continue;
  stage=candidate;owner=candidate.startsWith("C:")?"JingLiang V8 whole-program 101 acceptance 2026-12-09":"JingLiang V8 whole-program acceptance 2026-12-09";break;
 }
 if(stage.isEmpty()||readBytes(pathJoin(stage,"task-owner.txt"))!=owner)fail("整程序验收目录归属不符");
 const auto request=readJson(checkedPath(stage,requestFile,true)).object();
 auto trace=[&](const QString &value){writeBytes(requestFile+".trace",value.toUtf8());};trace("request loaded");
 const auto root=pathJoin(stage,"game"),mode=request["mode"].toString(),action=request["action"].toString();
 if((mode!="single"&&mode!="multi")||(action!="export"&&action!="import"))fail("整程序验收请求无效");
 const auto package=checkedPath(pathJoin(stage,"packages"),request["path"].toString(),true);
 Environment env(root);Database db(env.password());
 trace("database connected");
 auto datadir=QDir::fromNativeSeparators(display(db.query("SELECT @@datadir").rows[0][0]));
 while(datadir.endsWith('/'))datadir.chop(1);
 if(datadir.compare(pathJoin(root,"mud2.0/MySQL/data"),Qt::CaseInsensitive)!=0)fail("数据库不是本轮测试副本");
 const auto previous=qgetenv("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());
 IniDoc config(env.cfig());config.set("config","mode",mode=="single"?"1":"0");config.save();
 LauncherWindow window(true);qputenv("TL_ROOT",previous);
 trace("window constructed");
 if(!window.enginesStopped())fail("整程序合区验收前须停止测试引擎");
 window.setAttribute(Qt::WA_DontShowOnScreen);window.show();window.tabs->setCurrentIndex(1);
 auto radio=window.findChild<QRadioButton*>(mode=="single"?"reference_3440":"reference_3430");
 auto folder=window.findChild<QLineEdit*>("reference_660");auto level=window.findChild<QSpinBox*>("reference_3560");
 const int id=action=="export"?(mode=="single"?3530:3510):(mode=="single"?3520:3500);
 auto button=window.findChild<QPushButton*>("reference_"+QString::number(id));
 if(!radio||!folder||!level||!button)fail("合区界面控件缺失");
 if(!radio->isChecked())fail("整程序验收启动模式不符");
 folder->setText(package);level->setValue(0);
 if(!button->isEnabled())fail("合区按钮状态错误");
 bool complete=false;QString failure;QJsonArray dialogs;QSet<QMessageBox*> seen;
 QTimer guard;QObject::connect(&guard,&QTimer::timeout,&window,[&]{
  for(auto widget:QApplication::topLevelWidgets())if(auto box=qobject_cast<QMessageBox*>(widget))if(box->isVisible()){
   if(!seen.contains(box)){seen.insert(box);dialogs.append(QJsonObject{{"title",box->windowTitle()},{"text",box->text()}});}
   if(box->windowTitle()=="确认合区")box->done(QMessageBox::Yes);
   else if(box->windowTitle()=="导出数据库完毕"||box->windowTitle()=="合并数据库完毕"){complete=true;box->accept();}
   else{failure=box->text();box->reject();}
  }
 });guard.start(10);trace("before button click");button->click();trace("button clicked");
 QElapsedTimer timer;timer.start();
 while((!complete||window.taskActive())&&failure.isEmpty()&&timer.elapsed()<120000){QApplication::processEvents();QThread::msleep(10);}
 // Do not destroy a window while its worker still holds the captured pointer.
 while(window.taskActive()){QApplication::processEvents();QThread::msleep(10);}
 guard.stop();trace("button workflow ended");QJsonObject counts;
 auto observed=migrationSnapshot(db,mergeTables());
 for(auto it=observed.begin();it!=observed.end();++it)counts[it.key()]=it->rows.size();
 if(complete){
  if(mode=="single")observed["account.normal"].rows.clear();
  else{
   // A live target may legitimately retain accounts whose source roles failed.
   // Check all account identities, then validate the role-bearing projection.
   QSet<QByteArray> ids,logins,roleAccounts;QVector<Record> linked;
   for(const auto &row:observed["mir3.user_index"].rows)roleAccounts.insert(recordGet(row,"PTID").toByteArray());
   for(const auto &row:observed["account.normal"].rows){
    auto id=recordGet(row,"pt_id").toByteArray(),login=recordGet(row,"uid").toByteArray();
    if(ids.contains(id)||logins.contains(login))fail("验收目标存在重复账号标识");
    ids.insert(id);logins.insert(login);if(roleAccounts.contains(id))linked<<row;
   }
   observed["account.normal"].rows=linked;
   for(auto table:{"mir3.user_storage","gamedata.ybconsume"}){
    QVector<Record> roleLinked;
    for(const auto &row:observed[table].rows){
     const auto id=recordGet(row,"PTID").toByteArray();
     if(!ids.contains(id))fail("验收目标仓库或消费记录没有对应账号");
     if(roleAccounts.contains(id))roleLinked<<row;
    }
    observed[table].rows=roleLinked;
   }
  }
  validateLinks(observed,mode);
 }trace("snapshot validated");
 return {{"ok",complete&&failure.isEmpty()},{"action",action},{"mode",mode},{"button",id},{"path",folder->text()},{"dialogs",dialogs},{"error",failure},{"counts",counts},{"datadir",datadir}};
}
}
