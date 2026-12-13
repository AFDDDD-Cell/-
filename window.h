#pragma once
#include "ui_helpers.h"
#include "data.h"
#include "gamelog.h"
#include "engine_process.h"
#include "runtime.h"
#include "configuration.h"
#include "reload.h"
namespace jl {
class RefreshRoleCombo:public QComboBox {
public:using QComboBox::QComboBox;std::function<void()> refresh;bool waiting=false;
 void showPopup()override{if(waiting)return;waiting=true;if(refresh)refresh();else finish(true);}
 void finish(bool ok){bool show=waiting;waiting=false;if(ok&&show&&hasFocus()&&isVisible())QComboBox::showPopup();}
 void hidePopup()override{waiting=false;QComboBox::hidePopup();}
};
class LauncherWindow:public QMainWindow {
public:
 explicit LauncherWindow(bool validation=false);
 Environment env;std::unique_ptr<ProcessManager> manager;QJsonObject settings;bool busy=false;
 void log(const QString &text);void programStatus(const QString &text);
 void job(const std::function<QString()> &work,const std::function<void(QString)> &done={},const std::function<void()> &failed={},int controlId=0);
 QString password()const;bool enginesStopped()const;bool taskActive()const;
 void requestReload(const QString &action,int controlId=0);void gmAction(const QString &action,std::optional<Player> selected=std::nullopt);
 QTabWidget *tabs=nullptr,*superTabs=nullptr,*m2Tabs=nullptr;QVector<DataGrid*> grids;
protected:void closeEvent(QCloseEvent *event)override;
private:
 friend QJsonObject uiFixtureChecks(const QString &directory);
 enum MainTask { Service, Start, Stop, DatabaseTask, Configuration, Inspect, Gate };
 QSet<MainTask> mainTasks;
 bool serviceReady=false,pendingStop=false,pendingStopForce=false;
 bool mergeSingleAvailable=false,mergeMultiAvailable=true;
 bool canMainTask(MainTask task);
 void initializeDatabase();
 std::function<QString()> validationMysql;
 std::function<void()> holdControls(QObject *trigger,int fallback=0);
 void syncMergeButtons();
 void mainJob(MainTask task,const std::function<QString()> &work,const std::function<void(QString)> &done={});
 void syncMainButtons();void finishMainTask(MainTask task);void stopEngines(bool force);
 std::function<QVector<Player>()> validationPlayers;
 std::function<void(const Player&,const QJsonObject&,const QString&,const QJsonValue&,bool)> validationAttribute;
 std::function<void(const Player&,const QJsonObject&,bool)> validationConfiscate;
 std::function<void(const Player&,const QJsonObject&,const QVector<int>&,int,bool)> validationEquipment;
 void confiscateEquipment(const Player &player,const QPair<bool,QJsonObject> &snapshot);
 void updateEquipmentSnapshot(const Player &player,const QPair<bool,QJsonObject> &snapshot,const QJsonObject &updated,bool removeRow);
 void editActorCell(QTableWidgetItem *item,bool hero);
 std::function<int(const Player&,const QString&,int,int)> validationVariable;
 std::function<QString(const QString&,const Player&,int&)> validationGmAction;
 std::function<QString(const QString&,const QString&,const QString&,const QString&)> validationReload;
 std::function<int()> validationCloseChoice;
 std::function<QString(bool,bool)> validationExit;
 void refreshPlayers(bool updateOnline=true);
 QWidget *mergePanel();QWidget *mainPage();QWidget *basicPage();QWidget *dataPage();QWidget *accountsPage();QWidget *commandsPage();QWidget *superPage();QWidget *m2Page();QWidget *rechargePage();QWidget *hotPage();QWidget *otherGmPage();QWidget *mongoPage();
 void saveSettings();void loadEnvironment();void chooseRoot();bool canLeave();void startAll();void stopAll();void backup();void restore();void oneClick();void loadAccounts();void editCredential(int row,int column);void editRole(int row);void populateOnline();void editEquipmentCell(QTableWidgetItem *item);void maintainTick();
 QLineEdit *dbPassword=nullptr,*gameName=nullptr,*zoneIp=nullptr,*backupDir=nullptr,*m2Path=nullptr,*ggPath=nullptr,*reloadMap=nullptr,*reloadNpc=nullptr,*reloadMonsters=nullptr;
 QComboBox *ip=nullptr;QSpinBox *centralPort=nullptr,*loginPort=nullptr,*gatePort=nullptr,*zonePort=nullptr;QVector<QLineEdit*> extraPorts;
 QCheckBox *eyeTool=nullptr,*zoneOne=nullptr,*pangu=nullptr,*watchdog=nullptr,*scheduled=nullptr,*closeDb=nullptr,*customM2=nullptr,*customGg=nullptr;QRadioButton *singleAccount=nullptr,*forceClose=nullptr;
 QPushButton *centralButton=nullptr;ReferenceTextEdit *startupOutput=nullptr,*reloadOutput=nullptr,*cleanupOutput=nullptr;QLabel *rootLabel=nullptr;
 QTableWidget *accountTable=nullptr,*onlineTable=nullptr,*heroTable=nullptr,*equipmentTable=nullptr;AccountRoles accounts;QLineEdit *accountWord=nullptr;QComboBox *accountType=nullptr;
 QVector<Player> players,rolePlayers;int selectedOnlineRow=-1;QVector<QPair<bool,QJsonObject>> equipmentSnapshots;bool showingHeroEquipment=false;RefreshRoleCombo *roleCombo=nullptr;QLabel *gmStatus=nullptr;QMap<QString,QLineEdit*> gmText;QMap<QString,QLineEdit*> gmNumber;QMap<QString,QCheckBox*> gmCheck;ReferenceTextEdit *mailItems=nullptr;QRadioButton *mailYb=nullptr;
 QTimer *stateTimer=nullptr,*maintenanceTimer=nullptr,*announceTimer=nullptr;QVector<GameLogPanel*> logPanels;QVector<std::function<bool()>> dirtyChecks,busyChecks;
 bool validation=false,closing=false,exitApproved=false,playersBusy=false,switching=false;QPushButton *cancelTask=nullptr;QString lastBackupDay;int hungCount=0;
 ReferenceTextEdit *announcement=nullptr;QSpinBox *announceLoops=nullptr,*announceBg=nullptr,*announceFg=nullptr;QDoubleSpinBox *announceDelay=nullptr,*announceInterval=nullptr;QStringList announceLines;int announceIndex=0,announceRound=0;bool announceActive=false;
 void announceNext();void syncAnnouncementButtons();void extensionTick();void extensionChanged(const QString &key,bool enabled);void loginTick();
 QMap<QString,QCheckBox*> extensionChecks;QMap<QString,bool> extensionDesired;ProcessIdentity extensionApplied;bool extensionStopped=false;QTimer *loginTimer=nullptr;QSpinBox *loginLimit=nullptr,*loginInterval=nullptr;std::atomic_uint loginGeneration{0};int savedLoginLimit=100;
};
}
