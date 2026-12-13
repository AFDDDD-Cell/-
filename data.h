#pragma once
#include "core.h"
#include <QtWidgets>
namespace jl {
struct TableData {QString database,table;QVector<Column> columns;QVector<QVector<QVariant>> rows;};
using RowEdits=QMap<int,QMap<int,QString>>;
TableData fetchTable(const QString &password,const QString &label);
QPair<int,QString> saveRows(const QString &password,const TableData &data,const RowEdits &edits,const QString &root);
QPair<int,QString> saveIdentity(const QString &password,const QVector<Column> &columns,const QVector<QVariant> &original,const QString &field,const QString &value,const QString &root);
struct AccountRoles {TableData accounts;QVector<QStringList> rows;QVector<int> accountIndex;QVector<QVariant> roleUserIds,rolePtids;};
AccountRoles fetchAccountRoles(const QString &password);
class TextDocument {
public:
 TextDocument(const QString &root,const QString &path);
 QString text;QString save(const QString &updated);
private:QString root,path,newline;QByteArray before;bool utf8=false,bom=false;
};
class DataGrid:public QWidget {
public:
 DataGrid(QString label,std::function<QString()> password,std::function<QString()> root,QWidget *parent=nullptr);
 void load();bool dirty()const{return !edits.isEmpty();}bool busy=false;
 std::function<bool()> available;
 QTableWidget *table;QLabel *status;
private:
 friend QJsonObject uiFixtureChecks(const QString &directory);
 QString label;std::function<QString()> password,root;TableData data;RowEdits edits;bool filling=false;QLineEdit *search;QComboBox *queryType;QPushButton *saveButton,*loadButton,*insertButton=nullptr;
 void populate();void save();void addRow();void find(int direction);void setQueryFields(const QStringList &headers);
};
}
