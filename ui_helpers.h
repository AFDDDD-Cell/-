#pragma once
#include "core.h"
#include "reference_dialog.h"
#include <QtWidgets>
#include <QtConcurrent>
#include <optional>
namespace jl {
class ReferenceDoubleSpinBox:public QDoubleSpinBox {
protected:QString textFromValue(double value)const override{auto text=QString::number(value,'f',decimals());if(text.contains('.')){while(text.endsWith('0'))text.chop(1);if(text.endsWith('.'))text.chop(1);}return text;}
public:using QDoubleSpinBox::QDoubleSpinBox;
};
class ReferenceLabel:public QLabel {
protected:void paintEvent(QPaintEvent *event)override{
 if(!wordWrap()){QLabel::paintEvent(event);return;}QPainter painter(this);painter.fillRect(rect(),palette().brush(QPalette::Window));painter.setPen(palette().color(QPalette::WindowText));QVector<QSharedPointer<QTextLayout>> layouts;int total=0;
 for(auto paragraph:QString(text()).replace("\r\n","\n").split('\n')){auto layout=QSharedPointer<QTextLayout>::create(paragraph,font());QTextOption option;option.setWrapMode(property("referenceWrapAnywhere").toBool()?QTextOption::WrapAnywhere:QTextOption::WrapAtWordBoundaryOrAnywhere);layout->setTextOption(option);layout->beginLayout();int y=0;while(true){auto line=layout->createLine();if(!line.isValid())break;line.setLineWidth(width());line.setPosition(QPointF(0,y));y+=12;}layout->endLayout();total+=qMax(y,12);layouts<<layout;}
 int y=0;for(auto layout:layouts){layout->draw(&painter,QPointF(0,y));y+=qMax(1,layout->lineCount())*12;}
 }
public:explicit ReferenceLabel(const QString &text,QWidget *parent=nullptr):QLabel(text,parent){}
};
class ReferenceGroupBox:public QGroupBox {
protected:void paintEvent(QPaintEvent*)override{QPainter painter(this);int top=7;auto area=rect().adjusted(0,top,-1,-1);painter.setPen(QColor("#a0a0a0"));painter.drawRect(area.adjusted(0,0,-1,-1));painter.setPen(Qt::white);painter.drawLine(1,top+1,width()-3,top+1);painter.drawLine(1,top+1,1,height()-3);painter.drawLine(width()-1,top+1,width()-1,height()-1);painter.drawLine(1,height()-1,width()-1,height()-1);auto titleRect=QRect(8,0,fontMetrics().horizontalAdvance(title())+4,14);painter.fillRect(titleRect,QColor("#f0f0f0"));painter.setPen(Qt::black);painter.drawText(titleRect.adjusted(2,0,0,0),Qt::AlignLeft|Qt::AlignVCenter,title());}
public:explicit ReferenceGroupBox(const QString &title,QWidget *parent=nullptr):QGroupBox(title,parent){}
};
// Win32 Edit controls use a 12-pixel line pitch at the reference font size.
// Keep plain text semantics while matching that pitch and the native margins.
class ReferenceTextEdit:public QTextEdit {
 void lineFormat(){QTextCursor cursor(document());cursor.select(QTextCursor::Document);QTextBlockFormat block;block.setLineHeight(12,QTextBlockFormat::FixedHeight);cursor.mergeBlockFormat(block);}
public:
 explicit ReferenceTextEdit(QWidget *parent=nullptr):QTextEdit(parent){setAcceptRichText(false);document()->setDocumentMargin(0);setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);lineFormat();}
 void setTextInset(int left,int top){setViewportMargins(left,top,0,0);}
 void setPlainText(const QString &text){QTextEdit::setPlainText(text);lineFormat();document()->setModified(false);}
 void appendPlainText(const QString &text){QTextCursor cursor(document());cursor.movePosition(QTextCursor::End);if(!document()->isEmpty())cursor.insertBlock();cursor.insertText(text);lineFormat();verticalScrollBar()->setValue(verticalScrollBar()->maximum());}
 void appendExactText(const QString &text){QTextCursor cursor(document());cursor.movePosition(QTextCursor::End);cursor.insertText(text);lineFormat();verticalScrollBar()->setValue(verticalScrollBar()->maximum());}
 void clear(){setPlainText(QString());}
};
class FilteredFilesEdit:public ReferenceTextEdit {
protected:
 void paintEvent(QPaintEvent *event)override{ReferenceTextEdit::paintEvent(event);if(document()->isEmpty())return;QTextCursor cursor(document());auto top=cursorRect(cursor).top();QPainter painter(viewport());painter.setPen(Qt::black);painter.drawLine(1,top+16,viewport()->width()-9,top+16);}
public:explicit FilteredFilesEdit(QWidget *parent=nullptr):ReferenceTextEdit(parent){setReadOnly(true);setTextInset(0,3);}
};
template<class Result>struct TaskResult {std::optional<Result> value;QString error;};
template<class Job,class Done,class Failed,class Finish>
void background(QObject *owner,Job job,Done done,Failed failed,Finish finish){
 using T=decltype(job());auto watcher=new QFutureWatcher<TaskResult<T>>(owner);
 QObject::connect(watcher,&QFutureWatcher<TaskResult<T>>::finished,owner,[=]{
  QString error;
  try{auto result=watcher->result();if(result.value)done(*result.value);else error=result.error;}
  catch(const std::exception &e){error=errorText(e);}catch(...){error="未知回调错误";}
  // A failing error callback must not strand task locks or disabled buttons.
  if(!error.isEmpty())try{failed(error);}catch(const std::exception &e){qCritical()<<"后台错误处理失败："<<errorText(e);}catch(...){qCritical()<<"后台错误处理失败";}
  try{finish();}catch(const std::exception &e){qCritical()<<"后台任务收尾失败："<<errorText(e);}catch(...){qCritical()<<"后台任务收尾失败";}
  watcher->deleteLater();
 });
 watcher->setFuture(QtConcurrent::run([job]{TaskResult<T> result;try{result.value=job();}catch(const std::exception &e){result.error=errorText(e);}catch(...){result.error="未知错误";}return result;}));
}
inline QPushButton *button(const QString &text,QObject *owner,std::function<void()> fn){auto b=new QPushButton(text);QObject::connect(b,&QPushButton::clicked,owner,[owner,fn]{try{fn();}catch(const std::exception &e){ReferenceMessageBox::warning(qobject_cast<QWidget*>(owner),"操作失败",errorText(e));}});return b;}
inline QSpinBox *spin(int value=0,int minimum=0,int maximum=65535){auto s=new QSpinBox;s->setRange(minimum,maximum);s->setValue(value);return s;}
inline QAction *menuAction(QMenu &menu,const QString &text,QWidget *owner,const std::function<void()> &work){return menu.addAction(text,owner,[owner,work]{try{work();}catch(const std::exception &e){ReferenceMessageBox::warning(owner,"操作失败",errorText(e));}});}
inline void fillTable(QTableWidget *table,const QStringList &headers,const QVector<QStringList> &rows){QSignalBlocker blocker(table);table->clear();table->setColumnCount(headers.size());table->setHorizontalHeaderLabels(headers);table->setRowCount(rows.size());for(int i=0;i<rows.size();++i)for(int j=0;j<headers.size();++j){auto value=rows[i].value(j);auto item=new QTableWidgetItem(value);item->setToolTip(value);table->setItem(i,j,item);}table->verticalHeader()->hide();if(!table->property("referenceId").isValid()){table->horizontalHeader()->setFixedHeight(23);table->verticalHeader()->setDefaultSectionSize(23);}}
inline QWidget *page(QVBoxLayout *&layout){auto w=new QWidget;layout=new QVBoxLayout(w);layout->setContentsMargins(6,6,6,6);layout->setSpacing(6);return w;}
inline void openPath(const QString &path,bool select=false){if(!QFileInfo::exists(path))fail("路径不存在："+path);if(select){if(!QProcess::startDetached("explorer.exe",{"/select,"+QDir::toNativeSeparators(path)}))fail("无法定位："+path);}else if(!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))fail("无法打开："+path);}
}
