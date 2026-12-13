#pragma once
#include "core.h"
#include <QtWidgets>
namespace jl {
QJsonArray gameLogEncodingFixtureChecks(const QString&,const QString&,const QString&);
struct GameLogResult {QStringList headers;QVector<QStringList> rows;quint64 total=0;int tables=0;bool more=false;};
GameLogResult queryGameLogs(const QString &password,const QDate &start,const QDate &end,const QString &condition,const QString &keyword,quint64 offset=0,const QString &database="itemlog");
quint64 exportGameLogs(const QString &password,const QDate &start,const QDate &end,const QString &condition,const QString &keyword,const QString &path,const QString &database="itemlog");
class GameLogPanel:public QWidget {
public:
 explicit GameLogPanel(std::function<QString()> password,QWidget *parent=nullptr);
 bool busy=false;
 void clear();
 void query(quint64 offset=0);
 QDateEdit *start,*end;QComboBox *condition;QLineEdit *keyword;QTableWidget *table;QLabel *status;
private:
 std::function<QString()> password;QPushButton *search,*exportButton,*previous,*next;quint64 offset=0;bool more=false;
 void enable();void headers();void exportAll();
};
}
