#pragma once
#include "core.h"
#include "hpsocket.h"
namespace jl {
QByteArray httpGet(const QUrl &url,const QMap<QByteArray,QByteArray> &headers={},int timeout=5000,int limit=65536);
QString findNginx(const Environment &env);QString prepareNginx(const Environment &env);
QString sharedAccountCenter(const Environment &env);
bool trustedPeer(const Environment &env,const QString &ip);
QJsonObject accountApi(const Environment &env,const QString &password,const QString &route,const QUrlQuery &query,const QString &peer,const QString &database="account");
QString verifyTicket(const Environment &env,const QString &password,const QUrlQuery &query,const QString &database="account");
QJsonObject centralCredentialChecks(const Environment &env);
class CentralService {
public:
 CentralService();~CentralService();
 bool start(const Environment &env,const QString &socketLibrary={},bool loopbackOnly=false);
 QString socketLibraryPath()const;quint32 socketLibraryVersion()const;
 void stop();bool running()const;bool reused=false;quint16 port=0;
private:mutable QMutex stateMutex{QMutex::Recursive};QString externalExe,externalPrefix;quint32 externalPid=0;quint64 externalCreated=0;QThread thread;QObject *host;HpSocketServer *server=nullptr;QVector<HpSocketServer*> extraServers;QVector<quint16> boundPorts;bool boundLoopback=false;
};
}
