#pragma once
#include <QtWidgets>
namespace jl {
// Simple reference dialogs use the same Windows message-box controls as Tianlong.
// Detailed migration review remains a Qt dialog to retain expandable records.
class ReferenceMessageBox {
public:
 static QMessageBox::StandardButton question(QWidget *parent,const QString &title,const QString &text);
 static QMessageBox::StandardButton warning(QWidget *parent,const QString &title,const QString &text);
 static QMessageBox::StandardButton information(QWidget *parent,const QString &title,const QString &text);
 static QMessageBox::StandardButton plain(QWidget *parent,const QString &title,const QString &text);
};
void prepareDetailedMessageBox(QMessageBox &box);
void prepareStandardDialog(QDialog &dialog);
QColor referenceColorDialog(QWidget *parent,const QColor &initial);
class ReferenceInputDialog {
public:
 static int getInt(QWidget *parent,const QString &title,const QString &label,int value,int minimum,int maximum,int step,bool *ok);
 static QString getText(QWidget *parent,const QString &title,const QString &label,QLineEdit::EchoMode mode,const QString &text,bool *ok);
};
}
