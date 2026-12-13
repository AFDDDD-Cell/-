#include "window.h"
#include "ui_reference.h"
namespace jl {
LauncherWindow::LauncherWindow(bool test):env(qEnvironmentVariable("TL_ROOT",QCoreApplication::applicationDirPath())),validation(test){auto path=pathJoin(settingsDirectory(),"settings.json");try{if(QFileInfo::exists(path))settings=readJson(path).object();}catch(...){}env.m2Override=settings["m2_custom"].toBool()?settings["m2_path"].toString():QString();env.ggOverride=settings["gg_custom"].toBool()?settings["gg_path"].toString():QString();manager=std::make_unique<ProcessManager>(env,[this](QString s){QMetaObject::invokeMethod(this,[this,s]{programStatus(s);},Qt::QueuedConnection);},[this](QString s){QMetaObject::invokeMethod(this,[this,s]{log(s);},Qt::QueuedConnection);});setProperty("validationDialogs",test);setWindowTitle("精良启动器");setFixedSize(891,636);QApplication::setStyle(new ReferenceStyle);QFont font("SimSun");font.setPixelSize(12);font.setStyleStrategy(QFont::NoAntialias);setFont(font);
 setStyleSheet(R"CSS(
 QWidget {font-family:SimSun;font-size:12px;font-weight:normal;color:#000000;}
 QMainWindow,QWidget#launcherCentral,QTabWidget::pane {background:#f0f0f0;}
 QTabWidget::pane {border:1px solid #91a7b4;top:-2px;}
 QPushButton {background:#dddddd;border:1px solid #707070;padding:0px;margin:1px;}
 QPushButton[referenceEvenButton="true"] {padding-top:2px;}
 QPushButton:hover {border-color:#444444;}
 QPushButton:pressed {background:#c7c7c7;border:1px solid #404040;padding-top:1px;padding-left:1px;}
 QPushButton[referenceEvenButton="true"]:pressed {padding-top:3px;padding-left:1px;}
 QPushButton:disabled {color:#838383;background:#f4f4f4;border-color:#adb2b5;}
 QPushButton[tableAction="true"] {background:#009688;color:white;border:0px;margin:0px;}
 QPushButton[npcAction="true"] {background:#1e9fff;color:white;border:0px;margin:0px;}
 QPushButton[tableAction="true"]:pressed {background:#007f7f;}
 QLineEdit,QSpinBox,QDoubleSpinBox,QTextEdit {background:white;border:1px solid #646464;padding:0px;}
 QTableWidget[nativeGrid="true"],QTableWidget[nativeGrid="true"] QLineEdit {font-family:"Microsoft YaHei";font-size:12px;}
 QTableWidget[nativeGrid="true"] QHeaderView {font-family:Verdana,"Microsoft YaHei";font-size:12px;}
 QTableWidget[nativeGrid="true"] QHeaderView::section {padding-left:4px;padding-bottom:2px;}
 QTableWidget {background:white;gridline-color:#c0c0c0;border:1px solid #a0a0a0;selection-background-color:#3399ff;selection-color:white;}
 QTableWidget[nativeGrid="true"] {border:3px solid transparent;border-image:url(:/resources/reference-table-frame.png) 3 3 3 3 stretch stretch;}
 QHeaderView::section {background:#f0f0f0;border:0px;border-right:1px solid #c0c0c0;border-bottom:1px solid #c0c0c0;padding-left:3px;text-align:left;}
 QGroupBox {border:2px groove #f0f0f0;margin-top:6px;}
 QGroupBox::title {subcontrol-origin:margin;left:8px;padding:0px 2px;}
 QStatusBar {background:#f0f0f0;border-top:1px solid #a0a0a0;}
 )CSS");
 auto central=new QWidget;central->setObjectName("launcherCentral");setCentralWidget(central);tabs=new ReferenceTabs(false,central);tabs->setGeometry(8,8,880,605);tabs->setUsesScrollButtons(false);
 tabs->addTab(mainPage(),"一键启动");tabs->addTab(basicPage(),"基础功能");tabs->addTab(dataPage(),"数据面板");tabs->addTab(accountsPage(),"账号角色");tabs->addTab(commandsPage(),"GM命令");tabs->addTab(superPage(),"超级GM");tabs->addTab(m2Page(),"M2配置");tabs->addTab(rechargePage(),"充值功能");tabs->addTab(hotPage(),"热更功能");for(auto title:{"物品属性","怪物属性","玩家技能","英雄技能"}){auto grid=new DataGrid(title,[this]{return password();},[this]{return env.root;});grid->available=[this]{return !taskActive();};grids<<grid;tabs->addTab(grid,title);}rootLabel=new QLabel("版本所在目录：    "+QDir::toNativeSeparators(env.root)+'\\');rootLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);statusBar()->setFixedHeight(22);statusBar()->setSizeGripEnabled(false);statusBar()->addPermanentWidget(rootLabel,1);cancelTask=button("取消启动监测",this,[this]{manager->cancelled=true;});cancelTask->hide();statusBar()->addPermanentWidget(cancelTask);tabs->setContextMenuPolicy(Qt::CustomContextMenu);connect(tabs,&QWidget::customContextMenuRequested,this,[this](QPoint p){QMenu menu;menuAction(menu,"选择服务端目录",this,[this]{try{chooseRoot();}catch(const std::exception &e){ReferenceMessageBox::warning(this,"切换目录失败",errorText(e));}});menuAction(menu,"打开备份目录",this,[this]{try{openPath(pathJoin(env.root,"backups"));}catch(const std::exception&e){log(errorText(e));}});menuAction(menu,"关于与第三方许可",this,[this]{QDialog dialog(this);dialog.setWindowTitle("关于与第三方许可");dialog.resize(760,560);QVBoxLayout layout(&dialog);QTextEdit text(&dialog);text.setReadOnly(true);QString content=QString::fromUtf8(readBytes(":/resources/third-party.txt"));for(const auto &file:QDir(":/resources/licenses").entryList(QDir::Files,QDir::Name))content+="\n\n===== "+file+" =====\n"+QString::fromUtf8(readBytes(":/resources/licenses/"+file));text.setPlainText(content);layout.addWidget(&text);dialog.exec();});menu.exec(tabs->mapToGlobal(p));});loadEnvironment();mergeSingleAvailable=singleAccount->isChecked();mergeMultiAvailable=!mergeSingleAvailable;syncMergeButtons();stateTimer=new QTimer(this);connect(stateTimer,&QTimer::timeout,this,[this]{if(!busy&&!mainTasks.contains(Service)){serviceReady=manager->central.running();syncMainButtons();}});stateTimer->start(1000);maintenanceTimer=new QTimer(this);connect(maintenanceTimer,&QTimer::timeout,this,[this]{try{maintainTick();}catch(const std::exception &e){log("自动维护失败："+errorText(e));}});if(!validation)maintenanceTimer->start(5000);announceTimer=new QTimer(this);announceTimer->setSingleShot(true);connect(announceTimer,&QTimer::timeout,this,[this]{announceNext();});if(!validation)QTimer::singleShot(500,this,[this]{initializeDatabase();});}
QString LauncherWindow::password()const{return dbPassword?dbPassword->text():env.password();}
void LauncherWindow::log(const QString &text){appendOperation(text);statusBar()->showMessage(text,12000);}
void LauncherWindow::programStatus(const QString &text){if(startupOutput)startupOutput->appendExactText("◆"+QDateTime::currentDateTime().toString("yyyy/MM/dd HH:mm:ss")+"： "+text+" \n\n");log(text);}
bool LauncherWindow::taskActive()const{if(busy||playersBusy||!mainTasks.isEmpty())return true;for(auto grid:grids)if(grid->busy)return true;for(auto panel:logPanels)if(panel->busy)return true;for(auto check:busyChecks)if(check())return true;return false;}
void LauncherWindow::job(const std::function<QString()> &work,const std::function<void(QString)> &done,const std::function<void()> &failed,int controlId){if(taskActive()){log("当前操作尚未结束");return;}busy=true;auto restore=holdControls(sender(),controlId);background(this,work,[this,done](const QString &result){log(result);if(done)done(result);},[this,failed](const QString &error){if(failed)failed();log("操作失败："+error);ReferenceMessageBox::warning(this,"操作失败",error);},[this,restore]{busy=false;closing=false;restore();});}
bool LauncherWindow::enginesStopped()const{for(auto key:{"db","itemlog","lg","gg","m2"})if(manager->running(key))return false;return !manager->central.running();}
bool LauncherWindow::canLeave(){if(busy||playersBusy||!mainTasks.isEmpty()){log("操作进行中，请等待结束");return false;}for(auto grid:grids)if(grid->busy){log("数据操作进行中");return false;}for(auto panel:logPanels)if(panel->busy){log("日志查询或导出进行中");return false;}for(auto check:busyChecks)if(check()){log("后台任务进行中，请等待结束");return false;}bool dirty=false;for(auto grid:grids)dirty|=grid->dirty();for(auto check:dirtyChecks)dirty|=check();return !dirty||ReferenceMessageBox::question(this,"未保存修改","存在未保存修改，是否放弃？") == QMessageBox::Yes;}
void LauncherWindow::closeEvent(QCloseEvent *event){
 try{
  if(exitApproved){event->accept();return;}
  if(!canLeave()){event->ignore();return;}
  int choice=IDNO;
  if(!switching){
   if(validation&&validationCloseChoice)choice=validationCloseChoice();
   else if(!validation)choice=MessageBoxW(reinterpret_cast<HWND>(winId()),
    L"选择<是>：启动器和引擎一起关掉！\r\n选择<否>：只关启动器！\r\n选择<取消>：什么都不关！",
    L"温馨提示：",MB_YESNOCANCEL);
  }
  if(choice!=IDYES&&choice!=IDNO){event->ignore();return;}
  if(!switching)saveSettings();
  const bool stopEngines=choice==IDYES;
  bool stopDatabase=closeDb&&closeDb->isChecked();
  if(!stopEngines&&stopDatabase){
   for(auto key:{"db","itemlog","m2","lg","gg"})if(manager->running(key)){
    stopDatabase=false;log("引擎仍运行，保留数据库");break;
   }
  }
  if(stopEngines||stopDatabase){
   event->ignore();closing=true;
   const bool force=forceClose&&forceClose->isChecked();
   auto simulate=validation?validationExit:std::function<QString(bool,bool)>();
   job([this,stopEngines,stopDatabase,force,simulate]{
    if(simulate)return simulate(stopEngines,stopDatabase);
    if(stopEngines)manager->stopAll(force,stopDatabase);
    else stopMysql(env);
    return QString("退出前关闭操作已完成");
   },[this](QString){
    announceActive=false;announceTimer->stop();manager->cancelled=true;
    exitApproved=true;QTimer::singleShot(0,this,[this]{close();});
   },[this]{exitApproved=false;closing=false;});
   return;
  }
  announceActive=false;announceTimer->stop();manager->cancelled=true;
  exitApproved=true;event->accept();
 }catch(const std::exception &e){
  exitApproved=false;closing=false;event->ignore();log("退出失败："+errorText(e));
  ReferenceMessageBox::warning(this,"退出失败",errorText(e));
 }
}
void LauncherWindow::saveSettings(){settings["root"]=env.root;settings["crack_enabled"]=eyeTool->isChecked();settings["pangu_enabled"]=pangu->isChecked();settings["watchdog"]=watchdog->isChecked();settings["close_mode"]=forceClose->isChecked()?"force":"normal";settings["backup_dir"]=backupDir->text();settings["scheduled_backup"]=scheduled->isChecked();settings["m2_path"]=m2Path->text();settings["gg_path"]=ggPath->text();settings["m2_custom"]=customM2->isChecked();settings["gg_custom"]=customGg->isChecked();writeBytes(pathJoin(settingsDirectory(),"settings.json"),QJsonDocument(settings).toJson());}
void LauncherWindow::loadEnvironment(){try{if(env.valid()&&!validation)env.ensureConfig();auto cfg=env.config();ip->clear();ip->addItems(localIpv4());ip->setCurrentText(cfg["AddressIP"].toString());gameName->setText(cfg["ServerName"].toString());centralPort->setValue(cfg["CentralPort"].toString().toInt());loginPort->setValue(cfg["LoginGatePort"].toString().toInt());gatePort->setValue(cfg["GameGatePort"].toString().toInt());zonePort->setValue(cfg["1区端口"].toString().toInt());zoneIp->setText(cfg["1区IP"].toString());zoneOne->setChecked(cfg["is1"].toString()=="1");(cfg["mode"].toString()=="1"?singleAccount:findChild<QRadioButton*>("reference_3430"))->setChecked(true);for(int i=0;i<3;++i)extraPorts[i]->setText(cfg["prot"+QString::number(i+1)].toString("0"));dbPassword->setText(env.password());}catch(const std::exception &e){log(errorText(e));}}
void LauncherWindow::chooseRoot(){if(!canLeave())return;auto root=QFileDialog::getExistingDirectory(this,"选择服务端目录",env.root);if(root.isEmpty())return;Environment e(root);if(!e.valid()){log("该目录没有 mud2.0 或 www");return;}if(manager->central.running()){log("请先停止当前启动器提供的中央服务，再切换目录");return;}saveSettings();settings["root"]=root;writeBytes(pathJoin(settingsDirectory(),"settings.json"),QJsonDocument(settings).toJson());auto vars=qEnvironmentVariable("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());auto replacement=new LauncherWindow(validation);qputenv("TL_ROOT",vars.toLocal8Bit());replacement->setAttribute(Qt::WA_DeleteOnClose);replacement->show();switching=true;closeDb->setChecked(false);close();}
void LauncherWindow::startAll(){
 if(!canMainTask(Start))return;
 if(!serviceReady)fail("服务未启动，请先点击启动服务");
 saveSettings();env.m2Override=customM2->isChecked()?m2Path->text():QString();env.ggOverride=customGg->isChecked()?ggPath->text():QString();manager->env=env;
 auto path=pangu->isChecked()?settings["pangu_path"].toString():QString();auto eye=eyeTool->isChecked()?settings["crack_path"].toString():QString();
 manager->cancelled=false;
 mainJob(Start,[this,path,eye]{return manager->startAll(path,eye,false)?QString("一键启动流程完成"):QString("启动流程未完成，请查看程序状态");});
}
void LauncherWindow::stopAll(){
 if(pendingStop||mainTasks.contains(Stop))return;
 bool force=forceClose->isChecked();
 if(force&&ReferenceMessageBox::question(this,"强制结束","强制结束不会等待游戏保存数据，确认结束当前服务端引擎？")!=QMessageBox::Yes)return;
 if(mainTasks.contains(Start)){pendingStop=true;pendingStopForce=force;manager->cancelled=true;syncMainButtons();return;}
 if(!canMainTask(Stop))return;
 env.m2Override=customM2->isChecked()?m2Path->text():QString();env.ggOverride=customGg->isChecked()?ggPath->text():QString();manager->env=env;manager->panguPath=settings["pangu_path"].toString();stopEngines(force);
}
void LauncherWindow::backup(){auto e=env;auto pwd=password(),folder=backupDir->text();job([e,pwd,folder]{return "数据库备份："+backupDatabase(e,pwd,folder);});}
void LauncherWindow::restore(){auto file=QFileDialog::getOpenFileName(this,"选择数据库备份",backupDir->text(),"SQL (*.sql)");if(file.isEmpty())return;if(ReferenceMessageBox::question(this,"还原数据库","将先备份当前数据库，再还原所选 SQL。需关闭游戏服务，是否继续？")!=QMessageBox::Yes)return;auto e=env;auto pwd=password();job([this,e,pwd,file]{restoreDatabase(e,pwd,file,[this]{return enginesStopped();});return QString("数据库恢复完成");});}
void LauncherWindow::oneClick(){QJsonObject v{{"AddressIP",ip->currentText().trimmed()},{"ServerName",gameName->text().trimmed()},{"CentralPort",QString::number(centralPort->value())},{"LoginGatePort",QString::number(loginPort->value())},{"GameGatePort",QString::number(gatePort->value())},{"1区IP",zoneIp->text().trimmed()},{"1区端口",QString::number(zonePort->value())},{"is1",zoneOne->isChecked()?"1":"0"},{"mode",singleAccount->isChecked()?"1":"0"}};for(int i=0;i<3;++i)v["prot"+QString::number(i+1)]=extraPorts[i]->text().trimmed();auto e=env;mainJob(Configuration,[e,v]{return "配置已保存，原文件备份："+applyConfiguration(e,v);});}
void LauncherWindow::maintainTick(){if(validation||taskActive())return;extensionTick();if(busy)return;if(scheduled&&scheduled->isChecked()&&QTime::currentTime().hour()==0){auto day=QDate::currentDate().toString(Qt::ISODate);if(day!=lastBackupDay){lastBackupDay=day;backup();return;}}if(watchdog&&watchdog->isChecked()){auto p=manager->matching("m2");bool hung=p.size()==1&&processHung(p[0].pid);hungCount=hung?hungCount+1:0;if(hungCount>=3){hungCount=0;job([this]{manager->stop("m2",true);manager->cancelled=false;manager->prepareM2Monitor();manager->start("m2");return manager->waitM2()?QString("M2 已重新加载完成"):QString("M2 重启未完成");});}}}
}
