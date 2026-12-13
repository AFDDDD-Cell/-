#include "window.h"
#include "migration.h"
#include "ui_reference.h"
#include <optional>
namespace jl {
QWidget *LauncherWindow::mongoPage(){
 auto w=referencePage(true);referenceGroup(w,2710)->lower();referenceLabel(w,2760);referenceLabel(w,2750);
 auto paths=std::make_shared<QJsonObject>(databasePaths());auto mysql=referencePlace(new QLineEdit((*paths)["mysql"].toString()),w,2740),mongo=referencePlace(new QLineEdit((*paths)["mongo"].toString()),w,2730);mysql->setReadOnly(true);mongo->setPlaceholderText("当前没有安装启动Mongo");auto mongoPalette=mongo->palette();mongoPalette.setColor(QPalette::PlaceholderText,Qt::black);mongo->setPalette(mongoPalette);
 auto output=referencePlace(new ReferenceTextEdit,w,2790);output->setReadOnly(true);output->setStyleSheet("background:#f0f0f0;");
 referenceButton(w,2720,this,[paths,mysql,mongo]{*paths=databasePaths();mysql->setText((*paths)["mysql"].toString());mongo->setText((*paths)["mongo"].toString());});
 referenceButton(w,2770,this,[this,mongo,paths,output]{auto folder=QFileDialog::getExistingDirectory(this,"选择导出目录",env.root);if(folder.isEmpty())return;auto tool=mongo->text();int port=(*paths)["port"].toInt(27017);job([this,tool,port,folder]{return exportMongo(tool,port,folder,[this]{return enginesStopped();});},[output](QString file){output->appendPlainText("已导出："+file);});});
 referenceButton(w,2780,this,[this,output]{auto file=QFileDialog::getOpenFileName(this,"选择Mongo导出文件",env.root,"JSON (*.json)");if(file.isEmpty())return;auto pwd=password();auto plan=std::make_shared<MigrationPlan>();job([this,pwd,file,plan]{*plan=prepareMongo(pwd,file,[this]{return enginesStopped();});return QString("待新增 %1 个账号，跳过 %2 个已有账号。").arg(plan->incoming["account.normal"].size()).arg(plan->skipped.size());},[this,output,pwd,plan](QString text){output->appendPlainText(text);QTimer::singleShot(0,this,[this,output,pwd,plan,text]{if(ReferenceMessageBox::question(this,"导入Mongo账号",text+"\n确认导入？")!=QMessageBox::Yes)return;auto root=env.root;job([this,pwd,root,plan]{if(plan->incoming["account.normal"].isEmpty())return QString("没有需要新增的账号");return "迁移完成，原表及恢复脚本："+applyMigration(pwd,root,*plan,[this]{return enginesStopped();});},[output](QString result){output->appendPlainText(result);});});});});
 return w;
}
QWidget *LauncherWindow::mergePanel(){
 auto box=new ReferenceGroupBox("合区功能");box->setProperty("referenceOrigin",QPoint(40,156));
 referenceLabel(box,670);referenceLabel(box,680)->setStyleSheet("color:green;");auto folder=referencePlace(new QLineEdit(env.root),box,660);
 referenceButton(box,650,this,[this,folder]{auto dir=QFileDialog::getExistingDirectory(this,"导入导出目录",folder->text());if(!dir.isEmpty())folder->setText(dir);});
 referenceGroup(box,3490)->lower();referenceGroup(box,3540)->lower();referenceLabel(box,3550);auto level=referencePlace(spin(50,0,65535),box,3560);referenceNumeric(level);
 for(bool single:{false,true}){
  referenceButton(box,single?3530:3510,this,[this,folder,level,single]{auto dir=folder->text().trimmed();if(dir.isEmpty())fail("请选择导出目录");auto kind=single?QString("single"):QString("multi"),pwd=password();int minimum=single?level->value():0;job([this,dir,kind,pwd,minimum]{return exportMerge(pwd,dir,kind,minimum,[this]{return enginesStopped();});},[this,folder](QString path){folder->setText(QFileInfo(path).absolutePath());log("已导出："+path);ReferenceMessageBox::information(this,"导出数据库完毕","合区包已保存到：\n"+path);});});
  referenceButton(box,single?3520:3500,this,[this,folder,single]{auto path=folder->text().trimmed();if(QFileInfo(path).isDir()&&QFileInfo::exists(pathJoin(path,"merge.json")))path=pathJoin(path,"merge.json");if(!QFileInfo::exists(path)){path=QFileDialog::getOpenFileName(this,"选择合区包",folder->text(),"合区包 (merge.json)");if(path.isEmpty())return;}auto pwd=password(),kind=single?QString("single"):QString("multi");auto plan=std::make_shared<MigrationPlan>();job([this,pwd,path,kind,plan]{*plan=prepareMerge(pwd,path,kind,[this]{return enginesStopped();});QStringList counts;for(auto i=plan->incoming.begin();i!=plan->incoming.end();++i)counts<<i.key()+"："+QString::number(i->size());return plan->coverage+"\n\n"+counts.join('\n')+(plan->skipped.isEmpty()?QString():"\n\n合区预检记录（失败项保留明细，其余继续）：\n"+plan->skipped.join('\n'));},[this,plan,pwd,single](QString text){QTimer::singleShot(0,this,[this,plan,pwd,text,single]{QMessageBox confirm(QMessageBox::Question,"确认合区",text+"\n\n确认导入并保留目标原表？",QMessageBox::Yes|QMessageBox::No,this);if(!plan->mappings.isEmpty())confirm.setDetailedText(QString::fromUtf8(QJsonDocument(plan->mappings).toJson(QJsonDocument::Indented)));prepareDetailedMessageBox(confirm);confirm.setDefaultButton(QMessageBox::No);if(confirm.exec()!=QMessageBox::Yes)return;auto root=env.root;job([this,pwd,root,plan]{return migrationOutcome(applyMigration(pwd,root,*plan,[this]{return enginesStopped();}));},[this](QString result){ReferenceMessageBox::information(this,"合并数据库完毕",result);},{},single?3520:3500);});});});
 }
 return box;
}
}
