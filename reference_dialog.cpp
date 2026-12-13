#include "reference_dialog.h"
#include "core.h"
#include <QScopeGuard>
#include <windows.h>
namespace jl {
namespace {
QMessageBox::StandardButton show(QWidget *parent,const QString &title,const QString &text,QMessageBox::Icon icon){
 const bool question=icon==QMessageBox::Question;
 // Fixture owners use an inspectable Qt modal; actual desktop acceptance uses
 // the native dialog below and checks its controls through Win32.
 if(parent&&parent->window()->property("validationDialogs").toBool()){
  if(question)return QMessageBox::question(parent,title,text);
  if(icon==QMessageBox::Warning)return QMessageBox::warning(parent,title,text);
  if(icon==QMessageBox::NoIcon){QMessageBox box(icon,title,text,QMessageBox::Ok,parent);if(parent->window()->testAttribute(Qt::WA_DontShowOnScreen))box.setAttribute(Qt::WA_DontShowOnScreen);return QMessageBox::StandardButton(box.exec());}
  return QMessageBox::information(parent,title,text);
 }
 UINT flags=question?MB_YESNO|MB_ICONQUESTION:MB_OK|(icon==QMessageBox::NoIcon?0:icon==QMessageBox::Warning?MB_ICONWARNING:MB_ICONINFORMATION);
 auto owner=parent?reinterpret_cast<HWND>(parent->window()->winId()):nullptr;
 int result=MessageBoxW(owner,reinterpret_cast<LPCWSTR>(text.utf16()),reinterpret_cast<LPCWSTR>(title.utf16()),flags);
 if(result==0)fail("无法显示确认窗口，错误码："+QString::number(GetLastError()));
 if(result==IDYES)return QMessageBox::Yes;
 if(result==IDNO)return QMessageBox::No;
 return result==IDOK?QMessageBox::Ok:QMessageBox::Cancel;
}
}
QMessageBox::StandardButton ReferenceMessageBox::question(QWidget *parent,const QString &title,const QString &text){return show(parent,title,text,QMessageBox::Question);}
QMessageBox::StandardButton ReferenceMessageBox::warning(QWidget *parent,const QString &title,const QString &text){return show(parent,title,text,QMessageBox::Warning);}
QMessageBox::StandardButton ReferenceMessageBox::information(QWidget *parent,const QString &title,const QString &text){return show(parent,title,text,QMessageBox::Information);}
QMessageBox::StandardButton ReferenceMessageBox::plain(QWidget *parent,const QString &title,const QString &text){return show(parent,title,text,QMessageBox::NoIcon);}
void prepareDetailedMessageBox(QMessageBox &box){
 if(auto yes=box.button(QMessageBox::Yes))yes->setText("是(&Y)");
 if(auto no=box.button(QMessageBox::No))no->setText("否(&N)");
 for(auto button:box.buttons())if(box.buttonRole(button)==QMessageBox::ActionRole){
  button->setText("显示详细信息…");
  QObject::connect(button,&QAbstractButton::clicked,&box,[button]{
   QTimer::singleShot(0,button,[button]{button->setText(button->text().contains("Hide")||button->text().contains("隐藏")?"隐藏详细信息…":"显示详细信息…");});
  });
 }
 box.setStyleSheet("QMessageBox QPushButton {min-width:75px;min-height:23px;padding:0px 6px;margin:0px;} QMessageBox QDialogButtonBox {spacing:8px;}");
}
void prepareStandardDialog(QDialog &dialog){
 if(dialog.parentWidget()&&dialog.parentWidget()->window()->testAttribute(Qt::WA_DontShowOnScreen))dialog.setAttribute(Qt::WA_DontShowOnScreen);
 for(auto box:dialog.findChildren<QDialogButtonBox*>()){
  for(auto button:box->buttons()){button->setMinimumSize(75,23);button->setStyleSheet("min-width:75px;min-height:23px;padding:0px 6px;margin:0px;");}
  for(auto pair:QVector<QPair<QDialogButtonBox::StandardButton,QString>>{{QDialogButtonBox::Ok,"确定"},{QDialogButtonBox::Cancel,"取消"},{QDialogButtonBox::Save,"保存"}})
   if(auto button=box->button(pair.first))button->setText(pair.second);
 }
 dialog.setStyleSheet("QDialogButtonBox QPushButton {min-width:75px;min-height:23px;padding:0px 6px;margin:0px;} QDialogButtonBox {spacing:8px;}");
}
namespace {
class ColorDialogTranslator:public QTranslator {
public:
 bool isEmpty()const override{return false;}
 QString translate(const char *context,const char *source,const char *,int)const override{
  if(QByteArray(context)=="QPlatformTheme"){
   if(QByteArray(source)=="OK")return "确定";
   if(QByteArray(source)=="Cancel")return "取消";
  }
  if(QByteArray(context)!="QColorDialog")return {};
  static const QMap<QString,QString> texts{
   {"Select Color","颜色"},{"&Basic colors","基本颜色(&B)"},{"&Custom colors","自定义颜色(&C)"},
   {"&Add to Custom Colors","添加到自定义颜色(&A)"},{"&Pick Screen Color","拾取屏幕颜色(&P)"},
   {"Hu&e:","色调(&E)："},{"&Sat:","饱和度(&S)："},{"&Val:","亮度(&V)："},
   {"&Red:","红(&R)："},{"&Green:","绿(&G)："},{"Bl&ue:","蓝(&U)："},
   {"A&lpha channel:","透明度(&L)："},{"&HTML:","颜色代码(&H)："},
   {"Cursor at %1, %2\nPress ESC to cancel","光标位置 %1，%2\n按 Esc 取消"}};
  return texts.value(QString::fromUtf8(source));
 }
};
}
QColor referenceColorDialog(QWidget *parent,const QColor &initial){
 ColorDialogTranslator translator;QCoreApplication::installTranslator(&translator);
 auto cleanup=qScopeGuard([&]{QCoreApplication::removeTranslator(&translator);});
 QColorDialog dialog(initial,parent);dialog.setOption(QColorDialog::DontUseNativeDialog);
 dialog.setWindowTitle("颜色");prepareStandardDialog(dialog);
 for(auto button:dialog.findChildren<QPushButton*>())button->setMinimumHeight(23);
 return dialog.exec()==QDialog::Accepted?dialog.selectedColor():QColor();
}
int ReferenceInputDialog::getInt(QWidget *parent,const QString &title,const QString &label,int value,int minimum,int maximum,int step,bool *ok){
 QInputDialog dialog(parent);dialog.setWindowTitle(title);dialog.setLabelText(label);dialog.setInputMode(QInputDialog::IntInput);
 dialog.setIntRange(minimum,maximum);dialog.setIntStep(step);dialog.setIntValue(value);dialog.setOkButtonText("确定");dialog.setCancelButtonText("取消");prepareStandardDialog(dialog);
 const bool accepted=dialog.exec()==QDialog::Accepted;if(ok)*ok=accepted;return accepted?dialog.intValue():value;
}
QString ReferenceInputDialog::getText(QWidget *parent,const QString &title,const QString &label,QLineEdit::EchoMode mode,const QString &text,bool *ok){
 QInputDialog dialog(parent);dialog.setWindowTitle(title);dialog.setLabelText(label);dialog.setInputMode(QInputDialog::TextInput);
 dialog.setTextEchoMode(mode);dialog.setTextValue(text);dialog.setOkButtonText("确定");dialog.setCancelButtonText("取消");prepareStandardDialog(dialog);
 const bool accepted=dialog.exec()==QDialog::Accepted;if(ok)*ok=accepted;return accepted?dialog.textValue():QString();
}
}
