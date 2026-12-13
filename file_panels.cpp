#include "file_panels.h"
#include "ui_reference.h"
namespace jl {
TextPanel::TextPanel(const QString &title,std::function<QString()> r,const QString &rel,QWidget *parent):ReferenceGroupBox(title,parent),root(std::move(r)),relative(rel){
 int group=rel.endsWith("StartPoint.txt")?170:rel.endsWith("AdminList.txt")?150:160;
 auto rect=referenceControl(group)["rect"].toArray();setProperty("referenceOrigin",QPoint(rect[0].toInt(),rect[1].toInt()));setTitle(referenceControl(group)["text"].toString());
 loadButton=referenceButton(this,group==170?2470:group==150?2440:2410,this,[this]{load();});saveButton=referenceButton(this,group==170?2460:group==150?2430:2400,this,[this]{save();});saveButton->setEnabled(false);
 editor=referencePlace(new ReferenceTextEdit,this,group==170?2450:group==150?2420:2390);status=new QLabel(this);status->hide();
}
bool TextPanel::dirty()const{return document&&editor->toPlainText()!=QString(document->text).replace("\r\n","\n");}
void TextPanel::load(){if(dirty()&&ReferenceMessageBox::question(this,"未保存修改","放弃修改并重新读取？")!=QMessageBox::Yes)return;document=std::make_unique<TextDocument>(root(),pathJoin(root(),relative));editor->setPlainText(document->text);loadButton->setEnabled(false);saveButton->setEnabled(true);status->setText("已读取");}
void TextPanel::save(){if(!document)fail("请先读取");QString backup;try{backup=document->save(editor->toPlainText());}catch(...){loadButton->setEnabled(true);throw;}loadButton->setEnabled(true);saveButton->setEnabled(false);status->setText("已保存；原文件备份："+backup);}
FileGrid::FileGrid(std::function<QString()> r,const QString &rel,const QStringList &h,const QString &m,QWidget *parent):QWidget(parent),root(std::move(r)),relative(rel),mode(m),headers(h){
 setProperty("referenceOrigin",QPoint(35,150));offset=m=="exp"?0:1;dataColumns=h.size();
 referenceButton(this,m=="npc"?2940:m=="monster"?3110:3270,this,[this]{load();});
 referenceButton(this,m=="npc"?2970:m=="monster"?3100:3260,this,[this]{save();});
 queryType=new QComboBox(this);keyword=new QLineEdit(this);queryType->hide();keyword->hide();
 if(m=="npc"){
  queryType->addItem("NPC名称",4);queryType->addItem("脚本名称",0);referencePlace(queryType,this,3640);referencePlace(keyword,this,3000);
  referenceLabel(this,3650);referenceLabel(this,3010);
 }else if(m=="monster"){queryType->addItem("怪物名称",3);referencePlace(keyword,this,3080);referenceLabel(this,3090);monsterTotal=new QLabel(this);monsterTotal->setObjectName("monsterTotal");monsterTotal->setGeometry(649,8,180,22);monsterTotal->setStyleSheet("color:#ff00ff;");}
 if(m!="exp"){
  referenceButton(this,m=="npc"?2990:3070,this,[this]{find(1);});referenceButton(this,m=="npc"?2980:3060,this,[this]{find(-1);});
  reloadButton=referenceButton(this,m=="npc"?3020:3050,this,[]{});
  referenceLabel(this,m=="npc"?2960:3040)->setStyleSheet("color:red;");
 }else{
  referenceLabel(this,3250)->setStyleSheet("color:red;");auto instructions=referencePlace(new ReferenceTextEdit,this,3290);instructions->setReadOnly(true);instructions->setStyleSheet("color:red;");
  instructions->setPlainText("例子示例：\n1       10\n2       20\n3       30\n4       40\n5       60\n6       90\n7       120\n8       170\n9       250\n10      600\n11      800\n12      1000\n13      1500\n14      3000\n15      0\n16      4000\n17      6000\n\n如果是以上设置，则从16开始的则不生效，因为15里设置了空或0，代表在这里就断了\n14级及以上都是以3000经验升一级\n\n每次加载数据后会多出50个空的数据供修改，如果不够用，先保存再重新加载数据就会再多50个位置");
 }
 table=referencePlace(new QTableWidget,this,m=="npc"?2950:m=="monster"?3030:3280);auto labels=headers;if(offset)labels.prepend("序号");if(m=="npc")labels<<"定位文件打开文件";fillTable(table,labels,{});referenceTable(table);
 table->setEditTriggers(QAbstractItemView::DoubleClicked);status=new QLabel(this);status->hide();
 auto widths=m=="npc"?QVector<int>{60,120,70,50,50,120,60,60,60,60,110}:m=="monster"?QVector<int>{60,100,50,50,120,60,60,80,60,185}:QVector<int>{80,200};
 for(int i=0;i<widths.size();++i)table->setColumnWidth(i,widths[i]);
 connect(table,&QTableWidget::itemChanged,this,[this](QTableWidgetItem*i){if(i->column()>=offset)changes.insert(i->row());});
}
void FileGrid::setReload(std::function<void()> action){if(reloadButton)connect(reloadButton,&QPushButton::clicked,this,[this,action]{try{action();}catch(const std::exception&e){ReferenceMessageBox::warning(this,"重载失败",errorText(e));}});}
void FileGrid::load(){
 if(dirty()&&ReferenceMessageBox::question(this,"未保存修改","放弃修改并重新加载？")!=QMessageBox::Yes)return;
 doc=std::make_unique<TextDocument>(root(),pathJoin(root(),relative));auto text=doc->text;text.replace("\r\n","\n");lines=text.split('\n');lineIndices.clear();QVector<QStringList> rows;dataColumns=headers.size();
 for(int i=0;i<lines.size();++i){auto line=lines[i].trimmed();if(line.isEmpty())continue;QStringList values;
  if(mode=="npc"||mode=="monster"){
   values=line.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(values.size()<(mode=="monster"?7:headers.size()))continue;
   if(!QRegularExpression("^-?\\d+$").match(values[mode=="monster"?1:2]).hasMatch())continue;
  }else{auto match=QRegularExpression("^LEVEL_(\\d+)\\s*=\\s*(\\d+)$",QRegularExpression::CaseInsensitiveOption).match(line);if(!match.hasMatch())continue;values=QStringList{match.captured(1),match.captured(2)};}
  lineIndices<<i;dataColumns=qMax(dataColumns,values.size());rows<<values;
 }
 if(monsterTotal){qint64 total=0;for(const auto &row:rows)total+=row.value(5).toLongLong();monsterTotal->setText("怪物总数量：  "+QString::number(total));}
 auto labels=headers;while(labels.size()<dataColumns)labels<<"扩展"+QString::number(labels.size()+1);if(offset)labels.prepend("序号");if(mode=="npc")labels<<"定位文件打开文件";
 QVector<QStringList> displayRows;for(int i=0;i<rows.size();++i){auto values=rows[i];while(values.size()<dataColumns)values<<"";if(offset)values.prepend(QString::number(i+1));displayRows<<values;}
 fillTable(table,labels,displayRows);referenceTable(table);QSignalBlocker block(table);table->setRowCount(rows.size()+(mode=="exp"?50:1));
 for(int r=0;r<table->rowCount();++r){for(int c=0;c<dataColumns+offset;++c){if(!table->item(r,c))table->setItem(r,c,new QTableWidgetItem);if(offset&&c==0)table->item(r,c)->setFlags(table->item(r,c)->flags()&~Qt::ItemIsEditable);if(r<rows.size()&&rows[r].value(mode=="monster"?3:0).startsWith(';'))table->item(r,c)->setForeground(Qt::red);}
  if(mode=="npc"&&r<rows.size())try{scriptPath(r);auto panel=new QWidget;auto actions=new QHBoxLayout(panel);actions->setSpacing(4);actions->setContentsMargins(4,3,4,3);for(bool edit:{false,true}){auto b=button(edit?"打开":"定位",this,[this,r,edit]{openScript(r,edit);});b->setProperty("npcAction",true);b->setFixedSize(34,17);actions->addWidget(b);}actions->addStretch();table->setCellWidget(r,dataColumns+offset,panel);}catch(...){}
 }
 auto widths=mode=="npc"?QVector<int>{60,120,70,50,50,120,60,60,60,60,110}:mode=="monster"?QVector<int>{60,100,50,50,120,60,60,80,60,185}:QVector<int>{80,200};
 for(int i=0;i<table->columnCount();++i)table->setColumnWidth(i,i<widths.size()?widths[i]:100);
 changes.clear();status->setText(QString("已加载 %1 行").arg(rows.size()));
}
void FileGrid::save(){
 if(!doc)fail("请先加载");
 auto updated=lines;QList<int> ordered=changes.values();std::sort(ordered.begin(),ordered.end());
 for(int r:ordered){QStringList values;for(int c=0;c<dataColumns;++c){auto item=table->item(r,c+offset);auto value=item?item->text():QString();if(value.contains('\n')||value.contains('\r'))fail("单元格不能换行");values<<value;}
  if(mode=="npc"||mode=="monster"){const int x=mode=="npc"?2:1;for(int c:{x,x+1})if(!QRegularExpression("^-?\\d+$").match(values[c]).hasMatch())fail(headers[c]+"必须为整数");}
  QString text;if(mode=="exp"){for(int i=0;i<2;++i)if(!QRegularExpression("^\\d+$").match(values[i]).hasMatch())fail("等级和经验必须为非负整数");text="LEVEL_"+values[0]+'='+values[1];}
  else{int nameColumn=mode=="monster"?3:0;auto name=values[nameColumn].trimmed();while(name.startsWith(';'))name.remove(0,1);if(name.isEmpty())fail(mode=="monster"?"怪物名称不能为空，禁用请在怪物名称前加分号":"脚本名称不能为空，禁用请在脚本名称前加分号");int required=mode=="monster"?7:headers.size();for(int c=0;c<required;++c)if(values[c].trimmed().isEmpty())fail("必填字段不能为空："+headers.value(c));for(int c=0;c<values.size();++c)if(values[c].contains(QRegularExpression("\\s")))fail("字段中不能包含空格或制表符："+headers.value(c,QString::number(c+1)));text=values.join('\t');while(text.endsWith('\t'))text.chop(1);}
  if(r<lineIndices.size())updated[lineIndices[r]]=text;else{if(!updated.isEmpty()&&updated.last().isEmpty())updated.removeLast();updated<<text<<"";}
 }
 doc->save(updated.join('\n'));changes.clear();load();status->setText("已保存，原文件已备份；按引擎要求重载");
}
void FileGrid::find(int direction){auto word=keyword->text();int rows=table->rowCount();if(word.isEmpty()||!rows)return;for(int i=1;i<=rows;++i){int r=((table->currentRow()<0?(direction>0?-1:0):table->currentRow())+direction*i+rows*2)%rows;int c=queryType->currentData().toInt()+offset;auto item=table->item(r,c);if(item&&item->text().contains(word,Qt::CaseInsensitive)){table->setCurrentCell(r,c,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);table->scrollToItem(item);return;}}status->setText("未找到："+word);}
QString FileGrid::scriptPath(int r){if(r<0||!table->item(r,offset))fail("请先选择 NPC");auto name=table->item(r,offset)->text();while(name.startsWith(';'))name.remove(0,1);name.replace('\\','/');auto map=table->item(r,offset+1)?table->item(r,offset+1)->text():QString();map.replace('`','~');auto base=pathJoin(root(),"mud2.0/Mir200/Envir/PsNpcscripts");for(auto stem:{name+'-'+map,name})for(auto ext:{".pas",".txt",""}){auto p=checkedPath(base,pathJoin(base,stem+ext));if(QFileInfo(p).isFile())return p;}fail("未找到该 NPC 脚本文件");}
void FileGrid::openScript(int r,bool edit){openPath(scriptPath(r),!edit);}
LogQueryPanel::LogQueryPanel(std::function<Environment()> e,std::function<QString()> pwd,QWidget *parent):QWidget(parent),env(std::move(e)),password(std::move(pwd)){auto v=new QVBoxLayout(this);auto top=new QHBoxLayout;kind=new QComboBox;kind->addItems({"日志文件","数据库日志"});sources=new QComboBox;sources->setMinimumWidth(180);top->addWidget(kind);top->addWidget(sources,1);top->addWidget(button("加载日志列表",this,[this]{load();}));v->addLayout(top);auto bar=new QHBoxLayout;keyword=new QLineEdit;keyword->setPlaceholderText("角色名、物品名或其他关键词，留空查看全部");bar->addWidget(keyword,1);bar->addWidget(button("查询",this,[this]{query(0);}));previous=button("上一页",this,[this]{query(qMax(0,offset-200));});next=button("下一页",this,[this]{query(offset+200);});bar->addWidget(previous);bar->addWidget(next);v->addLayout(bar);table=new QTableWidget;table->setEditTriggers(QAbstractItemView::NoEditTriggers);v->addWidget(table,1);status=new QLabel("加载列表后选择文件或数据表");v->addWidget(status);connect(kind,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{sources->clear();load();});connect(keyword,&QLineEdit::textChanged,this,[this]{clearResults();});connect(sources,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{clearResults();});previous->setEnabled(false);next->setEnabled(false);}
void LogQueryPanel::clearResults(){offset=0;more=false;table->setRowCount(0);previous->setEnabled(false);next->setEnabled(false);status->setText("条件已变化，请重新查询");}
void LogQueryPanel::load(){if(busy)return;clearResults();busy=true;setEnabled(false);auto e=env();auto pwd=password();bool file=kind->currentIndex()==0;background(this,[e,pwd,file]{QVector<QPair<QString,QVariant>> rows;if(file){for(auto f:logFileCatalog(e))rows.push_back({f.title,f.path});}else for(auto t:logTablePlan(pwd))if(!t.database.startsWith("mir3_back"))rows.push_back({t.category+" / "+t.database+'.'+t.table,QStringList{t.database,t.table}});return rows;},[this](const QVector<QPair<QString,QVariant>> &rows){sources->clear();for(auto r:rows)sources->addItem(r.first,r.second);status->setText(QString("共 %1 个日志来源").arg(rows.size()));},[this](QString error){status->setText(error);},[this]{busy=false;setEnabled(true);});}
void LogQueryPanel::query(int start){if(busy||sources->currentIndex()<0)return;clearResults();status->setText("正在查询日志…");busy=true;setEnabled(false);auto e=env();auto pwd=password(),word=keyword->text();auto key=sources->currentData();bool file=kind->currentIndex()==0;background(this,[e,pwd,word,key,file,start]{if(file)return queryLogFile(e,key.toString(),word,start);auto t=key.toStringList();return queryLogTable(pwd,t[0],t[1],word,start);},[this,start,file](const LogPage &p){offset=start;more=p.more;fillTable(table,p.columns,p.rows);table->horizontalHeader()->setStretchLastSection(file);status->setText(QString("第 %1 页，本页 %2 条。%3").arg(start/200+1).arg(p.rows.size()).arg(p.note));},[this](QString error){status->setText(error);more=false;},[this]{busy=false;setEnabled(true);previous->setEnabled(offset>0);next->setEnabled(more);});}
}
