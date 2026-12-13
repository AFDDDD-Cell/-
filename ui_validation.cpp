#include "window.h"
#include "ui_reference.h"
#include "file_panels.h"
#include <QScopeGuard>
namespace jl {
QJsonObject uiFixtureChecks(const QString &directory){
 QDir().mkpath(directory);QTemporaryDir temp(pathJoin(directory,"fixture-XXXXXX"));if(!temp.isValid())fail("无法创建界面测试目录");temp.setAutoRemove(false);
 auto root=temp.path();Environment env(root);QDir().mkpath(env.gs);QDir().mkpath(env.envir);QDir().mkpath(env.www);QDir().mkpath(pathJoin(env.mir,"Share"));
 writeBytes(pathJoin(env.dbserver,"DBService.ini"),"[Setup]\nDBPassword=fixture-db-password\n");writeBytes(pathJoin(env.lcWin,"config/application.lua"),"m.password = \"fixture-stale-login-password\"\n");
 auto previous=qEnvironmentVariable("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());LauncherWindow window(true);qputenv("TL_ROOT",previous.toLocal8Bit());
 window.setAttribute(Qt::WA_DontShowOnScreen);window.show();QApplication::setActiveWindow(&window);QApplication::processEvents();QJsonArray checks,errors;
 auto require=[&](bool condition,const QString &name){if(!condition)fail("界面测试失败："+name);checks.append(name);};
 QTimer guard;QObject::connect(&guard,&QTimer::timeout,&window,[&]{for(auto widget:QApplication::topLevelWidgets())if(auto box=qobject_cast<QMessageBox*>(widget))if(box->isVisible()){errors.append(box->text());box->reject();}});guard.start(10);
 auto click=[&](QWidget *page,int id){auto b=page->findChild<QPushButton*>("reference_"+QString::number(id));require(b,"找到按钮 "+QString::number(id));b->click();QApplication::processEvents();};
 auto shot=[&](const QString &name){QApplication::processEvents();require(window.grab().save(pathJoin(directory,name+".png")),"保存截图 "+name);};
 auto searchRowSelected=[](QTableWidget *table,int row){if(table->currentRow()!=row||table->selectionModel()->selectedIndexes().size()!=table->columnCount())return false;for(auto index:table->selectionModel()->selectedIndexes())if(index.row()!=row)return false;return true;};
 auto searchRowPainted=[](QTableWidget *table,int row){QApplication::processEvents();auto pixels=table->viewport()->grab().toImage();int checked=0;for(int c=0;c<table->columnCount();++c){if(table->cellWidget(row,c)||!table->item(row,c))continue;auto rect=table->visualItemRect(table->item(row,c)).intersected(pixels.rect());if(rect.width()<20||rect.height()<12)continue;auto point=QPoint(rect.right()-6,rect.top()+3);if(pixels.pixelColor(point)!=QColor("#3399ff"))return false;++checked;}return checked>0;};
 auto idle=[&]{QElapsedTimer timer;timer.start();while(window.taskActive()&&timer.elapsed()<10000){QApplication::processEvents();QThread::msleep(10);}require(!window.taskActive(),"后台读取在时限内结束");QApplication::processEvents();};
 // Hold workers with semaphores so button-state assertions do not depend on speed.
 {
  guard.stop();bool matched=false;
  QTimer::singleShot(0,&window,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;
   matched=box->windowTitle()=="温馨提示："&&box->text()=="学习技能失败"&&box->icon()==QMessageBox::NoIcon&&box->standardButtons()==QMessageBox::Ok;
   box->done(QMessageBox::Ok);});
  require(ReferenceMessageBox::plain(&window,"温馨提示：","学习技能失败")==QMessageBox::Ok&&matched,"技能结果提示保持原版标题、正文、单按钮且无图标");guard.start();
 }
 {
  bool captions=false,geometry=false,saved=false,accepted=false;
  QTimer::singleShot(0,&window,[&]{auto dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());if(!dialog)return;
   auto box=dialog->findChild<QDialogButtonBox*>();captions=box&&box->button(QDialogButtonBox::Ok)->text()=="确定"&&box->button(QDialogButtonBox::Cancel)->text()=="取消";
   geometry=box&&box->button(QDialogButtonBox::Ok)->width()>=75&&box->button(QDialogButtonBox::Ok)->height()>=23;
   dialog->setIntValue(7);saved=dialog->grab().save(pathJoin(directory,"数量输入弹窗.png"));dialog->accept();});
  int amount=ReferenceInputDialog::getInt(&window,"验收数量输入","测试角色：数量",1,1,99999999,1,&accepted);
  require(accepted&&amount==7&&captions&&geometry&&saved,"数量输入弹窗中文按钮、可见尺寸与确认值");
  QTimer::singleShot(0,&window,[&]{auto dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());if(dialog){dialog->setTextValue("取消的修改");dialog->reject();}});
  auto rejectedText=ReferenceInputDialog::getText(&window,"验收文本输入","内容",QLineEdit::Normal,"原值",&accepted);
  require(!accepted&&rejectedText.isEmpty(),"文本输入取消不返回待提交修改");
  QDialog dialog(&window);auto layout=new QVBoxLayout(&dialog);auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);layout->addWidget(buttons);buttons->addButton("复制",QDialogButtonBox::ActionRole);prepareStandardDialog(dialog);dialog.show();QApplication::processEvents();
  require(buttons->button(QDialogButtonBox::Save)->text()=="保存"&&buttons->button(QDialogButtonBox::Cancel)->text()=="取消"&&buttons->buttons().size()==3,"账号编辑保存取消中文化并保留复制按钮");
  require(dialog.grab().save(pathJoin(directory,"保存取消弹窗.png")),"保存账号编辑按钮验收画面");dialog.hide();
 }
 require(window.dbPassword->text()=="fixture-db-password","启动时数据库密码框显示DBService密码而非Lua旧密码");
 const auto initialNotice=window.startupOutput->toPlainText();
 window.stateTimer->stop();
 auto enabled=[&](int id){return window.findChild<QPushButton*>("reference_"+QString::number(id))->isEnabled();};
 require(window.findChild<QSpinBox*>("reference_3560")->value()==50,"单账号导出默认最低等级与天龙一致为50");
 require(enabled(3500)&&enabled(3510)&&!enabled(3520)&&!enabled(3530),"多账号模式只开放多账号合区按钮");
 window.singleAccount->click();require(enabled(3500)&&enabled(3510)&&!enabled(3520)&&!enabled(3530)&&IniDoc(env.cfig()).get("config","mode")=="1","切到单账号立即保存，并按原版事件开放多账号按钮");
 qputenv("TL_ROOT",root.toLocal8Bit());
 {LauncherWindow restarted(true);auto importSingle=restarted.findChild<QPushButton*>("reference_3520");require(importSingle->isEnabled()&&!restarted.findChild<QPushButton*>("reference_3500")->isEnabled(),"重启窗口后合区按钮采用已保存的账号模式");}
 qputenv("TL_ROOT",previous.toLocal8Bit());
 auto restoreMerge=window.holdControls(nullptr,3500);window.syncMergeButtons();require(!enabled(3500)&&enabled(3510),"切换同步不解除正在执行的合区按钮锁定");restoreMerge();require(enabled(3500)&&!enabled(3520),"合区任务结束恢复事件后的按钮状态");
 window.findChild<QRadioButton*>("reference_3430")->click();require(!enabled(3500)&&enabled(3520)&&IniDoc(env.cfig()).get("config","mode")=="0","切到多账号立即保存，并按原版事件开放单账号按钮");
 auto main=window.tabs->widget(0);auto engineStart=main->findChild<QPushButton*>("reference_830"),engineStop=main->findChild<QPushButton*>("reference_1310");
 auto releaseOnExit=[](QSemaphore &gate){return qScopeGuard([&gate]{gate.release();QThreadPool::globalInstance()->waitForDone();});};
 QSemaphore releaseService;auto serviceGuard=releaseOnExit(releaseService);
 window.mainJob(LauncherWindow::Service,[&]{releaseService.acquire();return QString("模拟服务操作");});
 require(window.tabs->isEnabled()&&!window.centralButton->isEnabled()&&window.centralButton->text()=="启动中"&&engineStop->isEnabled()&&main->findChild<QPushButton*>("reference_860")->isEnabled(),"服务操作只禁用服务按钮，不禁用整个页面");
 releaseService.release();idle();require(window.centralButton->isEnabled()&&window.centralButton->text()=="启动服务"&&!engineStart->isEnabled(),"服务未就绪时恢复服务按钮并保持引擎启动禁用");
 window.serviceReady=true;window.syncMainButtons();QSemaphore releaseStart;auto startGuard=releaseOnExit(releaseStart);
 window.mainJob(LauncherWindow::Start,[&]{releaseStart.acquire();return QString("模拟引擎启动");});
 require(!engineStart->isEnabled()&&engineStart->text()=="正在启动引擎"&&engineStop->isEnabled()&&window.centralButton->isEnabled()&&main->findChild<QPushButton*>("reference_4000")->isEnabled(),"启动引擎时只禁用启动按钮，关闭和检查仍可用");
 int rejected=0;window.mainJob(LauncherWindow::Start,[&]{++rejected;return QString();});require(rejected==0,"重复启动不会派发第二个工作任务");
 auto checked=std::make_shared<std::atomic_bool>(false);window.mainJob(LauncherWindow::Inspect,[checked]{*checked=true;return QString("模拟只读检查");});
 QElapsedTimer independent;independent.start();while(window.mainTasks.contains(LauncherWindow::Inspect)&&independent.elapsed()<3000){QApplication::processEvents();QThread::msleep(5);}require(checked->load()&&!window.mainTasks.contains(LauncherWindow::Inspect)&&window.mainTasks.contains(LauncherWindow::Start),"启动等待期间独立检查能够完成");
 auto normalClose=main->findChild<QRadioButton*>("reference_1080");require(normalClose,"找到正常关闭选项");normalClose->click();require(!window.forceClose->isChecked(),"明确选择正常关闭模式");engineStop->click();require(window.pendingStop&&window.manager->cancelled.load()&&!engineStart->isEnabled()&&!engineStop->isEnabled()&&engineStop->text()=="正在关闭引擎","启动期间点击关闭会取消启动并锁定启停按钮");
 releaseStart.release();idle();require(!window.pendingStop&&engineStop->isEnabled()&&engineStart->isEnabled()&&engineStop->text()=="一键关闭引擎","启动任务退出后衔接关闭并恢复按钮");
 window.mainJob(LauncherWindow::Service,[]{fail("模拟服务启动失败");return QString();});idle();require(!errors.isEmpty()&&window.centralButton->isEnabled()&&window.centralButton->text()=="启动服务"&&window.tabs->isEnabled(),"服务失败恢复按钮且不遗留整页禁用");errors=QJsonArray();
 window.serviceReady=false;window.syncMainButtons();window.startupOutput->setPlainText(initialNotice);
 auto networkA=window.findChild<QPushButton*>("reference_730"),networkB=window.findChild<QPushButton*>("reference_740");QSemaphore releaseCheck;auto checkGuard=releaseOnExit(releaseCheck);
 auto probe=button("隔离网络检查",&window,[&]{window.job([&]{releaseCheck.acquire();return QString("隔离检查完成");});});probe->setParent(&window);probe->hide();probe->setProperty("referenceId",730);probe->click();
 require(window.tabs->isEnabled()&&!networkA->isEnabled()&&!networkB->isEnabled()&&window.findChild<QPushButton*>("reference_610")->isEnabled(),"内外网检测只联动禁用两个按钮，保留端口检测和页面可用");
 window.tabs->setCurrentIndex(4);require(window.tabs->currentIndex()==4,"后台检查期间可切换到其他页面");releaseCheck.release();idle();require(networkA->isEnabled()&&networkB->isEnabled(),"后台检查完成恢复关联按钮");delete probe;window.tabs->setCurrentIndex(0);
 const auto notice=window.startupOutput->toPlainText();
 require(window.startupOutput->isReadOnly()&&notice.contains("免责声明与软件许可协议")&&notice.endsWith("以上声明内容的最终解释权归本软件作者所有。\n\n"),"信息提示初始显示完整只读声明");
 require(notice.contains("请不要使用本软件或其任何更新。")&&notice.contains("用户不得利用软件以任何方式直接或者间接")&&notice.contains("且用户应当恪守下述承诺")&&notice.contains("学习使用;"),"信息提示声明逐字匹配原版实机和用户截图");
 const auto beforeStatus=QDateTime::currentDateTime().addSecs(-1);window.programStatus("[MySQL]服务启动成功。");
 auto status=window.startupOutput->toPlainText().mid(notice.size());auto stamp=QDateTime::fromString(status.mid(1,19),"yyyy/MM/dd HH:mm:ss");
 require(window.startupOutput->toPlainText().startsWith(notice+"◆")&&status.endsWith("： [MySQL]服务启动成功。 \n\n")&&stamp>=beforeStatus&&stamp<=QDateTime::currentDateTime(),"状态追加保留声明并匹配原版日期标点及行距");shot("信息提示-模拟MySQL状态");
 require(!window.manager->central.running()&&!window.findChild<QPushButton*>("reference_830")->isEnabled()&&window.centralButton->text()=="启动服务","初始不启动中央且一键启动引擎灰显");window.tabs->setCurrentIndex(1);auto start=window.findChild<QPushButton*>("reference_1230"),stop=window.findChild<QPushButton*>("reference_1240");require(start&&stop&&start->isEnabled()&&!stop->isEnabled(),"公告初始状态开始可用、停止灰显");window.announceActive=true;window.syncAnnouncementButtons();require(!start->isEnabled()&&stop->isEnabled(),"公告进行状态开始灰显、停止可用");stop->click();require(!window.announceActive&&start->isEnabled()&&!stop->isEnabled(),"停止公告恢复按钮状态");
 window.tabs->setCurrentIndex(6);window.m2Tabs->setCurrentIndex(4);auto logButton=window.findChild<QPushButton*>("customLogQueriesButton");require(logButton&&logButton->isVisibleTo(&window),"日志查询有可见入口");logButton->click();auto logDialog=window.findChild<QDialog*>("customLogQueries");require(logDialog&&logDialog->isVisible(),"日志查询入口可打开扩展窗口");logDialog->hide();
 // The original read/save cycle is independent of whether text was changed.
 window.tabs->setCurrentIndex(2);auto dataPage=window.tabs->widget(2);auto textPanel=dataPage->findChild<QGroupBox*>("reference_170");
 auto textPath=pathJoin(env.envir,"StartPoint.txt");writeBytes(textPath,gbk(";出生点\r\n3 24 16 0\r\n"));click(textPanel,2470);auto textEditor=textPanel->findChild<QTextEdit*>("reference_2450");auto textSave=textPanel->findChild<QPushButton*>("reference_2460");require(textEditor&&textSave&&textSave->isEnabled()&&!textPanel->findChild<QPushButton*>("reference_2470")->isEnabled(),"读取文本后禁用读取并启用保存");textEditor->moveCursor(QTextCursor::End);textEditor->insertPlainText("新出生点");require(textSave->isEnabled(),"修改纯文本后启用保存按钮");textEditor->undo();require(textSave->isEnabled(),"撤销到原文仍需保存才能恢复读取");textEditor->moveCursor(QTextCursor::End);textEditor->insertPlainText("4 25 17 0\n");click(textPanel,2460);require(!textSave->isEnabled()&&readBytes(textPath)==gbk(";出生点\r\n3 24 16 0\r\n4 25 17 0\r\n"),"多行纯文本保存保留GBK及CRLF");shot("数据面板-模拟编辑保存");
 // A conflict must retain the user's input until an explicit discard choice.
 {
  auto base=dataPage->findChild<QGroupBox*>("reference_180");auto setupPath=pathJoin(env.gs,"!Setup.txt");
  auto initial=gbk("[Server]\r\nGMSuperCode=原口令\r\n[Setup]\r\nOpenDay=1\r\n[Names]\r\nBasicItem=物品\r\nBasicDrug=药品\r\nBasicItemMan=男物品\r\nBasicItemWoman=女物品\r\n");
  auto external=initial;external.replace(gbk("原口令"),gbk("外部口令"));writeBytes(setupPath,initial);click(base,2600);
  auto field=base->findChild<QLineEdit*>("reference_2480");auto read=base->findChild<QPushButton*>("reference_2600");auto save=base->findChild<QPushButton*>("reference_2610");
  require(field&&field->text()=="原口令"&&!read->isEnabled()&&save->isEnabled(),"基础数据读取进入保存周期");
  field->setText("未保存口令");writeBytes(setupPath,external);click(base,2610);
  require(!errors.isEmpty()&&readBytes(setupPath)==external&&field->text()=="未保存口令"&&read->isEnabled()&&save->isEnabled(),"基础数据外部冲突保留磁盘和输入并允许重读");errors=QJsonArray();
  guard.stop();bool asked=false;
  QTimer::singleShot(0,&window,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(box){asked=box->text()=="放弃修改并重新读取？";box->button(QMessageBox::No)->click();}});click(base,2600);
  require(asked&&field->text()=="未保存口令"&&read->isEnabled()&&save->isEnabled()&&readBytes(setupPath)==external,"基础数据冲突后取消重读保留未保存输入");
  QTimer::singleShot(0,&window,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(box)box->button(QMessageBox::Yes)->click();});click(base,2600);guard.start();
  require(field->text()=="外部口令"&&!read->isEnabled()&&save->isEnabled()&&readBytes(setupPath)==external,"基础数据确认放弃后读取外部新值且不写磁盘");click(base,2610);
  require(read->isEnabled()&&!save->isEnabled()&&readBytes(setupPath)==external,"基础数据冲突恢复后完成正常保存周期");
  click(textPanel,2470);textEditor->setPlainText("未保存出生点");auto externalText=gbk(";外部出生点\r\n5 30 40 0\r\n");writeBytes(textPath,externalText);click(textPanel,2460);
  require(!errors.isEmpty()&&textEditor->toPlainText()=="未保存出生点"&&readBytes(textPath)==externalText&&textPanel->findChild<QPushButton*>("reference_2470")->isEnabled(),"文本页外部冲突保留输入及文件并恢复读取");errors=QJsonArray();
  guard.stop();QTimer::singleShot(0,&window,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(box)box->button(QMessageBox::No)->click();});click(textPanel,2470);
  require(textEditor->toPlainText()=="未保存出生点"&&readBytes(textPath)==externalText,"文本页取消冲突重读保持未保存内容");
  QTimer::singleShot(0,&window,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(box)box->button(QMessageBox::Yes)->click();});click(textPanel,2470);guard.start();
  require(textEditor->toPlainText().contains("外部出生点")&&readBytes(textPath)==externalText,"文本页确认放弃后读取外部版本");click(textPanel,2460);
 }
 // Exercise a real item editor and the view's focus-out commit, not itemChanged directly.
 window.tabs->setCurrentIndex(4);auto commands=window.tabs->widget(4);auto gm=commands->findChild<QTableWidget*>("reference_570");
 auto gmPath=pathJoin(env.gs,"gm.txt");auto source=gbk(";保留注释\r\n1,0,测试描述,旧命令\r\n2,1,另一描述,另一命令\r\n");writeBytes(gmPath,source);click(commands,2930);
 require(gm->rowCount()==2&&!(gm->item(0,0)->flags()&Qt::ItemIsEditable),"GM命令加载且说明字段不可编辑");
 gm->setCurrentCell(0,3);gm->editItem(gm->item(0,3));QApplication::processEvents();auto edit=gm->findChild<QLineEdit*>();require(edit,"双击编辑器可创建");QApplication::setActiveWindow(&window);edit->setFocus();require(edit->hasFocus(),"隐藏测试窗口的编辑器已获得Qt焦点");edit->setText("新命令");edit->clearFocus();QApplication::processEvents();require(gm->item(0,3)->text()=="新命令","编辑器失焦提交到表格");
 writeBytes(pathJoin(directory,"GM自动保存-actual.txt"),readBytes(gmPath));require(readBytes(gmPath)==gbk(";保留注释\r\n1,0,测试描述,新命令\r\n2,1,另一描述,另一命令\r\n"),"GM失焦保存保留GBK、换行及其他记录");
 gm->clearSelection();gm->setCurrentCell(0,1);click(commands,600);require(gm->item(0,0)->foreground().color()==QColor("#00ff00"),"选择任意单元格可设置整行颜色");click(commands,2930);require(gm->item(0,3)->foreground().color()==QColor("#00ff00"),"重新加载保留命令颜色");shot("GM命令-模拟加载");
 auto gmKeyword=commands->findChild<QLineEdit*>("reference_530");gmKeyword->setText("命令");gm->setCurrentCell(0,3);gmKeyword->setFocus();click(commands,560);
 auto selectedGmRow=[&](int row){if(gm->selectionModel()->selectedIndexes().size()!=gm->columnCount())return false;for(int c=0;c<gm->columnCount();++c)if(!gm->item(row,c)->isSelected())return false;return gm->currentRow()==row;};
 require(selectedGmRow(1),"GM向下搜索选中整个命中行并清除旧选择");
 auto gmHighlightVisible=[&](int row){QApplication::processEvents();auto pixels=gm->viewport()->grab().toImage();for(int c=0;c<gm->columnCount();++c){auto rect=gm->visualItemRect(gm->item(row,c));auto point=QPoint(rect.right()-8,rect.center().y());if(!pixels.rect().contains(point)||pixels.pixelColor(point)!=QColor("#3399ff"))return false;}return true;};
 require(!gm->hasFocus()&&gmHighlightVisible(1),"GM搜索框保留焦点时整行实际绘制蓝色高亮");shot("GM命令-搜索整行高亮");
 click(commands,560);require(selectedGmRow(0)&&gmHighlightVisible(0),"GM向下搜索到末尾后循环并高亮首行");
 click(commands,550);require(selectedGmRow(1)&&gmHighlightVisible(1),"GM向上搜索循环并高亮末行");
 gmKeyword->setText("没有此命令");click(commands,560);require(selectedGmRow(1),"GM无匹配搜索保持原选中行");
 gmKeyword->setText("新命令");click(commands,560);require(selectedGmRow(0)&&gm->item(0,3)->foreground().color()==QColor("#00ff00"),"GM搜索高亮不覆盖用户设置的命令颜色");
 gm->clearSelection();require(gm->item(0,3)->foreground().color()==QColor("#00ff00"),"GM清除选择后命令颜色仍保留");gmKeyword->clear();
 writeBytes(gmPath,gbk(";外部更改\r\n1,0,测试描述,外部命令\r\n"));gm->item(0,3)->setText("冲突修改");require(readBytes(gmPath).contains(gbk("外部命令")),"GM自动保存不会覆盖外部修改");require(!errors.isEmpty(),"自动保存冲突明确报告");errors=QJsonArray();
 window.tabs->setCurrentIndex(6);window.m2Tabs->setCurrentIndex(0);auto npc=static_cast<FileGrid*>(window.m2Tabs->widget(0));
 auto npcScript=pathJoin(env.envir,"PsNpcscripts/测试脚本-3.txt");QDir().mkpath(QFileInfo(npcScript).absolutePath());writeBytes(npcScript,gbk(";隔离NPC脚本\r\n"));auto npcPath=pathJoin(env.envir,"PsNpcScript.txt");writeBytes(npcPath,gbk(";注释\r\n测试脚本 3 24 16 测试NPC 0 8 0 0\r\n其他脚本 4 30 40 其他NPC 0 8 0 0\r\n"));click(npc,2940);auto query=npc->findChild<QComboBox*>("reference_3640");require(query&&query->count()==2&&query->itemText(0)=="NPC名称"&&query->itemText(1)=="脚本名称","NPC只保留两种查询条件");npc->table->item(0,5)->setText("新NPC");click(npc,2970);auto saved=decode(readBytes(npcPath));require(saved.contains("测试脚本\t3\t24\t16\t新NPC")&&!saved.contains("1\t测试脚本"),"NPC保存不把界面序号写入脚本");require(npc->table->cellWidget(0,10)&&npc->table->cellWidget(0,10)->findChildren<QPushButton*>().size()==2,"有效NPC脚本显示定位与打开按钮");shot("NPC-模拟加载");
 window.m2Tabs->setCurrentIndex(1);auto monster=static_cast<FileGrid*>(window.m2Tabs->widget(1));auto monsterPath=pathJoin(env.envir,"mongen.txt");writeBytes(monsterPath,gbk(";保留注释\r\n3 10 20 ;测试怪物 5 3 60\r\n3 30 40 正常怪物 5 2 60 25 问候\r\n"));click(monster,3110);
 require(monster->table->item(0,4)->foreground().color()==QColor(Qt::red)&&monster->table->item(1,4)->foreground().color()!=QColor(Qt::red),"怪物禁用颜色由怪物名称中的分号决定");monster->table->item(0,4)->setText("启用怪物");click(monster,3100);saved=decode(readBytes(monsterPath));require(saved.contains("3\t10\t20\t启用怪物\t5\t3\t60")&&saved.contains("正常怪物 5 2 60 25 问候"),"怪物可选字段及未修改行保留");shot("怪物分布-模拟加载");
 // Invalid coordinates must never be saved and then disappear on reload.
 for(int page=0;page<2;++page){
  window.m2Tabs->setCurrentIndex(page);auto grid=page==0?npc:monster;auto path=page==0?npcPath:monsterPath;
  const int saveId=page==0?2970:3100,loadId=page==0?2940:3110,x=page==0?3:2;
  const auto before=readBytes(path);const int count=grid->table->rowCount();
  for(int column:{x,x+1}){auto cell=grid->table->item(0,column);auto previous=cell->text();cell->setText("invalid-coordinate");click(grid,saveId);
   require(!errors.isEmpty()&&errors.last().toString().contains("必须为整数")&&readBytes(path)==before&&grid->dirty()&&grid->table->rowCount()==count,"非法坐标保存明确拒绝且磁盘、行数与待编辑内容保留："+QString::number(page)+":"+QString::number(column));errors=QJsonArray();cell->setText(previous);
  }
  // Returning to the original valid value must permit a normal save/reload.
  click(grid,saveId);require(!grid->dirty()&&grid->table->rowCount()==count,"修正坐标后可正常保存重新加载且原行仍在："+QString::number(page));
  click(grid,loadId);require(grid->table->rowCount()==count,"坐标校验后的文件可再次正常读取："+QString::number(page));
 }
 window.m2Tabs->setCurrentIndex(2);auto maps=window.m2Tabs->widget(2);writeBytes(pathJoin(env.envir,"MapInfo.txt"),gbk("[3 测试地图]\r\n[4 另一地图]\r\n"));click(maps,3200);auto keyword=maps->findChild<QLineEdit*>("reference_3220");keyword->setText("测试");click(maps,3210);auto all=maps->findChild<QTableWidget*>("reference_3190"),filtered=maps->findChild<QTableWidget*>("reference_3180");require(all->rowCount()==2&&filtered->rowCount()==1&&filtered->item(0,2)->text()=="测试地图","地图查询左侧保留全部、右侧显示结果");require(all->verticalHeader()->defaultSectionSize()==16&&filtered->verticalHeader()->defaultSectionSize()==16,"地图查询后仍保持16像素行高");shot("地图-模拟查询");
 window.m2Tabs->setCurrentIndex(3);auto exp=static_cast<FileGrid*>(window.m2Tabs->widget(3));auto expPath=pathJoin(env.mir,"Share/PlayerUpgradeExp.ini");QByteArray expData=";experience\r\n";for(int n=1;n<=30;++n)expData+=("LEVEL_"+QString::number(n)+"="+QString::number(n*100)+"\r\n").toLatin1();writeBytes(expPath,expData);click(exp,3270);require(exp->table->rowCount()==80,"经验加载后保留50个新增位置");exp->table->item(0,1)->setText("150");click(exp,3260);require(readBytes(expPath).contains("LEVEL_1=150\r\n")&&readBytes(expPath).contains("LEVEL_30=3000\r\n"),"经验保存只改对应等级");shot("升级经验-模拟加载");
 window.tabs->setCurrentIndex(3);QVector<QStringList> accountRows;for(int n=1;n<=24;++n)accountRows<<QStringList{QString::number(n),"测试账号"+QString::number(n),"test-pass","test-code","pt"+QString::number(n),"测试角色"+QString::number(n),"0","0","1","37","1500","0","100","0"};QStringList accountHeaders;for(int c=0;c<window.accountTable->columnCount();++c)accountHeaders<<window.accountTable->horizontalHeaderItem(c)->text();fillTable(window.accountTable,accountHeaders,accountRows);shot("账号角色-模拟加载");
 {
 window.tabs->setCurrentIndex(5);window.superTabs->setCurrentIndex(0);click(window.tabs->widget(5),2380);
 auto help=window.findChild<QDialog*>("onlineInstructions");auto helpText=window.findChild<ReferenceTextEdit*>("onlineInstructionsText");
 require(help&&help->isVisible()&&help->windowTitle()=="说明书"&&help->size()==QSize(531,343),"在线说明打开独立原版尺寸窗口");
 require(helpText&&helpText->toPlainText()==QString::fromUtf8(readBytes(":/resources/online-help.txt"))&&helpText->font().pixelSize()==12&&helpText->toPlainText().endsWith("有没有操作成功"),"在线说明完整原文与12像素字体");
 help->close();click(window.tabs->widget(5),2380);require(window.findChildren<QDialog*>("onlineInstructions").size()==1&&help->isVisible(),"重复打开说明复用同一窗口");help->close();
 }
 // An injected read source exercises refresh routing without touching any engine.
 auto reads=std::make_shared<std::atomic_int>(0);window.validationPlayers=[reads]{int call=++*reads;Player player;player.name=call==1?"测试角色":"下拉新角色";player.address=4096;player.info={{"addr",4096},{"name",player.name},{"map","3"},{"x",24},{"y",16},{"level",37},{"job","战士"},{"hp",QJsonArray{100,100}},{"mp",QJsonArray{50,50}},{"exp",QJsonArray{0,1000}}};QJsonArray equipment;for(int n=0;n<14;++n)equipment.append(QJsonObject{{"name","测试物品"+QString::number(n+1)},{"position",n},{"quantity",1},{"bag",true},{"addpa",QJsonArray{0,1,2,3,4}}});player.info["bag"]=equipment;return QVector<Player>{player};};
 window.tabs->setCurrentIndex(5);window.superTabs->setCurrentIndex(0);QElapsedTimer quiet;quiet.start();while(quiet.elapsed()<5200){QApplication::processEvents();QThread::msleep(10);}require(reads->load()==0,"在线页停留不触发定时读取");click(window.tabs->widget(5),1360);idle();require(reads->load()==1&&window.onlineTable->rowCount()==1,"点击刷新按钮读取一次在线角色");shot("在线玩家-模拟加载");
 {
  require(window.onlineTable->columnCount()==24&&window.onlineTable->horizontalHeaderItem(17)->text()=="PK值"&&window.onlineTable->horizontalHeaderItem(19)->text()=="声望"&&window.onlineTable->horizontalHeaderItem(23)->text()=="GM等级"&&window.onlineTable->isColumnHidden(22),"在线人物完整列顺序与隐藏地址列");
  for(int c=0;c<24;++c)require(bool(window.onlineTable->item(0,c)->flags()&Qt::ItemIsEditable)==(c>=5&&c!=6&&c!=22),"在线属性编辑范围："+QString::number(c));
  int edits=0;QString editedKey;QJsonValue editedValue;bool editedHero=false;
  window.validationAttribute=[&](const Player &player,const QJsonObject&,const QString &key,const QJsonValue &value,bool hero){if(player.name!="测试角色")fail("属性编辑未绑定原在线角色");++edits;editedKey=key;editedValue=value;editedHero=hero;};
  window.onlineTable->item(0,5)->setText("42");idle();require(edits==1&&editedKey=="level"&&editedValue.toInt()==42&&!editedHero&&window.players[0].info["level"].toInt()==42&&window.onlineTable->item(0,5)->text()=="42","在线人物属性提交并更新本地快照");
  const int previousErrors=errors.size();window.onlineTable->item(0,7)->setText("100");QApplication::processEvents();require(edits==1&&window.onlineTable->item(0,7)->text()=="100/100"&&errors.size()==previousErrors+1&&errors.last().toString().contains("100/100"),"成对属性格式错误提示与原版示例一致且未写入");errors.removeLast();
  window.onlineTable->item(0,7)->setText("150/250");idle();require(edits==2&&editedKey=="hp"&&editedValue.toArray()==QJsonArray{150,250},"生命属性成对提交");
  window.players[0].info["hero"]=QJsonObject{{"name","测试英雄"},{"addr",1024},{"map","3"},{"level",20},{"job_code",1},{"luck",-2},{"hp",QJsonArray{40,80}}};window.populateOnline();
  require(window.heroTable->columnCount()==17&&window.heroTable->isColumnHidden(16)&&window.heroTable->item(0,5)->text()=="法师"&&window.heroTable->item(0,15)->text()=="-2","英雄职业幸运值和隐藏列");
  for(int c=0;c<17;++c)require(bool(window.heroTable->item(0,c)->flags()&Qt::ItemIsEditable)==(c>=4&&c!=5&&c!=16),"英雄属性编辑范围："+QString::number(c));
  window.heroTable->item(0,4)->setText("25");idle();require(edits==3&&editedHero&&editedKey=="level"&&window.players[0].info["hero"].toObject()["level"].toInt()==25&&window.players[0].info["level"].toInt()==42,"英雄修改不会写到主号");
  QApplication::setActiveWindow(&window);window.onlineTable->setCurrentCell(0,5);window.onlineTable->setFocus();window.onlineTable->editItem(window.onlineTable->item(0,5));QApplication::processEvents();
  auto attributeEditor=window.onlineTable->findChild<QLineEdit*>();require(attributeEditor,"在线属性编辑使用单元格输入框");attributeEditor->setFocus();QApplication::processEvents();require(QApplication::focusWidget()==attributeEditor,"属性输入框获得编辑焦点");attributeEditor->setText("43");
  QMouseEvent outside(QEvent::MouseButtonPress,QPointF(1,1),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(window.findChild<QPushButton*>("reference_2380"),&outside);idle();
  require(edits==4&&window.onlineTable->item(0,5)->text()=="43"&&window.players[0].info["level"].toInt()==43,"点击其他区域提交属性编辑一次");
  window.validationAttribute=[](const Player&,const QJsonObject&,const QString&,const QJsonValue&,bool){fail("隔离模拟：角色已离线");};const int beforeFailure=errors.size();window.heroTable->item(0,4)->setText("30");idle();require(errors.size()==beforeFailure+1&&window.heroTable->item(0,4)->text()=="25"&&window.players[0].info["hero"].toObject()["level"].toInt()==25,"属性提交失败保留旧值并解除任务状态");errors.removeLast();
  window.validationAttribute={};require(reads->load()==1,"属性编辑不会自动刷新在线角色");
 }
 window.superTabs->setCurrentIndex(2);QApplication::processEvents();window.roleCombo->setFocus();window.roleCombo->showPopup();idle();window.roleCombo->hidePopup();
 {
  auto combo=window.roleCombo;QApplication::setActiveWindow(&window);combo->setFocus();QApplication::processEvents();
  require(combo->hasFocus(),"角色下拉选择后保持焦点以复现白底白字条件");
  const int selected=combo->currentIndex();
  auto visibleText=[&]{
   QStyleOptionComboBox option;option.initFrom(combo);option.rect=combo->rect();
   auto rect=combo->style()->subControlRect(QStyle::CC_ComboBox,&option,QStyle::SC_ComboBoxEditField,combo).adjusted(2,2,-2,-2);
   auto text=combo->grab().toImage();combo->setCurrentIndex(-1);auto empty=combo->grab().toImage();combo->setCurrentIndex(selected);
   int darkText=0;for(int y=rect.top();y<=rect.bottom();++y)for(int x=rect.left();x<=rect.right();++x){auto c=text.pixelColor(x,y);if(c!=empty.pixelColor(x,y)&&c.red()<128&&c.green()<128&&c.blue()<128)++darkText;}
   return darkText>10;
  };
  require(visibleText(),"角色框有焦点且下拉收起后实际绘制深色姓名");
  require(combo->grab().save(pathJoin(directory,"角色下拉-选中有焦点.png")),"保存角色选中有焦点画面");
  combo->clearFocus();QApplication::processEvents();require(visibleText()&&combo->currentText()=="下拉新角色","角色框失去焦点仍显示同一姓名");
 }
 require(reads->load()==2&&window.roleCombo->currentText()=="下拉新角色","其他功能下拉角色框仍触发刷新");require(window.onlineTable->item(0,2)->text()=="测试角色"&&window.players[0].name=="测试角色","下拉角色刷新不改动在线列表及其操作对象");window.superTabs->setCurrentIndex(0);window.populateOnline();require(reads->load()==2,"切页和查看缓存数据不会额外读取");

 // Confiscation follows the reference's direct action and successful-row removal.
 {
  const auto savedPlayers=window.players;const int beforeErrors=errors.size();int calls=0;bool lastHero=false;
  window.validationConfiscate=[&](const Player &player,const QJsonObject&,bool hero){if(player.name!="测试角色")fail("没收对象错误");++calls;lastHero=hero;};
  const int rows=window.equipmentTable->rowCount();
  auto pressFirst=[&]{auto panel=window.equipmentTable->cellWidget(0,10);require(panel&&panel->findChild<QPushButton*>(),"存在没收行按钮");panel->findChild<QPushButton*>()->click();};
  pressFirst();idle();require(calls==1&&errors.size()==beforeErrors&&window.equipmentTable->rowCount()==rows-1&&window.players[0].info["bag"].toArray().size()==rows-1,"没收直接执行且成功后移除对应行和物品缓存");
  window.populateOnline();require(window.equipmentTable->rowCount()==rows-1,"重新查看装备不会复活已没收的缓存物品");
  auto armor=QJsonObject{{"name","测试衣服"},{"position",0},{"quantity",1},{"bag",false},{"addpa",QJsonArray{0,0,0,0,0}}};
  window.players[0].info["equipment"]=QJsonArray{armor};window.populateOnline();pressFirst();idle();require(calls==2&&!lastHero&&window.players[0].info["equipment"].toArray().isEmpty(),"穿戴装备没收后清除对应缓存槽");
  auto stacked=armor;stacked["name"]="测试叠加物品";stacked["bag"]=true;stacked["stacked"]=true;stacked["quantity"]=3;
  window.players[0].info["bag"]=QJsonArray{stacked};window.populateOnline();pressFirst();idle();require(calls==3&&window.equipmentTable->rowCount()==0&&window.players[0].info["bag"].toArray()[0].toObject()["quantity"].toInt()==2,"叠加物品每次没收一件并按原版移除当前显示行");
  window.populateOnline();require(window.equipmentTable->item(0,4)->text()=="2","再次查看叠加物品显示剩余数量");
  window.validationConfiscate=[](const Player&,const QJsonObject&,bool){fail("隔离模拟：物品已改变");};pressFirst();idle();require(errors.size()==beforeErrors+1&&window.equipmentTable->rowCount()==1&&window.equipmentTable->item(0,4)->text()=="2","没收失败保留原行且不冒充成功");errors.removeLast();
  QSemaphore entered,release;window.validationConfiscate=[&](const Player&,const QJsonObject&,bool){entered.release();release.acquire();};pressFirst();
  if(!entered.tryAcquire(1,5000)){release.release();fail("没收隔离任务未启动");}
  Player other=window.players[0];other.name="另一角色";other.address=8192;other.info["name"]=other.name;other.info["addr"]=8192;window.players<<other;window.selectedOnlineRow=1;window.populateOnline();release.release();idle();
  require(window.equipmentTable->rowCount()==1&&window.equipmentTable->item(0,4)->text()=="2"&&window.players[0].info["bag"].toArray()[0].toObject()["quantity"].toInt()==1,"没收异步完成不误删后来选中角色的装备行");
  window.players=savedPlayers;window.selectedOnlineRow=0;window.validationConfiscate={};window.populateOnline();require(reads->load()==2,"没收成功和失败均不触发在线列表自动刷新");
 }
 // Editing must advance the snapshot used by subsequent edits and row actions.
 {
  const auto savedPlayers=window.players;int edits=0;QJsonObject received;
  QJsonObject stacked{{"name","编辑测试叠加物品"},{"position",0},{"quantity",3},{"bag",true},{"stacked",true},{"addpa",QJsonArray{0,0,0,0,0}}};
  window.players[0].info["equipment"]=QJsonArray{};window.players[0].info["bag"]=QJsonArray{stacked};window.populateOnline();
  window.validationEquipment=[&](const Player&,const QJsonObject &before,const QVector<int>&,int,bool){received=before;++edits;};
  window.equipmentTable->item(0,4)->setText("5");idle();
  require(edits==1&&received["quantity"].toInt()==3&&window.equipmentTable->item(0,4)->text()=="5"&&window.equipmentSnapshots[0].second["quantity"].toInt()==5&&window.players[0].info["bag"].toArray()[0].toObject()["quantity"].toInt()==5,"数量编辑成功立即更新单元格和后续操作快照");
  window.equipmentTable->item(0,5)->setText("7");idle();window.equipmentTable->item(0,6)->setText("9");idle();
  require(edits==3&&received["quantity"].toInt()==5&&received["addpa"].toArray()[0].toInt()==7&&window.equipmentSnapshots[0].second["addpa"].toArray()[1].toInt()==9,"连续AddPa编辑沿用最近成功的数量和其他属性");
  window.validationConfiscate=[&](const Player&,const QJsonObject &before,bool){received=before;};
  window.equipmentTable->cellWidget(0,10)->findChild<QPushButton*>()->click();idle();
  require(received["quantity"].toInt()==5&&received["addpa"].toArray()[1].toInt()==9&&window.equipmentTable->rowCount()==0&&window.players[0].info["bag"].toArray()[0].toObject()["quantity"].toInt()==4,"编辑后直接没收按钮使用新快照且叠加剩余数量正确");
  window.populateOnline();const int beforeErrors=errors.size();
  window.validationEquipment=[](const Player&,const QJsonObject&,const QVector<int>&,int,bool){fail("隔离模拟：装备已改变");};
  window.equipmentTable->item(0,4)->setText("6");idle();
  require(errors.size()==beforeErrors+1&&window.equipmentTable->item(0,4)->text()=="4"&&window.equipmentSnapshots[0].second["quantity"].toInt()==4,"装备编辑失败保留原值和快照");errors.removeLast();
  QSemaphore entered,release;auto editGuard=releaseOnExit(release);
  window.validationEquipment=[&](const Player&,const QJsonObject&,const QVector<int>&,int,bool){entered.release();release.acquire();};
  window.equipmentTable->item(0,4)->setText("6");if(!entered.tryAcquire(1,5000))fail("装备编辑隔离任务未启动");
  Player other=window.players[0];other.name="另一编辑角色";other.address=8192;other.info["name"]=other.name;other.info["addr"]=8192;window.players<<other;window.selectedOnlineRow=1;window.populateOnline();release.release();idle();
  require(window.equipmentTable->item(0,4)->text()=="4"&&window.players[0].info["bag"].toArray()[0].toObject()["quantity"].toInt()==6,"装备编辑异步完成不覆盖后来选中角色的行");
  window.selectedOnlineRow=0;window.populateOnline();
  window.equipmentTable->item(0,4)->setText("8");if(!entered.tryAcquire(1,5000))fail("英雄切页隔离任务未启动");
  auto hero=window.players[0].info["hero"].toObject();hero["equipment"]=QJsonArray{};hero["bag"]=QJsonArray{stacked};window.players[0].info["hero"]=hero;window.showingHeroEquipment=true;window.populateOnline();release.release();idle();
  require(window.equipmentTable->item(0,4)->text()=="3"&&window.players[0].info["bag"].toArray()[0].toObject()["quantity"].toInt()==8,"人物装备编辑完成不覆盖后来切换的英雄装备");
  window.players=savedPlayers;window.selectedOnlineRow=0;window.showingHeroEquipment=false;window.validationEquipment={};window.validationConfiscate={};window.populateOnline();
  require(reads->load()==2,"装备编辑成功和失败均不触发在线角色自动刷新");
 }
 // Route real page buttons through isolated providers, never a game process.
 window.superTabs->setCurrentIndex(2);
 {
  QString routed;
  window.validationGmAction=[&](const QString &action,const Player&,int &count){routed=action;count=action=="mail"?1:0;return QString("隔离角色操作完成");};
  const int before=errors.size();
  click(window.tabs->widget(5),1670);idle();require(routed=="kick"&&errors.size()==before,"踢下线直接执行而不插入确认框");
  click(window.tabs->widget(5),1840);idle();require(routed=="die"&&errors.size()==before,"自杀直接执行而不插入确认框");
  window.gmNumber["mail_amount"]->setText("0");window.mailItems->setPlainText("金条 1");
  guard.stop();bool matched=false;
  QTimer resultObserver;QObject::connect(&resultObserver,&QTimer::timeout,&window,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;matched=box->windowTitle()=="温馨提示："&&box->text()=="已发送1个邮件"&&box->icon()==QMessageBox::NoIcon&&box->standardButtons()==QMessageBox::Ok;box->done(QMessageBox::Ok);});resultObserver.start(10);
  click(window.tabs->widget(5),2240);idle();require(routed=="mail"&&matched,"邮件直接提交且确认完成后显示原版发送数量提示");
  resultObserver.stop();guard.start();window.validationGmAction={};window.mailItems->clear();window.gmNumber["mail_amount"]->clear();
 }
 window.gmNumber["mail_amount"]->setText("-");window.validationVariable=[](const Player &,const QString &kind,int task,int field){return (kind=="v"?1000:-1000)+task+field;};
 for(auto kind:{QString("v"),QString("s")}){
  window.gmNumber[kind+"task"]->setText("3");window.gmNumber[kind+"field"]->setText("2");window.gmNumber[kind+"value"]->clear();
  click(window.tabs->widget(5),kind=="v"?1970:2060);idle();require(window.gmNumber[kind+"value"]->text()==(kind=="v"?"1005":"-995"),"读取变量回填数值框："+kind);
 }
 QSemaphore variableRelease;auto variableGuard=releaseOnExit(variableRelease);window.validationVariable=[&](const Player&,const QString&,int,int){variableRelease.acquire();return 99;};
 click(window.tabs->widget(5),1970);window.gmNumber["vvalue"]->setText("手动编辑");variableRelease.release();idle();require(window.gmNumber["vvalue"]->text()=="手动编辑","异步变量结果不覆盖后来输入的值");window.gmNumber["vvalue"]->clear();window.validationVariable={};window.gmNumber["mail_amount"]->clear();
 window.reloadMap->setText("不应使用的地图");window.reloadNpc->setText("不应使用的NPC");
 QString routedAction,routedMap,routedNpc;QSemaphore reloadRelease;auto reloadGuard=releaseOnExit(reloadRelease);
 window.validationReload=[&](const QString &action,const QString &map,const QString &npc,const QString&){routedAction=action;routedMap=map;routedNpc=npc;reloadRelease.acquire();return QString("隔离重载完成");};
 window.tabs->setCurrentIndex(6);window.m2Tabs->setCurrentIndex(0);click(npc,3020);
 require(!npc->findChild<QPushButton*>("reference_3020")->isEnabled()&&window.findChild<QPushButton*>("reference_2210")->isEnabled(),"M2大刷NPC只禁用本页按钮");reloadRelease.release();idle();require(routedAction=="大刷NPC"&&routedMap.isEmpty()&&routedNpc.isEmpty(),"M2大刷NPC不携带超级GM页筛选条件");
 window.m2Tabs->setCurrentIndex(1);guard.stop();bool monsterNotice=false;
 QTimer monsterNoticeTimer;QObject::connect(&monsterNoticeTimer,&QTimer::timeout,&window,[&]{if(auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){monsterNotice=box->windowTitle()=="信息："&&box->text()=="MonGen.txt已重加载"&&box->icon()==QMessageBox::NoIcon&&box->standardButtons()==QMessageBox::Ok;box->done(QMessageBox::Ok);}});monsterNoticeTimer.start(10);
 window.validationReload=[&](const QString &action,const QString &map,const QString &npc,const QString &monsters){routedAction=action;routedMap=map;routedNpc=npc;reloadRelease.acquire();if(!monsters.isEmpty())fail("怪物分布错误携带爆率筛选");return QString("MonGen.txt已重加载");};
 window.reloadMonsters->setText("不应使用的爆率筛选");click(window.m2Tabs->widget(1),3050);
 require(window.findChild<QPushButton*>("reference_3050")->isEnabled()&&window.findChild<QPushButton*>("reference_2210")->isEnabled(),"怪物分布重载保留原版按钮状态且不禁用超级GM按钮");reloadRelease.release();idle();
 require(routedAction=="重载怪物分布"&&routedMap.isEmpty()&&routedNpc.isEmpty()&&monsterNotice,"怪物分布独立路由且成功弹窗匹配原版");monsterNoticeTimer.stop();guard.start();window.reloadMonsters->clear();
 window.validationReload=[&](const QString &action,const QString &map,const QString &npc,const QString&){routedAction=action;routedMap=map;routedNpc=npc;reloadRelease.acquire();return QString("隔离重载完成");};
 window.tabs->setCurrentIndex(5);window.superTabs->setCurrentIndex(1);click(window.tabs->widget(5),2210);
 require(!window.findChild<QPushButton*>("reference_1370")->isEnabled()&&!window.findChild<QPushButton*>("reference_1390")->isEnabled(),"超级GM重载联动禁用四个关联按钮");reloadRelease.release();idle();require(routedAction=="重载NPC"&&routedMap=="不应使用的地图"&&routedNpc=="不应使用的NPC","超级GM重载保留本页筛选条件");window.validationReload={};window.reloadMap->clear();window.reloadNpc->clear();
 bool failureFinished=false;int failureCalls=0;
 background(&window,[]{return 1;},[](int){fail("模拟结果处理异常");},[&](QString){++failureCalls;fail("模拟错误处理异常");},[&]{failureFinished=true;});
 QElapsedTimer callbackWait;callbackWait.start();while(!failureFinished&&callbackWait.elapsed()<3000){QApplication::processEvents();QThread::msleep(5);}require(failureFinished&&failureCalls==1,"错误回调异常仍收尾且不会重复调用失败回调");
 for(auto grid:window.grids){grid->data.columns.clear();for(auto value:readJson(":/resources/attribute-fields.json").object()[grid->label].toArray()){auto pair=value.toArray();Column col;col.name=pair[0].toString();col.type="varchar(64)";grid->data.columns<<col;}for(int n=0;n<24;++n){QVector<QVariant> row;for(auto col:grid->data.columns)row<<(col.name.contains("name",Qt::CaseInsensitive)?QVariant("模拟记录"+QString::number(n+1)):QVariant(n+1));grid->data.rows<<row;}grid->populate();window.tabs->setCurrentWidget(grid);shot(grid->label+"-模拟加载");}
 window.tabs->setCurrentIndex(3);require(window.accountType->count()==3&&window.accountType->itemText(0)=="账号"&&window.accountType->itemText(1)=="角色"&&window.accountType->itemText(2)=="GM等级","账号查询选项及顺序与原版一致");
 window.accountTable->item(1,11)->setText("7");window.accountType->setCurrentIndex(2);window.accountWord->setText("7");click(window.tabs->widget(3),2640);require(!window.accountTable->isRowHidden(1)&&window.accountTable->isRowHidden(0),"GM等级查询使用等级列而非PTID");window.accountWord->clear();click(window.tabs->widget(3),2640);
 window.tabs->setCurrentIndex(4);auto color=static_cast<ColorCombo*>(commands->findChild<QComboBox*>("reference_590"));color->showPopup();QApplication::processEvents();auto palette=color->findChild<QWidget*>("gmColorPalette");require(palette&&palette->size()==QSize(130,128),"GM展开32色色块面板");require(palette->grab().save(pathJoin(directory,"GM颜色面板.png")),"保存GM色块面板截图");QMouseEvent pick(QEvent::MouseButtonRelease,QPointF(100,28),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(palette,&pick);require(color->currentData().toString()=="#ff0000"&&!palette->isVisible(),"点击红色色块更新选择并关闭面板");gm->setCurrentCell(0,1);click(commands,600);require(gm->item(0,3)->foreground().color()==Qt::red,"选中色块应用到整行命令");
 {
  auto beforeCommands=readBytes(gmPath);auto original=color->currentData();int count=color->count();
  color->showPopup();QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(palette,&escape);
  require(!palette->isVisible()&&color->currentData()==original,"GM色板Esc取消保留选择");
  bool captions=false,geometry=false,labels=false,dynamicText=false,captured=false;
  QTimer::singleShot(100,&window,[&]{
   auto dialog=qobject_cast<QColorDialog*>(QApplication::activeModalWidget());if(!dialog)return;
   auto box=dialog->findChild<QDialogButtonBox*>();if(box){QEvent language(QEvent::LanguageChange);QApplication::sendEvent(box,&language);}captions=box&&box->button(QDialogButtonBox::Ok)->text()=="确定"&&box->button(QDialogButtonBox::Cancel)->text()=="取消";
   geometry=box&&box->button(QDialogButtonBox::Ok)->width()>=75&&box->button(QDialogButtonBox::Cancel)->width()>=75&&box->button(QDialogButtonBox::Ok)->height()>=23;
   QStringList texts;for(auto label:dialog->findChildren<QLabel*>())texts<<QString(label->text()).remove('&');
   labels=texts.contains("基本颜色(B)")&&texts.contains("自定义颜色(C)")&&texts.contains("颜色代码(H)：");
   dynamicText=QCoreApplication::translate("QColorDialog","Cursor at %1, %2\nPress ESC to cancel").contains("按 Esc 取消");
   captured=dialog->grab().save(pathJoin(directory,"GM其它颜色-中文弹窗.png"));dialog->setCurrentColor(QColor("#123456"));dialog->reject();
  });
  color->showPopup();QMouseEvent other(QEvent::MouseButtonRelease,QPointF(65,110),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(palette,&other);
  require(captions&&labels&&dynamicText,"GM其它颜色延迟显示和语言刷新后仍保持中文");
  require(geometry&&captured,"GM颜色确认取消按钮尺寸及截图");
  require(color->currentData()==original&&color->count()==count,"GM其它颜色取消不新增颜色或改变选择");
  auto acceptCustom=[&]{
   QTimer::singleShot(0,&window,[&]{auto dialog=qobject_cast<QColorDialog*>(QApplication::activeModalWidget());if(dialog){dialog->setCurrentColor(QColor("#123456"));dialog->accept();}});
   color->showPopup();QMouseEvent event(QEvent::MouseButtonRelease,QPointF(65,110),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(palette,&event);
  };
  acceptCustom();require(color->currentData().toString()=="#123456"&&color->count()==count+1,"GM自定义颜色确认可选择新增值");
  acceptCustom();require(color->count()==count+1,"GM重复确认同一自定义颜色不重复添加");
  require(readBytes(gmPath)==beforeCommands,"GM仅选颜色不提前改写命令文件");
  color->setCurrentIndex(color->findData(original));require(color->currentData()==original,"GM颜色分支恢复原选择");
 }
 window.tabs->setCurrentIndex(5);window.superTabs->setCurrentIndex(0);click(window.tabs->widget(5),3350);auto help=window.findChild<QDialog*>("crashInstructions");auto helpText=help?help->findChild<QTextEdit*>("crashInstructionsText"):nullptr;require(help&&help->windowTitle()=="说明书"&&helpText&&helpText->toPlainText().contains("第九步")&&!helpText->toPlainText().contains("958787895"),"崩溃说明恢复教程并去掉QQ联系句");require(help->grab().save(pathJoin(directory,"崩溃说明.png")),"保存崩溃说明截图");help->hide();
 window.superTabs->setCurrentIndex(2);shot("邮件说明-完整换行");
 window.tabs->setCurrentIndex(8);auto hot=window.tabs->widget(8);auto getInfo=hot->findChild<QPushButton*>("reference_500"),saveInfo=hot->findChild<QPushButton*>("reference_490");auto hotFiltered=hot->findChild<QTextEdit*>("hotFilteredFiles");require(hotFiltered&&hotFiltered->toPlainText().isEmpty()&&getInfo->isEnabled()&&!saveInfo->isEnabled(),"热更初始过滤区空白且仅获取可用");
 writeBytes(pathJoin(env.www,"project.manifest"),"{\"version\":\"1.0.0\",\"assets\":{}}");QDir().mkpath(pathJoin(env.www,"assets"));writeBytes(pathJoin(env.www,"assets/project.manifest"),"{}");click(hot,500);idle();require(!getInfo->isEnabled()&&saveInfo->isEnabled()&&hotFiltered->toPlainText().startsWith("过滤的文件：\n\nproject.manifest"),"热更获取后显示过滤标题并禁止重复获取");shot("热更-获取后");auto preview=hot->findChild<QTextEdit*>("reference_510")->toPlainText();getInfo->click();require(hot->findChild<QTextEdit*>("reference_510")->toPlainText()==preview&&!window.taskActive(),"禁用获取按钮不会再次发起任务");click(hot,490);idle();require(getInfo->isEnabled()&&!saveInfo->isEnabled()&&QFileInfo::exists(pathJoin(env.www,"version.manifest")),"热更保存成功后允许再次获取");
 auto items=window.grids[0];window.tabs->setCurrentWidget(items);QStringList itemQueries;for(int n=0;n<items->queryType->count();++n)itemQueries<<items->queryType->itemText(n);require(itemQueries==QStringList{"物品名称","标准模型","形状","消耗值","装备外显","装备内显","特殊参数"},"物品属性只显示原版七个查询选项");items->queryType->setCurrentText("特殊参数");int field=items->queryType->currentData().toInt();items->table->item(1,field)->setText("987654");items->search->setText("987654");items->table->setCurrentCell(0,0);items->find(1);require(items->table->currentRow()==1&&items->table->currentColumn()==field,"物品查询选项映射正确数据列");shot("物品属性-查询");
 window.tabs->setCurrentIndex(8);click(hot,500);idle();writeBytes(pathJoin(env.www,"assets/新增测试.txt"),"changed after preview");click(hot,490);idle();require(!errors.isEmpty()&&getInfo->isEnabled()&&saveInfo->isEnabled(),"热更过期预览保存失败后允许重新获取且保留预览");errors=QJsonArray();click(hot,500);idle();click(hot,490);idle();require(getInfo->isEnabled()&&!saveInfo->isEnabled(),"热更失败后重新获取可完成保存");
 window.tabs->setCurrentIndex(2);for(auto spec:QVector<QPair<int,QString>>{{150,"mud2.0/Mir200/Envir/AdminList.txt"},{160,"mud2.0/Mir200/Notice/Notice.txt"}}){auto panel=dataPage->findChild<QGroupBox*>("reference_"+QString::number(spec.first));int readId=spec.first==150?2440:2410,saveId=spec.first==150?2430:2400;writeBytes(pathJoin(env.root,spec.second),gbk("隔离测试原文\r\n"));click(panel,readId);require(!panel->findChild<QPushButton*>("reference_"+QString::number(readId))->isEnabled()&&panel->findChild<QPushButton*>("reference_"+QString::number(saveId))->isEnabled(),"文本分组读取后状态："+QString::number(spec.first));click(panel,saveId);require(panel->findChild<QPushButton*>("reference_"+QString::number(readId))->isEnabled()&&!panel->findChild<QPushButton*>("reference_"+QString::number(saveId))->isEnabled(),"文本分组保存后状态："+QString::number(spec.first));}
 auto base=dataPage->findChild<QGroupBox*>("reference_180");writeBytes(pathJoin(env.gs,"!Setup.txt"),"[Server]\r\nGMSuperCode=sample\r\n");click(base,2600);require(!base->findChild<QPushButton*>("reference_2600")->isEnabled()&&base->findChild<QPushButton*>("reference_2610")->isEnabled(),"基础数据读取后启用保存并锁定读取");click(base,2610);require(base->findChild<QPushButton*>("reference_2600")->isEnabled()&&!base->findChild<QPushButton*>("reference_2610")->isEnabled(),"基础数据保存后恢复读取");

 for(int g=1;g<window.grids.size();++g){
  auto grid=window.grids[g];QStringList choices;for(int n=0;n<grid->queryType->count();++n)choices<<grid->queryType->itemText(n);
  const auto expected=g==1?QStringList{"怪物名称","Race","RaceImg","是否不死","是否可观","Appr值","怪物等级"}:QStringList{"技能名称","技能编号","技能类型","技能效果","起手式","基础威力","最大威力"};
  require(choices==expected,grid->label+"查询选项及顺序匹配原版整程序");
  grid->queryType->setCurrentIndex(g==1?4:6);int column=grid->queryType->currentData().toInt();
  require(grid->table->horizontalHeaderItem(column)->text()==(g==1?QString("可否观测隐形"):QString("最大威力")),grid->label+"原版查询名称映射正确表头");
  grid->table->item(1,column)->setText("7654321");grid->search->setText("7654321");grid->table->setCurrentCell(0,0);grid->find(1);
  require(grid->table->currentRow()==1&&grid->table->currentColumn()==column,grid->label+"指定查询字段定位记录");
 }
 auto queryGrid=window.grids[0];queryGrid->queryType->setCurrentText("物品名称");queryGrid->search->setText("模拟记录");queryGrid->table->setCurrentCell(-1,-1);queryGrid->find(1);require(queryGrid->table->currentRow()==0,"属性页未选中记录时下一条从首行开始");queryGrid->table->setCurrentCell(-1,-1);queryGrid->find(-1);require(queryGrid->table->currentRow()==queryGrid->table->rowCount()-1,"属性页未选中记录时上一条从末行开始");
 // Exercise every lookup choice through its actual buttons, including wrap,
 // missing/empty input, visible painting with focus outside the table and Return.
 for(int g=0;g<window.grids.size();++g){
  auto grid=window.grids[g];window.tabs->setCurrentWidget(grid);const int down=QVector<int>{400,360,300,240}[g],up=down-10;
  for(int choice=0;choice<grid->queryType->count();++choice){
   grid->queryType->setCurrentIndex(choice);int column=grid->queryType->currentData().toInt();auto cell=grid->table->item(1,column);auto original=cell->text();{QSignalBlocker block(grid->table);cell->setText("SearchProbeAbC");}
   grid->search->setText("searchprobeabc");grid->table->setCurrentCell(0,0);grid->search->setFocus();click(grid,down);
   require(searchRowSelected(grid->table,1)&&!grid->table->hasFocus()&&searchRowPainted(grid->table,1),grid->label+"查询字段整行高亮："+grid->queryType->currentText());
   click(grid,up);require(searchRowSelected(grid->table,1),grid->label+"唯一匹配向上循环："+grid->queryType->currentText());
   {QSignalBlocker block(grid->table);cell->setText(original);}
  }
  grid->queryType->setCurrentIndex(0);grid->search->setText("模拟记录");grid->table->setCurrentCell(-1,-1);click(grid,down);require(searchRowSelected(grid->table,0),grid->label+"未选择时向下从首行开始");
  click(grid,up);require(searchRowSelected(grid->table,23)&&searchRowPainted(grid->table,23),grid->label+"向上循环末行并滚动显示高亮");
  click(grid,down);require(searchRowSelected(grid->table,0)&&searchRowPainted(grid->table,0),grid->label+"向下循环首行并滚动显示高亮");
  QMetaObject::invokeMethod(grid->search,"returnPressed",Qt::DirectConnection);require(searchRowSelected(grid->table,1),grid->label+"回车搜索选中下一整行");
  grid->search->setText("没有此记录");click(grid,down);require(searchRowSelected(grid->table,1),grid->label+"无匹配不改变选择");grid->search->clear();click(grid,up);require(searchRowSelected(grid->table,1),grid->label+"空搜索不改变选择");
  require(grid->edits.size()<=1,grid->label+"搜索不会新增待保存修改");shot(grid->label+"-搜索整行高亮");
 }
 window.tabs->setCurrentIndex(6);
 for(int page=0;page<2;++page){
  window.m2Tabs->setCurrentIndex(page);auto grid=page==0?npc:monster;auto search=grid->findChild<QLineEdit*>(page==0?"reference_3000":"reference_3080");const int down=page==0?2990:3070,up=down-10;auto title=page==0?QString("NPC信息"):QString("怪物分布");
  for(int choice=0;choice<(page==0?2:1);++choice){if(page==0)query->setCurrentIndex(choice);search->setText(page==0?(choice==0?"NPC":"脚本"):"怪物");grid->table->setCurrentCell(-1,-1);search->setFocus();click(grid,down);require(searchRowSelected(grid->table,0)&&searchRowPainted(grid->table,0),title+"搜索首行完整高亮："+QString::number(choice));click(grid,up);require(searchRowSelected(grid->table,1)&&searchRowPainted(grid->table,1),title+"向上循环跳过新增空行");click(grid,down);require(searchRowSelected(grid->table,0),title+"向下循环回到首行");}
  search->setText("不存在的记录");click(grid,down);require(searchRowSelected(grid->table,0),title+"无匹配保持选中行");search->clear();click(grid,up);require(searchRowSelected(grid->table,0)&&!grid->dirty(),title+"空搜索不改选择或文件");shot(title+"-搜索整行高亮");
 }
 window.tabs->setCurrentIndex(3);
 for(int choice=0;choice<3;++choice){window.accountType->setCurrentIndex(choice);window.accountWord->setText(choice==0?"测试账号2":choice==1?"测试角色2":"7");click(window.tabs->widget(3),2640);int visible=0;for(int r=0;r<window.accountTable->rowCount();++r)if(!window.accountTable->isRowHidden(r)){++visible;require(window.accountTable->item(r,window.accountType->currentData().toInt())->text().contains(window.accountWord->text()),"账号角色筛选结果符合当前查询字段");}require(visible>0,"账号角色三种条件均显示匹配记录");}
 window.accountWord->setText("不存在的账号角色");click(window.tabs->widget(3),2640);bool hidden=true;for(int r=0;r<window.accountTable->rowCount();++r)hidden=hidden&&window.accountTable->isRowHidden(r);require(hidden,"账号角色无匹配显示空结果");window.accountWord->clear();click(window.tabs->widget(3),2640);bool visible=true;for(int r=0;r<window.accountTable->rowCount();++r)visible=visible&&!window.accountTable->isRowHidden(r);require(visible,"账号角色清空查询恢复全部结果");
 window.tabs->setCurrentIndex(6);window.m2Tabs->setCurrentIndex(2);auto fuzzy=maps->findChild<QCheckBox*>("reference_3720");maps->findChild<QRadioButton*>("reference_3240")->click();fuzzy->setChecked(false);keyword->setText("4");click(maps,3210);require(filtered->rowCount()==1&&filtered->item(0,1)->text()=="4","地图ID精确查询结果正确");maps->findChild<QRadioButton*>("reference_3230")->click();keyword->setText("另一地图");click(maps,3210);require(filtered->rowCount()==1&&filtered->item(0,2)->text()=="另一地图","地图名称精确查询结果正确");keyword->setText("没有此地图");click(maps,3210);require(filtered->rowCount()==0&&all->rowCount()==2,"地图无匹配清空右侧结果但保留全部地图");fuzzy->setChecked(true);keyword->clear();click(maps,3210);require(filtered->rowCount()==2,"地图空白模糊查询恢复全部结果");
 {
  auto previousRoot=qEnvironmentVariable("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());
  LauncherWindow exitWindow(true);qputenv("TL_ROOT",previousRoot.toLocal8Bit());
  exitWindow.setAttribute(Qt::WA_DontShowOnScreen);exitWindow.show();exitWindow.stateTimer->stop();
  int choice=IDCANCEL,prompts=0,stops=0;bool stoppedEngines=false,stoppedDatabase=false;QSemaphore releaseExit;auto exitGuard=releaseOnExit(releaseExit);
  exitWindow.validationCloseChoice=[&]{++prompts;return choice;};
  exitWindow.validationExit=[&](bool engines,bool database){++stops;stoppedEngines=engines;stoppedDatabase=database;releaseExit.acquire();return QString("模拟退出完成");};
  exitWindow.announceActive=true;exitWindow.close();
  require(exitWindow.isVisible()&&exitWindow.announceActive&&prompts==1&&stops==0,"关闭选择取消保留窗口和公告任务");
  choice=IDYES;exitWindow.closeDb->setChecked(true);exitWindow.close();
  require(exitWindow.isVisible()&&exitWindow.busy&&!exitWindow.exitApproved,"一起关闭须等待引擎保存完成");
  releaseExit.release();QElapsedTimer wait;wait.start();while(exitWindow.isVisible()&&wait.elapsed()<10000){QApplication::processEvents();QThread::msleep(10);}
  require(!exitWindow.isVisible()&&stops==1&&stoppedEngines&&stoppedDatabase&&prompts==2,"一起关闭完成后退出且不重复询问");
 }
 {
  auto previousRoot=qEnvironmentVariable("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());LauncherWindow exitWindow(true);qputenv("TL_ROOT",previousRoot.toLocal8Bit());
  exitWindow.setAttribute(Qt::WA_DontShowOnScreen);exitWindow.show();exitWindow.stateTimer->stop();int stops=0;
  exitWindow.validationCloseChoice=[]{return IDNO;};exitWindow.validationExit=[&](bool,bool){++stops;return QString();};exitWindow.closeDb->setChecked(false);exitWindow.close();
  require(!exitWindow.isVisible()&&stops==0,"只关启动器且未勾选退出关库时不执行引擎或数据库关闭");
 }
 {
  auto previousRoot=qEnvironmentVariable("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());LauncherWindow exitWindow(true);qputenv("TL_ROOT",previousRoot.toLocal8Bit());
  exitWindow.setAttribute(Qt::WA_DontShowOnScreen);exitWindow.show();exitWindow.stateTimer->stop();exitWindow.validationCloseChoice=[]{return IDYES;};
  exitWindow.validationExit=[](bool,bool)->QString{fail("模拟引擎保存失败");};exitWindow.close();QElapsedTimer wait;wait.start();while(exitWindow.busy&&wait.elapsed()<10000){QApplication::processEvents();QThread::msleep(10);}
  require(exitWindow.isVisible()&&!exitWindow.busy&&!exitWindow.exitApproved&&!errors.isEmpty(),"引擎保存失败保留窗口并允许处理后重试");errors=QJsonArray();exitWindow.validationCloseChoice=[]{return IDNO;};exitWindow.closeDb->setChecked(false);exitWindow.close();
 }
 QMenu failingMenu;menuAction(failingMenu,"模拟打开缺失目录",&window,[&]{openPath(pathJoin(root,"不存在的目录"));})->trigger();require(!errors.isEmpty(),"菜单打开缺失目录会提示错误而不会异常退出");errors=QJsonArray();
 std::atomic_int initCalls{0};window.validationMysql=[&]{++initCalls;return QString("模拟MySQL初始化完成");};window.busy=true;window.initializeDatabase();require(initCalls==0,"其他任务执行中延后MySQL初始化");window.busy=false;
 QElapsedTimer initWait;initWait.start();while(initCalls==0&&initWait.elapsed()<3000){QApplication::processEvents();QThread::msleep(10);}idle();require(initCalls==1,"忙碌解除后首次MySQL初始化继续执行一次");require(enabled(3500)&&enabled(3510)&&enabled(3520)&&enabled(3530),"MySQL连接成功单独开放多账号合区按钮并保留单账号按钮状态");window.validationMysql={};
 guard.stop();window.hide();require(errors.isEmpty(),"其余隔离交互未出现错误弹窗");return {{"ok",true},{"checks",checks},{"data_source","isolated_fixture"},{"visual_verified",false}};
}
QJsonObject validateUi(const QString &root,const QString &directory,bool loadData){
 QDir().mkpath(directory);for(auto name:{"simsun.ttc","msyh.ttc","arial.ttf"}){auto path=pathJoin(qEnvironmentVariable("WINDIR","C:/Windows"),"Fonts/"+QString(name));if(QFileInfo::exists(path))QFontDatabase::addApplicationFont(path);}auto previous=qEnvironmentVariable("TL_ROOT");qputenv("TL_ROOT",root.toLocal8Bit());LauncherWindow window(true);qputenv("TL_ROOT",previous.toLocal8Bit());window.setAttribute(Qt::WA_DontShowOnScreen);window.show();QApplication::processEvents();QJsonArray pages;int number=0,geometryFailures=0,clippedCount=0;
 auto capture=[&](const QString &label){QApplication::processEvents();auto file=QString("%1-").arg(++number,2,10,QChar('0'))+label;file.replace('/','_');file.replace('\\','_');auto image=window.grab();if(!image.save(pathJoin(directory,file+".png")))fail("界面截图保存失败");QJsonArray clipped,controls;for(auto child:window.findChildren<QWidget*>()){if(!child->isVisibleTo(&window)||!child->parentWidget()||child->isWindow()||child->inherits("QScrollBar")||child->parentWidget()->inherits("QStackedWidget"))continue;if(child->parentWidget()->inherits("QAbstractScrollArea")||child->parentWidget()->objectName()=="qt_scrollarea_viewport")continue;auto rect=child->geometry();int id=child->property("referenceId").toInt();if(id){auto ref=referenceControl(id)["rect"].toArray();auto pos=child->mapTo(&window,QPoint());QRect expected(ref[0].toInt()-19,ref[1].toInt()-92,ref[2].toInt()-ref[0].toInt(),ref[3].toInt()-ref[1].toInt());QRect actual(pos,child->size());auto exception=child->property("referenceException").toString();if(actual!=expected&&exception.isEmpty())++geometryFailures;QJsonObject item{{"id",id},{"type",child->metaObject()->className()},{"actual",QJsonArray{actual.x(),actual.y(),actual.width(),actual.height()}},{"expected",QJsonArray{expected.x(),expected.y(),expected.width(),expected.height()}},{"geometry_match",actual==expected},{"font_pixels",child->font().pixelSize()},{"font_family",child->font().family()},{"exception",exception}};if(auto b=qobject_cast<QAbstractButton*>(child))item["text"]=b->text();if(auto l=qobject_cast<QLabel*>(child))item["text"]=l->text();if(auto table=qobject_cast<QTableWidget*>(child)){QJsonArray columns;for(int c=0;c<table->columnCount();++c)columns.append(QJsonObject{{"title",table->horizontalHeaderItem(c)?table->horizontalHeaderItem(c)->text():QString()},{"width",table->columnWidth(c)}});item["columns"]=columns;item["rows"]=table->rowCount();item["row_height"]=table->verticalHeader()->defaultSectionSize();item["header_height"]=table->horizontalHeader()->height();}controls.append(item);}if(rect.width()>0&&rect.height()>0&&!child->parentWidget()->rect().adjusted(-2,-2,2,2).contains(rect)){QString name=child->objectName();if(auto b=qobject_cast<QAbstractButton*>(child))name=b->text();else if(auto l=qobject_cast<QLabel*>(child))name=l->text();clipped.append(QString(child->metaObject()->className())+":"+name.left(80));}}clippedCount+=clipped.size();pages.append(QJsonObject{{"page",label},{"file",file+".png"},{"width",image.width()},{"height",image.height()},{"clipped",clipped},{"controls",controls}});};
 QJsonArray loadErrors;QTimer modalGuard;QObject::connect(&modalGuard,&QTimer::timeout,&window,[&]{for(auto top:QApplication::topLevelWidgets())if(auto box=qobject_cast<QMessageBox*>(top)){if(box->isVisible()){loadErrors.append(box->text());box->reject();}}});modalGuard.start(100);
 auto loadVisible=[&](const QString &label){bool requested=false;QVector<QPointer<QPushButton>> buttons;for(auto b:window.findChildren<QPushButton*>())buttons<<b;for(auto b:buttons){if(!b||!b->isVisibleTo(&window)||!QStringList{"读取","加载","加载数据","加载命令","刷新在线角色","刷新在线玩家"}.contains(b->text()))continue;b->click();requested=true;QElapsedTimer wait;wait.start();while(window.taskActive()&&wait.elapsed()<45000){QApplication::processEvents();QThread::msleep(10);}if(window.taskActive())fail("界面加载超时："+label);QApplication::processEvents();}if(requested){for(auto grid:window.grids)if(grid->isVisibleTo(&window)&&grid->status->text().startsWith("加载失败"))loadErrors.append(grid->status->text());capture(label+"_加载后");}};
 std::function<void(QTabWidget*,QString)> walk=[&](QTabWidget *tabs,QString prefix){int saved=tabs->currentIndex();for(int i=0;i<tabs->count();++i){tabs->setCurrentIndex(i);auto label=prefix.isEmpty()?tabs->tabText(i):prefix+"_"+tabs->tabText(i);capture(label);if(loadData)loadVisible(label);for(auto nested:tabs->currentWidget()->findChildren<QTabWidget*>()){QWidget *parent=nested->parentWidget();while(parent&&!qobject_cast<QTabWidget*>(parent))parent=parent->parentWidget();if(parent==tabs)walk(nested,label);}}tabs->setCurrentIndex(saved);};walk(window.tabs,{});modalGuard.stop();
 if(window.tabs->count()!=13)fail("主界面页数与原版不一致");
 window.hide();return {{"ok",geometryFailures==0&&clippedCount==0&&loadErrors.isEmpty()},{"visual_verified",false},{"mode",loadData?"live_readonly":"isolated_preview"},{"geometry_failures",geometryFailures},{"clipped_count",clippedCount},{"window_title",window.windowTitle()},{"main_tabs",window.tabs->count()},{"pages",pages},{"load_errors",loadErrors}};
}
}
