#pragma once
#include "core.h"
#include "central.h"
#include <atomic>
#include <windows.h>
namespace jl {
struct ProcessIdentity {DWORD pid=0;quint64 created=0;QString path;DWORD parentPid=0;};
struct WindowInfo {HWND handle=nullptr;QString type,text;bool visible=false,enabled=false;QRect rect;};
QVector<ProcessIdentity> processes(const QString &exactPath={});
QVector<ProcessIdentity> gatewayFamily(const QVector<ProcessIdentity> &snapshot,const QString &executable,const QVector<ProcessIdentity> &remembered={});
bool sameProcess(const ProcessIdentity &p);
QVector<WindowInfo> windows(DWORD pid,HWND parent=nullptr);
bool clickWindow(HWND handle);
int tcpConnections(DWORD pid,quint16 port,bool listening);
bool processHung(DWORD pid);
ProcessIdentity launchProgram(const QString &exe,const QStringList &args={},bool visible=false);
struct ServiceInfo {bool exists=false;DWORD state=0;QString binary;};
ServiceInfo mysqlService();
bool mysqlServiceOwned(const Environment &env,const ServiceInfo &service);
bool mysqlConfigMatches(const Environment &env);
QMap<QString,QByteArray> mysqlConfigurationFiles(const Environment &env,const QString &systemIni);
void prepareMysqlConfiguration(const Environment &env);
void installMysql(const Environment &env);
void uninstallMysql(const Environment &env);
void relocateMysql(const Environment &env);
void startMysql(const Environment &env);
void stopMysql(const Environment &env);
class ProcessManager {
public:
 explicit ProcessManager(Environment env,std::function<void(QString)> status={},std::function<void(QString)> log={});
 Environment env;CentralService central;std::atomic_bool cancelled{false};
 QVector<ProcessIdentity> matching(const QString &key)const;
 bool running(const QString &key)const;
 void start(const QString &key);void stop(const QString &key,bool force=false);
 bool startAll(const QString &pangu={},const QString &eyeTool={},bool resetCancellation=true);void stopAll(bool force=false,bool database=false);
 bool startDatabaseEngine();bool startItemLogEngine();bool startGameGate(bool beforeM2=false);
 bool gameGateWaitsForM2=false;
 QString panguPath;
 void prepareM2Monitor();bool m2Loaded();bool waitM2();
private:
 mutable QMutex gateMutex;
 mutable QVector<ProcessIdentity> gateFamily;
 struct Cursor {qint64 offset=0;QByteArray tail;QDateTime created;};
 QMap<QString,Cursor> cursors;
 std::function<void(QString)> status,log;
 bool waitPort(int port,int seconds);void checkCancelled();
};
}
