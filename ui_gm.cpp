#include "window.h"
#include "ui_reference.h"
namespace jl {
namespace {
const QVector<int> onlineWidths{44,210,60,60,60,33,33,65,65,60,60,60,60,60,33,33,50,33,60,60,60,60,0,50};
const QVector<int> heroWidths{60,60,60,60,33,33,65,65,60,60,60,60,60,33,33,50,0};
const QVector<int> equipmentWidths{40,60,70,80,60,60,60,60,60,60,200};
template<class T>T *put(T *w,QWidget *parent,int x,int y,int width,int height){w->setParent(parent);w->setGeometry(x,y,width,height);return w;}QString pairText(const QJsonValue &v){auto a=v.toArray();return a.size()==2?QString::number(a[0].toDouble(),'f',0)+"/"+QString::number(a[1].toDouble(),'f',0):QString();}}
QWidget *LauncherWindow::superPage(){
 auto w=referencePage();superTabs=referencePlace(new ReferenceTabs(true),w,1320);auto online=referencePage(true);
 onlineTable=referencePlace(new QTableWidget,online,1330);heroTable=referencePlace(new QTableWidget,online,1340);equipmentTable=referencePlace(new QTableWidget,online,1350);
 for(auto table:{onlineTable,heroTable,equipmentTable}){referenceTable(table);table->setEditTriggers(QAbstractItemView::NoEditTriggers);}
 fillTable(onlineTable,{"序号","功能操作","人物名","地图ID","坐标","等级","职业","生命值","魔法值","物防","魔防","物攻","魔攻","道攻","准确","敏捷","幸运值","PK值","金币","声望","元宝","灵符","","GM等级"},{});
 fillTable(heroTable,{"英雄","人物名","地图ID","坐标","等级","职业","生命值","魔法值","物防","魔防","物攻","魔攻","道攻","准确","敏捷","幸运值",""},{});
 fillTable(equipmentTable,{"序号","人物","部位","物品名","数量","AddPa1","AddPa2","AddPa3","AddPa4","AddPa5","功能操作"},{});
 for(auto table:{onlineTable,heroTable,equipmentTable})referenceTable(table);
 referenceColumns(onlineTable,onlineWidths);referenceColumns(heroTable,heroWidths);referenceColumns(equipmentTable,equipmentWidths);heroTable->setRowCount(1);
 connect(onlineTable,&QTableWidget::currentCellChanged,this,[this](int row,int,int oldRow,int){if(row!=oldRow&&row>=0&&row<players.size()){selectedOnlineRow=row;showingHeroEquipment=false;populateOnline();}});
 // Preserve the existing currency/experience operations without adding a column
 // to the reference layout. Refresh remains an explicit action after completion.
 onlineTable->setContextMenuPolicy(Qt::CustomContextMenu);
 connect(onlineTable,&QWidget::customContextMenuRequested,this,[this](QPoint point){
  auto cell=onlineTable->indexAt(point);if(!cell.isValid()||cell.row()>=players.size()||taskActive())return;auto player=players[cell.row()];QMenu menu;
  for(int index=1;index<=7;++index){auto title=QStringList{"增加元宝","扣除元宝","增加金币","扣除金币","增加灵符","扣除灵符","给予经验"}[index-1];menuAction(menu,title,this,[this,player,index,title]{if(taskActive())return;bool ok=false;int count=ReferenceInputDialog::getInt(this,title,player.name+"：数量",index==7?1000:1,1,99999999,1,&ok);if(!ok)return;auto e=env;job([e,player,index,count]{Runtime r(e);r.bind(player);if(index==7){if(!(r.invoke("Give",player.address,QString("经验"),count)&255))fail("引擎拒绝给予经验");return QString("经验给予接口已返回");}auto kind=index<=2?QString("yb"):index<=4?QString("gold"):QString("lf");r.currency(player.address,kind,index%2?count:-count);return QString("货币接口调用及余额回读完成");},[this](QString){log("操作已完成，请点击刷新在线玩家更新列表");});});}
  menu.exec(onlineTable->viewport()->mapToGlobal(point));
 });
 for(auto table:{onlineTable,heroTable}){table->setEditTriggers(QAbstractItemView::DoubleClicked);new CommitOnOutsideClick(table);connect(table,&QTableWidget::itemChanged,this,[this,table](QTableWidgetItem *item){editActorCell(item,table==heroTable);});}
 onlineTable->setColumnHidden(22,true);heroTable->setColumnHidden(16,true);
 equipmentTable->setEditTriggers(QAbstractItemView::DoubleClicked);new CommitOnOutsideClick(equipmentTable);connect(equipmentTable,&QTableWidget::itemChanged,this,[this](QTableWidgetItem *item){editEquipmentCell(item);});
 superTabs->addTab(online,"在线玩家管理");
 auto reload=referencePage(true);for(int id:{1400,1410,1420,2180,2150,2360}){auto note=referenceLabel(reload,id);note->setStyleSheet("background:#606060;color:#00ff00;");note->setToolTip(note->text());}
 for(int id:{2200,2170,2350})referenceLabel(reload,id);
 for(auto spec:QVector<QPair<int,QString>>{{1370,"重载M2配置"},{1380,"重载GM列表"},{1390,"重载任务脚本"},{2210,"重载NPC"},{2330,"重载爆率"}})referenceButton(reload,spec.first,this,[this,spec]{requestReload(spec.second);});
 for(int id:{190,2320}){auto frame=referencePlace(new QFrame,reload,id);frame->setFrameShape(QFrame::Box);frame->setStyleSheet("border:1px solid #a0a0a0;");frame->lower();}
 reloadMap=referencePlace(new QLineEdit,reload,2190);reloadNpc=referencePlace(new QLineEdit,reload,2160);reloadMonsters=referencePlace(new QLineEdit,reload,2340);reloadMonsters->setMaxLength(2147483647);
 auto read=button("读取怪物文件",this,[this]{auto names=monsterFiles(env);reloadMonsters->setText(names);reloadMonsters->setCursorPosition(0);reloadOutput->appendPlainText(QString("已读取 %1 个怪物文件名").arg(names.split(',').size()));});read->setParent(reload);read->setGeometry(746,193,96,24);
 for(auto note:reload->findChildren<QLabel*>())if(note->property("referenceId").toInt()==2360){note->setFixedWidth(499);note->setProperty("referenceException","用户要求保留96×24读取怪物文件按钮，说明框缩短以留出按钮位置");}
 referenceGroup(reload,1430)->lower();reloadOutput=referencePlace(new ReferenceTextEdit,reload,1440);reloadOutput->setReadOnly(true);reloadOutput->setStyleSheet("background:#f0f0f0;");reloadOutput->setLineWrapMode(ReferenceTextEdit::NoWrap);
 superTabs->addTab(reload,"一键重载");superTabs->addTab(otherGmPage(),"其他功能");superTabs->addTab(mongoPage(),"数据库");
 auto sqlpage=referencePage(true);referenceLabel(sqlpage,2860);referenceLabel(sqlpage,2900);referenceLabel(sqlpage,2910);auto sql=referencePlace(new ReferenceTextEdit,sqlpage,2870);auto sqlout=referencePlace(new ReferenceTextEdit,sqlpage,2890);sqlout->setReadOnly(true);sqlout->setLineWrapMode(ReferenceTextEdit::NoWrap);sqlout->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
 referenceButton(sqlpage,2880,this,[this,sql,sqlout]{auto text=sql->toPlainText().trimmed();if(!QRegularExpression("^(INSERT|UPDATE|DELETE)\\b",QRegularExpression::CaseInsensitiveOption).match(text).hasMatch())fail("只允许插入、修改、删除语句");if(ReferenceMessageBox::question(this,"执行 SQL","该语句将修改数据库，是否执行？\n"+text.left(500))!=QMessageBox::Yes)return;auto pwd=password();job([pwd,text]{Database db(pwd);auto result=db.query(text);return QString("SQL 执行完成，影响 %1 行").arg(result.affected);},[sqlout](QString s){sqlout->appendPlainText(s);});});superTabs->addTab(sqlpage,"SQL");
 auto crash=referenceButton(w,3350,this,[this]{
  auto dialog=findChild<QDialog*>("crashInstructions");
  if(!dialog){
   dialog=new QDialog(this,Qt::Window|Qt::WindowMinMaxButtonsHint|Qt::WindowCloseButtonHint);dialog->setObjectName("crashInstructions");dialog->setWindowTitle("说明书");dialog->resize(530,344);
   auto layout=new QVBoxLayout(dialog);layout->setContentsMargins(4,4,4,4);
   auto text=new ReferenceTextEdit(dialog);text->setObjectName("crashInstructionsText");text->setReadOnly(true);text->setLineWrapMode(ReferenceTextEdit::NoWrap);text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);text->setTextInset(1,3);layout->addWidget(text);
   text->setPlainText(
    "使用超级GM出现崩溃的处理方法（文字教程）：\n\n"
    "第一步： 打开控制面板\n\n"
    "第二步： 在右上角输入“查看高级系统设置”\n\n"
    "第三步： 点击搜索出来的“查看高级系统设置”\n\n"
    "第四步： 在弹出来的窗口里找到“高级”选项\n\n"
    "第五步： 找到“性能”里面的设置，并且点击它\n\n"
    "第六步： 在新弹出来的窗口，找到“数据执行保护”选项，并点击\n\n"
    "第七步： 选择“为除下列选定程序之外的所有程序和服务启动DEP(U)”\n\n"
    "第八步： 选择下面的“添加”，并在弹出来的对话框找到“天启启动器.exe”，点确定\n\n"
    "第九步： 继续点击“添加”，并在弹出来的对话框找到“M2Server.exe”，点确定\n\n"
    "添加完这两个后，点确定，确定。\n\n"
    "“M2Server.exe”文件在“\\mud2.0\\Mir200\\Gs1\\”目录下");
  }
  if(validation)dialog->setAttribute(Qt::WA_DontShowOnScreen);
  dialog->show();dialog->raise();dialog->activateWindow();
 });
 auto docs=referenceButton(w,2380,this,[this]{
  auto dialog=findChild<QDialog*>("onlineInstructions");
  if(!dialog){
   dialog=new QDialog(this,Qt::Window|Qt::WindowMinMaxButtonsHint|Qt::WindowCloseButtonHint);dialog->setObjectName("onlineInstructions");dialog->setWindowTitle("说明书");dialog->resize(531,343);
   auto layout=new QVBoxLayout(dialog);layout->setContentsMargins(4,6,3,7);
   auto text=new ReferenceTextEdit(dialog);text->setObjectName("onlineInstructionsText");text->setLineWrapMode(ReferenceTextEdit::NoWrap);text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);text->setTextInset(1,3);
   QFont font("SimSun");font.setPixelSize(12);text->setFont(font);text->setPlainText(QString::fromUtf8(readBytes(":/resources/online-help.txt")));layout->addWidget(text);
  }
  if(validation)dialog->setAttribute(Qt::WA_DontShowOnScreen);
  dialog->show();dialog->raise();dialog->activateWindow();
 });
 auto refresh=referenceButton(w,1360,this,[this]{refreshPlayers();});connect(superTabs,&QTabWidget::currentChanged,w,[crash,docs,refresh](int page){crash->setVisible(page==0);docs->setVisible(page==0);refresh->setVisible(page==0);});
 return w;
}
void LauncherWindow::requestReload(const QString &action,int controlId){if(taskActive())return;auto e=env;auto map=action=="重载NPC"?reloadMap->text().trimmed():QString();auto npc=action=="重载NPC"?reloadNpc->text().trimmed():QString();auto monsters=action=="重载爆率"?reloadMonsters->text():QString();auto fixture=validation?validationReload:decltype(validationReload){};job([this,e,action,map,npc,monsters,fixture]{if(fixture)return fixture(action,map,npc,monsters);Runtime r(e);return reloadNative(r,action,map,npc,monsters);},[this,action](QString s){reloadOutput->appendPlainText(s);if(action=="重载怪物分布")ReferenceMessageBox::plain(this,"信息：",s);},{},controlId);}
void LauncherWindow::refreshPlayers(bool updateOnline){
 if(taskActive()){roleCombo->finish(false);return;}playersBusy=true;auto e=env;
 auto fixtureReader=validation?validationPlayers:std::function<QVector<Player>()>{};
 background(this,[e,fixtureReader]{return fixtureReader?fixtureReader():onlinePlayers(e);},[this,updateOnline](const QVector<Player> &rows){
  auto previous=roleCombo->currentText();rolePlayers=rows;QSignalBlocker block(roleCombo);roleCombo->clear();for(auto p:rolePlayers)roleCombo->addItem(p.name);if(roleCombo->findText(previous)>=0)roleCombo->setCurrentText(previous);
  if(!updateOnline){roleCombo->finish(true);log(QString("已读取 %1 个可选角色").arg(rows.size()));return;}
  auto selectedName=selectedOnlineRow>=0&&selectedOnlineRow<players.size()?players[selectedOnlineRow].name:QString();players=rows;selectedOnlineRow=players.isEmpty()?-1:0;for(int i=0;i<players.size();++i)if(players[i].name==selectedName)selectedOnlineRow=i;
  QVector<QStringList> displayRows;int n=0;for(auto p:players){auto o=p.info;displayRows.push_back({QString::number(++n),"",p.name,o["map"].toString(),QString("%1,%2").arg(o["x"].toInt()).arg(o["y"].toInt()),QString::number(o["level"].toInt()),o["job"].toString(),pairText(o["hp"]),pairText(o["mp"]),pairText(o["ac"]),pairText(o["mac"]),pairText(o["dc"]),pairText(o["mc"]),pairText(o["sc"]),QString::number(o["acc"].toInt()),QString::number(o["agil"].toInt()),actorAttributeText(o["luck"]),actorAttributeText(o["pk"]),actorAttributeText(o["gold"]),actorAttributeText(o["honor"]),actorAttributeText(o["yuanbao"]),actorAttributeText(o["lingfu"]),QString(),actorAttributeText(o["gm_level"])});}
  fillTable(onlineTable,{"序号","功能操作","人物名","地图ID","坐标","等级","职业","生命值","魔法值","物防","魔防","物攻","魔攻","道攻","准确","敏捷","幸运值","PK值","金币","声望","元宝","灵符","","GM等级"},displayRows);referenceTable(onlineTable);
  referenceColumns(onlineTable,onlineWidths);onlineTable->setColumnHidden(22,true);
  {QSignalBlocker block(onlineTable);for(int r=0;r<onlineTable->rowCount();++r)for(int c=0;c<onlineTable->columnCount();++c)if(c<5||c==6||c==22)onlineTable->item(r,c)->setFlags(onlineTable->item(r,c)->flags()&~Qt::ItemIsEditable);}
  for(int row=0;row<players.size();++row){auto selected=players[row];auto panel=new QWidget;auto bar=new QHBoxLayout(panel);bar->setContentsMargins(4,3,4,3);bar->setSpacing(4);
   for(auto action:{QString("查看英雄"),QString("查看装备"),QString("踢他下线")}){auto b=button(action,this,[this,selected,action,row]{selectedOnlineRow=row;if(action=="踢他下线"){gmAction("kick",selected);return;}showingHeroEquipment=false;populateOnline();if(action=="查看英雄")heroTable->setFocus();else equipmentTable->setFocus();});b->setProperty("tableAction",true);b->setFixedSize(60,17);bar->addWidget(b);}bar->addStretch();onlineTable->setCellWidget(row,1,panel);
  }
  populateOnline();roleCombo->finish(true);log(QString("已读取 %1 个在线角色").arg(rows.size()));
 },[this](QString error){log("在线角色读取失败："+error);roleCombo->finish(false);},[this]{playersBusy=false;});
}
void LauncherWindow::populateOnline(){
 int i=selectedOnlineRow;equipmentSnapshots.clear();if(i<0||i>=players.size()){QSignalBlocker heroBlock(heroTable),equipmentBlock(equipmentTable);heroTable->clearContents();heroTable->setRowCount(1);equipmentTable->clearContents();equipmentTable->setRowCount(0);return;}
 auto player=players[i];auto hero=player.info["hero"].toObject();QVector<QStringList> heroes;
 if(!hero.isEmpty())heroes.push_back({"",hero["name"].toString(),hero["map"].toString(),QString("%1,%2").arg(hero["x"].toInt()).arg(hero["y"].toInt()),QString::number(hero["level"].toInt()),QStringList{"战士","法师","道士"}.value(hero["job_code"].toInt(),"未知"),pairText(hero["hp"]),pairText(hero["mp"]),pairText(hero["ac"]),pairText(hero["mac"]),pairText(hero["dc"]),pairText(hero["mc"]),pairText(hero["sc"]),QString::number(hero["acc"].toInt()),QString::number(hero["agil"].toInt()),actorAttributeText(hero["luck"]),QString()});
 fillTable(heroTable,{"英雄","人物名","地图ID","坐标","等级","职业","生命值","魔法值","物防","魔防","物攻","魔攻","道攻","准确","敏捷","幸运值",""},heroes);referenceTable(heroTable);if(heroes.isEmpty())heroTable->setRowCount(1);else{auto b=button("查看装备",this,[this]{showingHeroEquipment=true;populateOnline();});b->setProperty("tableAction",true);heroTable->setCellWidget(0,0,b);}
 referenceColumns(heroTable,heroWidths);heroTable->setColumnHidden(16,true);
 {QSignalBlocker block(heroTable);for(int r=0;r<heroes.size();++r)for(int c=0;c<heroTable->columnCount();++c)if(c<4||c==5||c==16)heroTable->item(r,c)->setFlags(heroTable->item(r,c)->flags()&~Qt::ItemIsEditable);}
 QVector<QStringList> rows;auto actor=showingHeroEquipment?hero:player.info;QStringList positions{"衣服","武器","蜡烛","项链","头盔","左手镯","右手镯","左戒指","右戒指","护身符","腰带","靴子","宝石","勋章","斗笠","盾牌"};
 for(bool bag:{false,true})for(auto value:actor[bag?"bag":"equipment"].toArray()){
  auto item=value.toObject();auto pa=item["addpa"].toArray();rows.push_back({QString::number(rows.size()+1),showingHeroEquipment?"英雄":"主号",bag?"背包-"+QString::number(item["position"].toInt()+1):"装备-"+positions.value(item["position"].toInt(),QString::number(item["position"].toInt())),item["name"].toString(),QString::number(item["quantity"].toInt()),QString::number(pa[0].toInt()),QString::number(pa[1].toInt()),QString::number(pa[2].toInt()),QString::number(pa[3].toInt()),QString::number(pa[4].toInt()),""});equipmentSnapshots.push_back({showingHeroEquipment,item});
 }
 fillTable(equipmentTable,{"序号","人物","部位","物品名","数量","AddPa1","AddPa2","AddPa3","AddPa4","AddPa5","功能操作"},rows);referenceTable(equipmentTable);QSignalBlocker block(equipmentTable);
 referenceColumns(equipmentTable,equipmentWidths);
 for(int row=0;row<equipmentSnapshots.size();++row){auto snapshot=equipmentSnapshots[row];for(int c=0;c<11;++c)if(c<4||c>9)equipmentTable->item(row,c)->setFlags(equipmentTable->item(row,c)->flags()&~Qt::ItemIsEditable);
  auto panel=new QWidget;panel->setProperty("itemSnapshot",snapshot.second);auto bar=new QHBoxLayout(panel);bar->setContentsMargins(5,3,5,3);auto b=button(snapshot.second["bag"].toBool()?"没收物品":"没收装备",this,[this,player,snapshot,panel]{confiscateEquipment(player,{snapshot.first,panel->property("itemSnapshot").toJsonObject()});});b->setProperty("tableAction",true);b->setFixedSize(60,17);bar->addWidget(b);bar->addStretch();equipmentTable->setCellWidget(row,10,panel);
 }
}
void LauncherWindow::confiscateEquipment(const Player &player,const QPair<bool,QJsonObject> &snapshot){
 if(taskActive())return;
 const auto e=env;const auto fixture=validation?validationConfiscate:decltype(validationConfiscate){};
 job([e,player,snapshot,fixture]{
  if(fixture)fixture(player,snapshot.second,snapshot.first);
  else{Runtime runtime(e);runtime.bind(player);runtime.confiscate(player.address,snapshot.second,snapshot.first);}
  return QString("没收操作已完成并回读确认");
 },[this,player,snapshot](QString){
  QJsonObject remaining;
  if(snapshot.second["bag"].toBool()&&snapshot.second["stacked"].toBool()&&snapshot.second["quantity"].toInt()>1){remaining=snapshot.second;remaining["quantity"]=remaining["quantity"].toInt()-1;}
  updateEquipmentSnapshot(player,snapshot,remaining,true);
 });
}
void LauncherWindow::updateEquipmentSnapshot(const Player &player,const QPair<bool,QJsonObject> &snapshot,const QJsonObject &updated,bool removeRow){
 // Bind completion to the captured actor and item, even if the user navigated.
 for(int index=0;index<players.size();++index){
  auto &current=players[index];
  if(current.name!=player.name||current.address!=player.address||current.process.created!=player.process.created)continue;
  auto actor=snapshot.first?current.info["hero"].toObject():current.info;
  const auto beforeActor=snapshot.first?player.info["hero"].toObject():player.info;
  if(actor["addr"]!=beforeActor["addr"]||actor["name"]!=beforeActor["name"])continue;
  const auto key=snapshot.second["bag"].toBool()?QString("bag"):QString("equipment");
  auto items=actor[key].toArray();
  for(int n=0;n<items.size();++n)if(items[n].toObject()==snapshot.second){
   if(updated.isEmpty())items.removeAt(n);else items[n]=updated;
   actor[key]=items;if(snapshot.first)current.info["hero"]=actor;else current.info=actor;
   if(selectedOnlineRow==index&&showingHeroEquipment==snapshot.first){
    for(int row=0;row<equipmentSnapshots.size();++row)if(equipmentSnapshots[row]==snapshot){
     QSignalBlocker block(equipmentTable);
     if(removeRow){equipmentSnapshots.removeAt(row);equipmentTable->removeRow(row);}
     else{
      equipmentSnapshots[row].second=updated;
      for(int column=4;column<=9;++column){const auto text=QString::number(column==4?updated["quantity"].toInt():updated["addpa"].toArray()[column-5].toInt());equipmentTable->item(row,column)->setText(text);equipmentTable->item(row,column)->setToolTip(text);}
      if(auto panel=equipmentTable->cellWidget(row,10))panel->setProperty("itemSnapshot",updated);
     }
     break;
    }
   }
   break;
  }
  break;
 }
}
void LauncherWindow::editActorCell(QTableWidgetItem *item,bool hero){
 if(!item)return;
 auto table=hero?heroTable:onlineTable;
 const int row=hero?selectedOnlineRow:item->row(),column=item->column(),onlineColumn=hero?column+1:column;
 const QMap<int,QString> keys{{5,"level"},{7,"hp"},{8,"mp"},{9,"ac"},{10,"mac"},{11,"dc"},{12,"mc"},{13,"sc"},{14,"acc"},{15,"agil"},{16,"luck"},{17,"pk"},{18,"gold"},{19,"honor"},{20,"yuanbao"},{21,"lingfu"},{23,"gm_level"}};
 if(row<0||row>=players.size()||!keys.contains(onlineColumn)||(hero&&column>15))return;
 const auto player=players[row];const auto snapshot=hero?player.info["hero"].toObject():player.info;
 const auto key=keys[onlineColumn],text=item->text(),previous=actorAttributeText(snapshot[key]);
 {QSignalBlocker block(table);item->setText(previous);}
 if(taskActive()||text==previous)return;
 QJsonValue value;try{value=parseActorAttribute(key,text,hero);}catch(const std::exception &ex){ReferenceMessageBox::warning(this,"提示",errorText(ex));return;}
 if(value==snapshot[key])return;
 auto e=env;auto fixture=validation?validationAttribute:decltype(validationAttribute){};
 job([e,player,snapshot,key,value,hero,fixture]{if(fixture)fixture(player,snapshot,key,value,hero);else{Runtime runtime(e);runtime.bind(player);runtime.editAttribute(player.address,snapshot,key,value,hero);}return QString("角色属性已修改并回读确认");},[this,player,snapshot,key,value,hero,row,column](QString message){
  if(row>=players.size()||players[row].name!=player.name||players[row].address!=player.address||players[row].process.created!=player.process.created)return;
  auto current=hero?players[row].info["hero"].toObject():players[row].info;
  if(current.value("addr")!=snapshot.value("addr")||current.value("name")!=snapshot.value("name")||current.value(key)!=snapshot.value(key))return;
  current[key]=value;if(hero)players[row].info["hero"]=current;else players[row].info=current;
  auto target=hero?heroTable:onlineTable;const int targetRow=hero?0:row;
  if((!hero||selectedOnlineRow==row)&&target->item(targetRow,column)){QSignalBlocker block(target);target->item(targetRow,column)->setText(actorAttributeText(value));target->item(targetRow,column)->setToolTip(actorAttributeText(value));}
  log(message);
 });
}
void LauncherWindow::editEquipmentCell(QTableWidgetItem *item){
 int row=item->row(),column=item->column(),index=selectedOnlineRow;if(row<0||row>=equipmentSnapshots.size()||column<4||column>9||index<0||index>=players.size())return;
 auto snapshot=equipmentSnapshots[row];auto player=players[index];bool ok=false;int value=item->text().toInt(&ok);int previous=column==4?snapshot.second["quantity"].toInt():snapshot.second["addpa"].toArray()[column-5].toInt();{QSignalBlocker block(equipmentTable);item->setText(QString::number(previous));}if(!ok||value<0||(column!=4&&value>255)){log("装备数值无效");return;}if(taskActive()||value==previous)return;
 QVector<int> values;for(auto v:snapshot.second["addpa"].toArray())values<<v.toInt();int count=snapshot.second["quantity"].toInt();if(column==4)count=value;else values[column-5]=value;auto e=env;const auto fixture=validation?validationEquipment:decltype(validationEquipment){};
 job([e,player,snapshot,values,count,fixture]{if(fixture)fixture(player,snapshot.second,values,count,snapshot.first);else{Runtime r(e);r.bind(player);r.equipment(player.address,snapshot.second,values,count,snapshot.first);}return QString("物品属性修改和客户端刷新接口已完成");},[this,player,snapshot,values,count](QString){auto updated=snapshot.second;updated["quantity"]=count;QJsonArray pa;for(int value:values)pa.append(value);updated["addpa"]=pa;updateEquipmentSnapshot(player,snapshot,updated,false);});
}
QWidget *LauncherWindow::otherGmPage(){
 auto w=referencePage(true);
 for(int id:{1450,1580,1590,1620,1650,1700,1730,1770,1830,1870,1890,1930,1950,1990,2010,2040,2080,2100,2120,2270})referenceLabel(w,id);
 w->findChild<QLabel*>("reference_1450")->setStyleSheet("color:red;");
 for(int id:{1470,1510,1540,1560,1660,1690,1740,1820,1900,1960,2020,2140,2230})referenceGroup(w,id)->lower();
 roleCombo=referencePlace(new RefreshRoleCombo,w,1460);roleCombo->refresh=[this]{refreshPlayers(false);};

 for(auto spec:QVector<QPair<int,QString>>{{1670,"kick"},{1790,"home"},{1840,"die"},{1480,"hide"},{1490,"show"},{1530,"clear_pk"},{1500,"name_color"},{1800,"message"},{1550,"fly"},{1630,"random_fly"},{1680,"learn"},{2370,"delete_skill"},{1720,"upgrade"},{1850,"give"},{1910,"take"},{1970,"get_v"},{2050,"set_v"},{2060,"get_s"},{2130,"set_s"},{2240,"mail"}})
  referenceButton(w,spec.first,this,[this,spec]{gmAction(spec.second);});
 for(auto spec:QVector<QPair<int,QString>>{{1810,"message"},{1570,"map"},{1640,"random_map"},{1710,"skill"},{1780,"upgrade_skill"},{1860,"item"},{1920,"take_item"}})gmText[spec.second]=referencePlace(new QLineEdit,w,spec.first);
 for(auto spec:QVector<QPair<int,QString>>{{1520,"name_color"},{1600,"x"},{1610,"y"},{1760,"skill_level"},{1880,"count"},{1940,"take_count"},{1980,"vtask"},{2000,"vfield"},{2030,"vvalue"},{2070,"stask"},{2090,"sfield"},{2110,"svalue"},{2280,"mail_amount"}}){
  auto edit=referencePlace(new QLineEdit,w,spec.first);edit->setValidator(new QIntValidator(spec.second.endsWith("value")?-2147483647:0,2147483647,edit));gmNumber[spec.second]=edit;
 }
 gmCheck["skill_hero"]=referencePlace(new QCheckBox("是否英雄技能"),w,1750);gmCheck["upgrade_hero"]=referencePlace(new QCheckBox("是否英雄技能"),w,2220);
 auto gold=referencePlace(new QRadioButton("金币"),w,2250);mailYb=referencePlace(new QRadioButton("元宝"),w,2260);gold->setChecked(true);
 auto note=referenceLabel(w,2310);note->setStyleSheet("background:#606060;color:#00ff00;font-family:SimSun;font-size:12px;");note->setProperty("referenceWrapAnywhere",true);
 mailItems=referencePlace(new ReferenceTextEdit,w,2300);
 referenceButton(w,2800,this,[this]{auto file=QFileDialog::getOpenFileName(this,"导入邮件物品",env.root,"文本 (*.txt)");if(!file.isEmpty())mailItems->setPlainText(decode(readBytes(file)));});
 referenceButton(w,2290,this,[this]{mailItems->clear();});
 gmStatus=new QLabel(w);gmStatus->hide();return w;
}
void LauncherWindow::gmAction(const QString &action,std::optional<Player> selected){if(taskActive()){log("当前操作尚未结束");return;}int index=roleCombo->currentIndex();if(!selected&&(index<0||index>=rolePlayers.size()))fail("请选择在线角色");auto player=selected?*selected:rolePlayers[index];QMap<QString,QString> texts;QMap<QString,int> numbers;QMap<QString,bool> checks;for(auto i=gmText.begin();i!=gmText.end();++i)texts[i.key()]=i.value()->text().trimmed();
 const QMap<QString,QString> numberNames{{"name_color","名字颜色"},{"x","坐标X"},{"y","坐标Y"},{"skill_level","技能等级"},{"count","给予物品数量"},{"take_count","收回物品数量"},{"vtask","V变量任务号"},{"vfield","V变量编号"},{"vvalue","V变量值"},{"stask","S变量任务号"},{"sfield","S变量编号"},{"svalue","S变量值"},{"mail_amount","邮件货币数量"}};
 auto requiredNumber=[&](const QString &key,int minimum,int maximum){bool valid=false;int value=gmNumber[key]->text().trimmed().toInt(&valid);if(!valid||value<minimum||value>maximum)fail(QString("%1必须为 %2 至 %3 之间的整数").arg(numberNames.value(key,"数值")).arg(minimum).arg(maximum));numbers[key]=value;};
 if(action=="name_color")requiredNumber("name_color",0,255);
 if(action=="fly"){requiredNumber("x",0,65535);requiredNumber("y",0,65535);}
 if(action=="give"||action=="take")requiredNumber(action=="give"?"count":"take_count",1,99999999);
 if(action=="upgrade")requiredNumber("skill_level",0,255);
 if(action=="mail")requiredNumber("mail_amount",0,99999999);
 if(action.startsWith("get_")||action.startsWith("set_")){auto kind=action.right(1);requiredNumber(kind+"task",0,2147483647);requiredNumber(kind+"field",1,kind=="v"?100:50);if(action.startsWith("set_"))requiredNumber(kind+"value",-2147483647,2147483647);}
 for(auto i=gmCheck.begin();i!=gmCheck.end();++i)checks[i.key()]=i.value()->isChecked();
 auto e=env;auto pwd=password(),items=mailItems->toPlainText();int money=mailYb->isChecked()?1:0;
 auto variable=std::make_shared<std::optional<int>>();
 auto mailCount=std::make_shared<int>(0);
 auto actionFixture=validation?validationGmAction:decltype(validationGmAction){};
 auto fixture=validation?validationVariable:decltype(validationVariable){};
 const auto kind=action.right(1),valueBefore=gmNumber.value(kind+"value")?gmNumber[kind+"value"]->text():QString();
 job([e,pwd,player,action,texts,numbers,checks,items,money,variable,fixture,mailCount,actionFixture]{
 if(actionFixture)return actionFixture(action,player,*mailCount);
 if(fixture&&action.startsWith("get_")){auto kind=action.right(1);*variable=fixture(player,kind,numbers[kind+"task"],numbers[kind+"field"]);return QString("变量 %1 = %2").arg(kind.toUpper()).arg(**variable);}
 Runtime r(e);r.bind(player);auto addr=player.address;if(action=="kick")r.disconnect(addr);else if(action=="home")return "回城接口已返回，目标地图："+r.home(addr);else if(action=="die")r.kill(addr);else if(action=="hide"||action=="show")r.invisible(addr,action=="hide");else if(action=="name_color")r.nameColor(addr,numbers["name_color"]);else if(action=="message"){if(texts["message"].isEmpty())fail("消息不能为空");r.invoke("PlayerNotice",addr,texts["message"],2);}else if(action=="fly"||action=="random_fly"){auto map=texts[action=="fly"?"map":"random_map"];if(map.isEmpty()||gbk(map).size()>15)fail("地图编号无效");if(action=="fly")r.invoke("Flyto",addr,map,numbers["x"],{numbers["y"]});else r.invoke("RandomFlyTo",addr,map);}else if(action=="give"||action=="take"){auto name=texts[action=="give"?"item":"take_item"];if(name.isEmpty()||gbk(name).size()>15)fail("物品名称无效");if(!(r.invoke(action=="give"?"Give":"Take",addr,name,numbers[action=="give"?"count":"take_count"])&255))return QString("引擎未接受物品操作；按天龙规则保留日志");}else if(action=="clear_pk"){auto before=r.field(addr,0x160);r.invoke("DecPkPoint",addr,before);if(r.field(addr,0x160))fail("PK 值回读未清零"); }else if(action=="learn"||action=="delete_skill"){
 auto skill=texts["skill"];if(skill.isEmpty()||gbk(skill).size()>15)fail("请输入有效技能名");
 const bool hero=checks["skill_hero"];bool accepted=false;
 if(action=="learn")accepted=(r.invoke("LearnSkillByScript",addr,skill,int(hero),{1})&255)!=0;
 else{
  accepted=((hero?r.deleteHeroSkill(addr,skill):r.invoke("DeleteSkill",addr,skill))&255)!=0;
  if(accepted&&r.invoke("GetSkillLevelByScript",addr,skill,int(hero))!=0xffffffff)fail("技能删除后仍存在");
 }
 return QString(action=="learn"?"学习技能":"删除技能")+(accepted?"成功":"失败");
}else if(action=="upgrade"){return r.upgradeSkill(addr,texts["upgrade_skill"],numbers["skill_level"],checks["upgrade_hero"])?QString("技能等级已按天龙规则提交并回读确认"):QString("引擎未接受目标技能等级，未自动逐级升级");}else if(action.startsWith("get_")||action.startsWith("set_")){auto kind=action.right(1);if(action.startsWith("set_"))r.writeVariable(addr,kind,numbers[kind+"task"],numbers[kind+"field"],numbers[kind+"value"]);*variable=r.readVariable(addr,kind,numbers[kind+"task"],numbers[kind+"field"]);return QString("变量 %1 = %2").arg(kind.toUpper()).arg(**variable);}else if(action=="mail")return sendMail(r,player,pwd,items,numbers["mail_amount"],money,pathJoin(e.root,"backups/mail"),mailCount.get());else fail("未知角色操作");return "角色“"+player.name+"”的操作接口已返回，请核对游戏显示";},[this,action,player,numbers,variable,valueBefore,mailCount](QString text){
 gmStatus->setText(text);
 if(action=="mail"&&*mailCount>0)ReferenceMessageBox::plain(this,"温馨提示：",QString("已发送%1个邮件").arg(*mailCount));
 if(action=="learn"||action=="delete_skill")ReferenceMessageBox::plain(this,"温馨提示：",text);
 if(!action.startsWith("get_")||!variable->has_value())return;
 const auto kind=action.right(1);const int index=roleCombo->currentIndex();
 // Preserve edits/selection changes made while the engine read was pending.
 if(index<0||index>=rolePlayers.size()||rolePlayers[index].name!=player.name||rolePlayers[index].address!=player.address||
    gmNumber[kind+"task"]->text().toInt()!=numbers[kind+"task"]||gmNumber[kind+"field"]->text().toInt()!=numbers[kind+"field"]||gmNumber[kind+"value"]->text()!=valueBefore)return;
 gmNumber[kind+"value"]->setText(QString::number(**variable));
 });}
}
