#pragma once
#include "ui_helpers.h"
#include "data.h"
#include "maintenance.h"
namespace jl {
class TextPanel:public ReferenceGroupBox {public:TextPanel(const QString &title,std::function<QString()> root,const QString &relative,QWidget *parent=nullptr);bool dirty()const;private:std::function<QString()> root;QString relative;std::unique_ptr<TextDocument> document;ReferenceTextEdit *editor;QPushButton *saveButton,*loadButton;QLabel *status;void load();void save();};
class FileGrid:public QWidget {public:FileGrid(std::function<QString()> root,const QString &relative,const QStringList &headers,const QString &mode,QWidget *parent=nullptr);bool dirty()const{return !changes.isEmpty();}QTableWidget *table;void setReload(std::function<void()> action);private:std::function<QString()> root;QString relative,mode;QStringList headers,lines;QVector<int> lineIndices;QSet<int> changes;std::unique_ptr<TextDocument> doc;QLabel *status;QLabel *monsterTotal=nullptr;QLineEdit *keyword;QComboBox *queryType;int dataColumns=0;int offset=0;QPushButton *reloadButton=nullptr;void load();void save();void find(int direction);QString scriptPath(int row);void openScript(int row,bool edit);};
class LogQueryPanel:public QWidget {public:LogQueryPanel(std::function<Environment()> env,std::function<QString()> password,QWidget *parent=nullptr);bool busy=false;private:std::function<Environment()> env;std::function<QString()> password;QComboBox *kind,*sources;QLineEdit *keyword;QTableWidget *table;QLabel *status;QPushButton *previous,*next;int offset=0;bool more=false;void clearResults();void load();void query(int start);};
}
