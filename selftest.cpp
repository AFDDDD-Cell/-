#include <winsock2.h>
#include <iphlpapi.h>
#include "selftest.h"
#include "log_encoding.h"
#include "runtime.h"
#include "reload.h"
#include "maintenance.h"
#include "migration.h"
#include "tianlong_merge.h"
#include "extensions.h"
#include "configuration.h"
#include <QtConcurrent>
#include <QScopeGuard>
namespace jl {
namespace {
bool onlyLoopbackListeners(const QVector<quint16> &ports){
 ULONG size=0;if(GetExtendedTcpTable(nullptr,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=ERROR_INSUFFICIENT_BUFFER)return false;
 QByteArray bytes(int(size),0);if(GetExtendedTcpTable(bytes.data(),&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=NO_ERROR)return false;
 auto table=reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(bytes.data());QSet<quint16> found;
 for(DWORD i=0;i<table->dwNumEntries;++i){const auto &row=table->table[i];if(row.dwOwningPid!=GetCurrentProcessId())continue;
  if(ntohl(row.dwLocalAddr)!=0x7f000001)return false;
  auto port=ntohs(quint16(row.dwLocalPort));if(ports.contains(port))found.insert(port);
 }
 return found.size()==ports.size();
}
}
QJsonObject nativeSelftest(){QJsonArray checks;auto require=[&](bool ok,const QString &name){if(!ok)fail("自检失败："+name);checks.append(name);};require(decode(gbk("阳振，技能，装备"))=="阳振，技能，装备","GBK 中文往返");require(Database::bind("SELECT ?, '?'",{QString("角色'甲")})=="SELECT X'"+QString::fromLatin1(gbk("角色'甲").toHex())+"', '?'","SQL 参数与引号");require(Database::bind("SELECT ? /* ? */ -- ?\n",{42}).startsWith("SELECT 42 /* ? */"),"SQL 注释不绑定");require(Database::literal(QVariant())=="NULL","SQL NULL");require(Database::bind("SELECT ?",{databaseUnsignedId(QByteArray("180001000000001"))})=="SELECT 180001000000001","数字角色标识使用十进制SQL参数");require(Database::literal(databaseUnsignedId(QByteArray("18446744073709551615")))=="18446744073709551615","无符号64位标识不丢精度");for(const auto &invalid:QVector<QVariant>{QVariant(),QByteArray("0"),QByteArray("-1"),QByteArray("1x"),QByteArray("18446744073709551616")}){bool rejected=false;try{databaseUnsignedId(invalid);}catch(...){rejected=true;}require(rejected,"无效数字标识被拒绝");}require(Database::literal(QByteArray("a\0b",3))=="X'610062'","二进制零字符");auto blob=callBlob(0x100000,0x401000,123,"阳振",42,{1,"木剑",0});require(blob.size()>512&&blob.contains(gbk("阳振"))&&blob.contains(gbk("木剑")),"Delphi 字符串与调用块");require(blob.mid(480,4)==QByteArray(4,0),"调用完成标志初值");require(binaryMatches(QByteArray::fromHex("008b00ff"),"\\x8b.\\xff").size()==1,"二进制匹配含零字符");for(auto name:{"runtime-patterns","actor-patterns","extension-sites","attribute-fields","gm-reference","clear-tables","reload-patterns"})require(!readJson(QString(":/resources/")+name+".json").isNull(),QString("嵌入资源：")+name);QStringList platformKeys;for(const auto &plugin:QPluginLoader::staticPlugins()){auto data=plugin.metaData();if(data["IID"].toString().contains("QPlatformIntegrationFactoryInterface"))for(auto key:data["MetaData"].toObject()["Keys"].toArray())platformKeys<<key.toString();}require(platformKeys.contains("windows")&&platformKeys.contains("offscreen"),"Windows和offscreen界面插件已内置");
 {
  const auto stored=QByteArray::fromHex("c380c3a8c2b8c39fc2b7c3a5");
  require(display(stored)!="黎高峰"&&logValueText(stored,"UTF-8")=="黎高峰","二区UTF8字段中的GBK转码角色名恢复且复现旧读取差异");
  require(logValueText(QString("黎高峰").toUtf8(),"UTF-8")=="黎高峰","正常UTF8角色名保留");
  require(logValueText(gbk("黎高峰"),"GBK")=="黎高峰","GBK及latin1容器角色名保留");
  require(logValueText(QByteArray("88888"),"UTF-8")=="88888"&&logValueText(QVariant(),"UTF-8").isEmpty(),"数字角色名与空字段保留");
  require(logValueText(QString("é").toUtf8(),"UTF-8")=="é","不可无损恢复GBK的UTF8文字保留");
  require(stored.toHex()=="c380c3a8c2b8c39fc2b7c3a5","角色显示转换不改原始数据库字节");
 }
 {
  QByteArray memory(0x3000,0);
  auto read=[&](quint32 address,int size){if(address>quint32(memory.size())||size<0||quint32(size)>quint32(memory.size())-address)return QByteArray();return memory.mid(int(address),size);};
  auto klass=[&](quint32 vmt,const QByteArray &name,quint32 parent){
   auto text=vmt+64,cell=vmt+160;memory.replace(int(vmt)-44,4,le32(text));memory.replace(int(text),1,QByteArray(1,char(name.size())));memory.replace(int(text)+1,name.size(),name);
   memory.replace(int(vmt)-36,4,le32(parent?cell:0));memory.replace(int(cell),4,le32(parent));
  };
  klass(0x1000,"THeroAct",0);
  require(delphiInherits(read,0x1000,"THeroAct"),"英雄直接基类识别");
  for(const auto &name:{QByteArray("TTaosHero"),QByteArray("TWarriorHero"),QByteArray("TWizardHero")}){klass(0x1400,name,0x1000);require(delphiInherits(read,0x1400,"THeroAct"),"英雄职业子类通过祖先链识别："+QString::fromLatin1(name));}
  klass(0x1800,"TPlayer",0);require(!delphiInherits(read,0x1800,"THeroAct"),"普通人物不可冒充英雄");
  klass(0x1800,"Unrelated",0x1c00);klass(0x1c00,"Cycle",0x1800);require(!delphiInherits(read,0x1800,"THeroAct"),"循环继承链拒绝并结束");
  klass(0x1800,"Broken",0);memory.replace(0x1800-36,4,le32(0xfffffff0));require(!delphiInherits(read,0x1800,"THeroAct"),"损坏父类间接指针拒绝");
  memory[0x1040]=char(255);require(!delphiInherits(read,0x1000,"THeroAct"),"损坏类名长度拒绝");
  require(!delphiInherits(read,0,"THeroAct"),"空英雄类型拒绝");
 }
 {
  auto fixture=[](quint32 base){
   EngineImage e;e.base=base;e.bytes=QByteArray(0x6000,0);
   auto put=[&](int p,quint32 n){e.bytes.replace(p,4,le32(n));};
   e.bytes.replace(0,2,"MZ");put(60,0x80);e.bytes.replace(0x80,4,QByteArray("PE\0\0",4));
   e.bytes.replace(0x86,2,QByteArray::fromHex("0200"));e.bytes.replace(0x94,2,QByteArray::fromHex("e000"));e.bytes.replace(0x98,2,QByteArray::fromHex("0b01"));
   put(0x178+8,0x3000);put(0x178+12,0x1000);put(0x178+36,0x60000020);
   put(0x1a0+8,0x1000);put(0x1a0+12,0x4000);put(0x1a0+36,0xc0000080);
   const quint32 targets[]={0x1800,0x1900,0x2000,0x2800,0x2900,0x2a00};
   QByteArray calls;
   for(int i=0;i<6;++i){calls+=char(0xa1);calls+=le32(base+(i<4?0x4000:0x4004));calls+=QByteArray::fromHex("8b00");if(i==5)calls+=QByteArray::fromHex("8b80c4030000");calls+=char(0xe8);calls+=le32(targets[i]-(0x1100+quint32(calls.size())+4));}
   e.bytes.replace(0x1100,calls.size(),calls);e.bytes.replace(0x2000+1200,11,QByteArray("MonGen.txt\0",11));put(0x4000,base+0x4010);put(0x4010,0x12345000);return e;
  };
  for(auto base:{0x400000U,0x18000000U}){auto e=fixture(base);auto s=monsterReloadSite(e);require(s.function==base+0x2000&&s.managerGlobal==base+0x4000&&s.managerSlot==base+0x4010,"怪物分布入口支持模块重定位且保留管理对象链");}
  auto reject=[&](EngineImage e,const QString &label){bool rejected=false;try{monsterReloadSite(e);}catch(const std::exception&){rejected=true;}require(rejected,label);};
  auto e=fixture(0x400000);e.bytes.replace(0x2000+1200,1,"X");reject(e,"怪物分布错误文件标识拒绝调用");
  e=fixture(0x400000);e.bytes.replace(0x1100+13,4,le32(0x404004));reject(e,"怪物分布调用链管理对象不一致被拒绝");
  e=fixture(0x400000);e.bytes.replace(0x178+36,4,le32(0x40000020));reject(e,"怪物分布非执行节区被拒绝");
  e=fixture(0x400000);e.bytes.replace(0x1100+32,4,le32(0x70000000));reject(e,"怪物分布相对调用越界被拒绝");
  e=fixture(0x400000);e.bytes.replace(0x4000,4,le32(0x401000));reject(e,"怪物分布对象指针槽不能指向代码");
  e=fixture(0x400000);e.bytes.replace(60,4,le32(0xfffffff0));reject(e,"怪物分布截断PE头被拒绝");
  e=fixture(0x400000);auto second=e.bytes.mid(0x1100,78);for(int i=0;i<6;++i){int off=12*i+(i==5?14:8);second.replace(off,4,le32(u32(second,off)-0x100));}e.bytes.replace(0x1200,78,second);reject(e,"怪物分布多个完整调用入口拒绝猜测");
 }
 {
  require((GetErrorMode()&SEM_FAILCRITICALERRORS)!=0,"启动器将无介质磁盘错误返回给程序，防止系统对话框阻塞引擎");
  const QString gatePath="C:/test/GameGate/GGService.exe";
  const ProcessIdentity outer{100,1000,gatePath,10},wrapper{101,1100,gatePath,100},gate{102,1200,"C:/cache/2026091556GGService.vmp.exe",101};
  QVector<ProcessIdentity> snapshot{gate,wrapper,outer,{103,900,"C:/other/GGService.exe",100},{104,1300,"C:/cache/browser.exe",101},{105,1400,"C:/other/GGService.vmp.exe",999}};
  auto family=gatewayFamily(snapshot,gatePath);
  auto has=[](const QVector<ProcessIdentity> &rows,DWORD pid){for(const auto &p:rows)if(p.pid==pid)return true;return false;};
  require(family.size()==3&&has(family,102),"网关沿实际父子链识别外部缓存中的两级派生进程");
  require(!has(family,103)&&!has(family,104)&&!has(family,105),"网关排除早于父进程的PID复用、其他程序及无关同名进程");
  auto remaining=gatewayFamily({gate},gatePath,family);
  require(remaining.size()==1&&remaining.first().pid==102,"外层网关退出后仍跟踪此前确认的实际网关");
  auto reused=gate;reused.created=2000;reused.parentPid=999;
  require(gatewayFamily({reused},gatePath,family).isEmpty(),"网关缓存不接管PID复用的新进程");
  require(parseActorAttribute("luck","-12").toInt()==-12&&parseActorAttribute("hp"," 120 / 250 ").toArray()==QJsonArray{120,250},"属性编辑支持负幸运值及成对数值");
  for(auto invalid:QVector<QPair<QString,QString>>{{"acc","65536"},{"level","-1"},{"hp","100"},{"hp","1/2/3"},{"hp","1.5/2"},{"gold","2147483648"},{"gm_level","-1"}}){bool rejected=false;try{parseActorAttribute(invalid.first,invalid.second);}catch(...){rejected=true;}require(rejected,"属性编辑拒绝越界或错误格式："+invalid.first+"="+invalid.second);}
  bool readOnly=false;try{parseActorAttribute("job_code","1");}catch(...){readOnly=true;}require(readOnly,"职业字段只读");readOnly=false;try{parseActorAttribute("yuanbao","1",true);}catch(...){readOnly=true;}require(readOnly,"英雄不提供人物货币编辑");
  if(sizeof(void*)==4){
   auto memory=static_cast<char*>(VirtualAlloc(nullptr,0x6000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!memory)fail("无法创建属性提交隔离测试内存");auto cleanup=qScopeGuard([&]{VirtualFree(memory,0,MEM_RELEASE);});
   const auto base=quint32(quintptr(memory)),player=base+0x1000,hero=base+0x2000,notify=base+0x4000,record=base+0x4800;
   const auto name=QByteArray("\x04" "test",5);
   auto put=[&](quint32 addr,const QByteArray &bytes){memcpy(memory+(addr-base),bytes.constData(),size_t(bytes.size()));};
   auto get=[&](quint32 addr,int size){return QByteArray(memory+(addr-base),size);};
   const auto notifier=QByteArray::fromHex("a3")+le32(record)+QByteArray::fromHex("8915")+le32(record+4)+QByteArray::fromHex("ff05")+le32(record+8)+QByteArray::fromHex("c3");put(notify,notifier);
   auto prepare=[&]{memset(memory+0x1000,0xa5,0x3000);put(player+0x73,QByteArray(1,0));put(hero+0x73,QByteArray(1,0));put(player+0x106,name);put(hero+0x106,name);put(player+0xbb0,le32(hero));put(record,QByteArray(12,0));};
   auto run=[&](const QString &key,const QByteArray &before,const QByteArray &after,bool isHero=false,quint32 attributes=0,quint32 currency=0,const QByteArray &effectiveOverride=QByteArray()){auto actor=isHero?hero:player;auto effective=key=="hp"?get(actor+0x2ac,8):key=="mp"?get(actor+0x2b4,8):QByteArray();if(!effectiveOverride.isEmpty())effective=effectiveOverride;auto code=attributeEditBlob(base,player,actor,name,actorAttribute(key,isHero),before,after,attributes,currency,isHero,effective);put(base,code);if(!FlushInstructionCache(GetCurrentProcess(),memory,SIZE_T(code.size())))fail("隔离测试缓存刷新失败");return reinterpret_cast<LPTHREAD_START_ROUTINE>(memory)(nullptr);};
   prepare();put(player+0x230,le32(100)+le32(200));require(run("hp",le32(100)+le32(200),le32(150)+le32(300),false,notify)==1&&get(player+0x230,8)==le32(150)+le32(300)&&u32(get(record,12),4)==0x34&&u32(get(record,12),8)==1,"人物双值属性真实执行提交代码及一次通知");
   require(get(player+0x2ac,8)==le32(150)+le32(300),"人物生命修改同步客户端使用的当前值和上限");
   prepare();put(hero+0x238,le32(50)+le32(100));require(run("mp",le32(50)+le32(100),le32(60)+le32(120),true,notify)==1&&get(hero+0x238,8)==le32(60)+le32(120)&&get(hero+0x2b4,8)==le32(60)+le32(120)&&u32(get(record,12),4)==0x384,"英雄魔法同步基础值与当前值并通知英雄");
   prepare();put(player+0x230,le32(100)+le32(200));put(player+0x2ac,le32(99)+le32(200));require(run("hp",le32(100)+le32(200),le32(150)+le32(300),false,notify,0,le32(100)+le32(200))==2&&get(player+0x230,8)==le32(100)+le32(200)&&get(player+0x2ac,8)==le32(99)+le32(200)&&u32(get(record+8,4))==0,"当前生命并发变化时拒绝全部写入与通知");
   prepare();put(hero+0x264,le32(7).left(2));require(run("acc",le32(7).left(2),le32(65535).left(2),true,notify)==1&&get(hero+0x264,4)==QByteArray::fromHex("ffffa5a5")&&u32(get(record,12))==hero&&u32(get(record,12),4)==0x384,"英雄16位属性不覆盖相邻字段且通知英雄");
   prepare();put(player+0x84,le32(0));require(run("luck",le32(0),le32(quint32(-12)))==1&&qint32(u32(get(player+0x84,4)))==-12,"负幸运值写入保留有符号值");
   prepare();put(player+0x675,le32(0).left(2));require(run("gm_level",le32(0).left(2),le32(5).left(2))==1&&get(player+0x675,4)==QByteArray::fromHex("0500a5a5")&&u32(get(record+8,4))==0,"GM等级仅写16位且不发送属性通知");
   prepare();put(player+0x760,le32(10));require(run("yuanbao",le32(10),le32(20),false,notify,notify)==1&&u32(get(record+8,4))==2,"元宝内存提交按原版发送货币及属性两次通知");
   prepare();put(player+0xbd8,le32(10));require(run("lingfu",le32(10),le32(20),false,0,notify)==1&&u32(get(record+8,4))==1,"灵符只发送货币通知");
   prepare();put(player+0x278,le32(11));require(run("level",le32(10),le32(20),false,notify)==2&&u32(get(player+0x278,4))==11&&u32(get(record+8,4))==0,"实时值变化拒绝覆盖且不发送通知");
   prepare();put(player+0x278,le32(10));put(player+0x73,QByteArray(1,1));require(run("level",le32(10),le32(20))==2&&u32(get(player+0x278,4))==10,"提交时人物离线拒绝写入");
   prepare();put(hero+0x278,le32(10));put(player+0xbb0,le32(0));require(run("level",le32(10),le32(20),true)==2&&u32(get(hero+0x278,4))==10,"提交时英雄对象更换拒绝写入");
   prepare();put(player+0x278,le32(10));put(player+0x106,QByteArray("\x04" "else",5));require(run("level",le32(10),le32(20))==2&&u32(get(player+0x278,4))==10,"提交时对象被另一角色复用拒绝写入");
  }
 }
 {
  QTemporaryDir fixture;if(!fixture.isValid())fail("无法建立MySQL配置模拟目录");Environment e(fixture.path());auto global=pathJoin(fixture.path(),"Windows/my.ini");
  auto missing=mysqlConfigurationFiles(e,global);require(missing.size()==1&&missing.contains(global),"天龙MySQL首次运行生成系统配置，不额外创建本地配置");
  writeBytes(global,missing[global]);IniDoc generated(global);
  require(generated.get("mysqld","basedir")==QDir::toNativeSeparators(e.mysql)+"\\"&&generated.get("mysqld","datadir")==QDir::toNativeSeparators(pathJoin(e.mysql,"data"))+"\\","MySQL系统配置指向当前服务端目录");
  require(generated.get("mysqld","port")=="3306"&&generated.get("mysqld","innodb_log_file_size")=="24M"&&generated.get("mysqld","default-storage-engine")=="MyISAM","MySQL内置模板保留天龙参数");
  auto local=pathJoin(e.mysql,"my.ini");writeBytes(local,gbk(";自定义配置\r\n[mysqld]\r\nbasedir=D:/old/\r\ndatadir=D:/old/data/\r\nmax_connections=77\r\n[custom]\r\nkeep=yes\r\n"));writeBytes(global,"[mysqld]\r\nbasedir=D:/phpStudy/MySQL/\r\nold_only=1\r\n");
  auto existing=mysqlConfigurationFiles(e,global);require(existing.size()==2&&existing[global]==missing[global],"系统my.ini已存在时仍用内置模板重建并纠正旧路径");writeBytes(local,existing[local]);IniDoc preserved(local);
  require(preserved.get("mysqld","basedir")==generated.get("mysqld","basedir")&&preserved.get("mysqld","datadir")==generated.get("mysqld","datadir")&&preserved.get("mysqld","max_connections")=="77"&&preserved.get("custom","keep")=="yes"&&existing[local].contains(gbk("自定义配置")),"本地my.ini仅更新两项路径，保留参数注释和编码");
 }
 {
  QTemporaryDir fixture;if(!fixture.isValid())fail("无法建立配置缺项测试目录");Environment e(fixture.path());QDir().mkpath(e.mud);
  writeBytes(e.cfig(),"[config]\r\nAddressIP=192.0.2.1\r\nCentralPort=18088\r\nServerName=custom\r\nmode=0\r\n[extra]\r\nkeep=yes\r\n");e.ensureConfig();IniDoc completed(e.cfig());
  require(completed.get("config","GameGatePort")=="7100"&&completed.get("config","1区端口")=="18088"&&completed.get("config","1区IP")=="192.0.2.1","旧配置缺失项目补齐并沿用已有IP和端口");
  require(completed.get("config","ServerName")=="custom"&&completed.get("config","mode")=="0"&&completed.get("extra","keep")=="yes","补齐配置保留已有值和无关配置");auto bytes=readBytes(e.cfig());e.ensureConfig();require(readBytes(e.cfig())==bytes,"完整配置再次初始化保持内容不变");
 }
 {
  QTemporaryDir fixture;if(!fixture.isValid())fail("无法建立发布回退测试目录");Environment e(fixture.path());auto first=pathJoin(e.root,"a.txt"),last=pathJoin(e.root,"z.txt");writeBytes(first,"original-a");writeBytes(last,"original-z");
  HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(last.utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(locked==INVALID_HANDLE_VALUE)fail("无法锁定模拟发布目标");
  bool rejected=false;try{commitFiles(e,{{first,"new-a"},{last,"new-z"}},"rollback-test");}catch(...){rejected=true;}CloseHandle(locked);
  require(rejected&&readBytes(first)=="original-a"&&readBytes(last)=="original-z","多文件发布后续写入失败时恢复已替换原件");
  require(QFile::remove(first),"移除模拟新文件");locked=CreateFileW(reinterpret_cast<LPCWSTR>(last.utf16()),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(locked==INVALID_HANDLE_VALUE)fail("无法锁定模拟发布目标");rejected=false;try{commitFiles(e,{{first,"new-a"},{last,"new-z"}},"rollback-new-test");}catch(...){rejected=true;}CloseHandle(locked);
  require(rejected&&!QFileInfo::exists(first)&&readBytes(last)=="original-z","多文件发布失败移除本轮新文件且保留原件");
 }
 {
  QTemporaryDir fixture;if(!fixture.isValid())fail("无法建立密码来源测试目录");Environment e(fixture.path());
  auto lua=pathJoin(e.lcWin,"config/application.lua"),ini=pathJoin(e.dbserver,"DBService.ini");
  writeBytes(lua,"m.password = \"stale-login-password\"\n");writeBytes(ini,"[Setup]\r\nDBPassword=current-db-password\r\n");
  require(e.password()=="current-db-password","与天龙一致从DBService.ini读取密码，不采用登录中心旧密码");
  writeBytes(ini,"[Setup]\r\nDBPassword=\r\n");require(e.password().isEmpty(),"DBService显式空密码不被Lua或默认root覆盖");
  writeBytes(ini,"[Setup]\r\nOther=keep\r\n");require(e.password().isEmpty(),"DBPassword缺项遵循天龙空值规则，不猜测登录密码");
  require(QFile::remove(ini),"移除密码来源测试文件");require(e.password().isEmpty(),"DBService文件缺失时不改用登录中心密码");
  bool rejected=false;try{passwordConfiguration(e,"new-password");}catch(...){rejected=true;}require(rejected,"只有Lua配置时在修改数据库前拒绝，避免新密码无法重新读取");
  writeBytes(ini,"[setup]\r\ndbpassword=current-db-password\r\n");writeBytes(lua,"m.password = load_password()\n");
  require(e.password()=="current-db-password","密码来源大小写兼容且不受Lua脚本格式影响");
 }
 {
  QTemporaryDir fixture;if(!fixture.isValid())fail("无法建立密码配置测试目录");Environment e(fixture.path());bool rejected=false;try{passwordConfiguration(e,"new-password");}catch(...){rejected=true;}require(rejected,"密码配置文件缺失时在修改数据库之前拒绝");
  auto lua=pathJoin(e.lcWin,"config/application.lua"),ini=pathJoin(e.dbserver,"DBService.ini");writeBytes(lua,QByteArray("\xef\xbb\xbf")+"-- configuration\r\nm.password = \"old\"\r\nkeep = true\r\n");writeBytes(ini,gbk(";保留说明\r\n[Setup]\r\nDBPassword=old\r\nOther=1\r\n"));
  const auto password=QStringLiteral(R"pwd(a"b\1c'd)pwd");auto changes=passwordConfiguration(e,password);for(auto i=changes.cbegin();i!=changes.cend();++i)writeBytes(i.key(),i.value());
  require(e.password()==password&&luaPasswordValue(decode(readBytes(lua)))==password&&IniDoc(ini).get("Setup","DBPassword")==password,"引号反斜杠密码写入后两个配置读取一致");require(readBytes(lua).startsWith("\xef\xbb\xbf")&&readBytes(lua).contains("keep = true\r\n")&&readBytes(ini).contains(gbk("保留说明")),"修改密码保留配置编码BOM换行与无关内容");
  writeBytes(lua,"m.password = load_password()\n");rejected=false;try{passwordConfiguration(e,"new-password");}catch(...){rejected=true;}require(rejected,"未知Lua密码格式在修改数据库之前拒绝");
  rejected=false;try{passwordConfiguration(e,QStringLiteral("密码"));}catch(...){rejected=true;}require(rejected,"密码字符编码不兼容时预先拒绝");
 }
 QMimeDatabase mime;
 for(const auto &sample:QList<QPair<QString,QString>>{{"test.txt","text/plain"},{"test.json","application/json"},{"test.html","text/html"},{"test.png","image/png"},{"test.zip","application/zip"},{"test.jingliangunknown","application/octet-stream"}})
  require(mime.mimeTypeForFile(sample.first,QMimeDatabase::MatchExtension).name()==sample.second,"完整MIME库扩展名识别："+sample.first);
 require(mime.mimeTypeForData(QByteArray::fromHex("89504e470d0a1a0a0000000d49484452")).name()=="image/png","完整MIME库按内容识别PNG");
 require(QStringList{"application/x-sega-cd-rom","application/x-saturn-rom"}.contains(mime.mimeTypeForFile("test.bin",QMimeDatabase::MatchExtension).name()),"BIN扩展名保留Qt原数据库行为");
 require(mime.allMimeTypes().size()>=779,QString("完整MIME库保留779种有效类型，实际%1").arg(mime.allMimeTypes().size()));
 QTemporaryDir temporary(pathJoin(QCoreApplication::applicationDirPath(),"native-selftest-XXXXXX"));if(!temporary.isValid())fail("无法建立隔离测试目录");auto root=temporary.path();QDir().mkpath(pathJoin(root,"mud2.0/Mir200/Gs1/log"));QDir().mkpath(pathJoin(root,"www"));Environment env(root);auto iniPath=pathJoin(root,"test.ini");auto raw=gbk(";注释\r\n[config]\r\n名字=原值\r\n[other]\r\nkeep=yes\r\n");writeBytes(iniPath,raw);IniDoc ini(iniPath);ini.set("config","名字","阳振");ini.save();require(readBytes(iniPath).contains(gbk("名字=阳振\r\n"))&&decode(readBytes(iniPath)).contains("keep=yes"),"INI 编码换行与无关配置保留");writeBytes(iniPath,raw);bool stale=false;try{ini.set("config","名字","冲突");ini.save();}catch(...){stale=true;}require(stale,"INI 外部改动保护");bool escaped=false;try{checkedPath(root,pathJoin(root,"../outside.txt"));}catch(...){escaped=true;}require(escaped,"路径边界");QStringList lines;for(int i=0;i<212;++i)lines<<QString("第 %1 行 阳振").arg(i);auto logPath=pathJoin(env.gs,"log/test.log");writeBytes(logPath,gbk(lines.join("\r\n")));auto p1=queryLogFile(env,logPath,"阳振",0),p2=queryLogFile(env,logPath,"阳振",200);require(p1.rows.size()==200&&p1.more&&p2.rows.size()==12&&!p2.more,"日志分页 200 + 12");require(logFileCatalog(env).size()==1,"日志来源目录");auto replacement=commitFiles(env,{{logPath,gbk("新日志")}},"selftest");require(readBytes(pathJoin(replacement,QDir(root).relativeFilePath(logPath)))==gbk(lines.join("\r\n")),"文件发布保留完整原件");auto manifest=pathJoin(env.www,"project.manifest");writeBytes(manifest,"{\"version\":\"test\"}");QTcpServer probe;if(!probe.listen(QHostAddress::LocalHost,0))fail("无法获取测试端口");auto port=probe.serverPort();probe.close();IniDoc conf(env.cfig());conf.set("config","CentralPort",QString::number(port));conf.set("config","is1","1");conf.set("config","mode","0");conf.save();auto library=pathJoin(qEnvironmentVariable("TL_ROOT",QCoreApplication::applicationDirPath()),"HPSocket4C.dll");
 {
  auto path=pathJoin(env.gs,"log/encoding-test.log");
  auto sample=QString("中文金条 100%_! '引号'\r\n\r\n最后一行\r\n");
  for(auto codecName:{"GBK","UTF-8","UTF-16LE","UTF-16BE"}){
   auto codec=QTextCodec::codecForName(codecName);QTextCodec::ConverterState state(QTextCodec::IgnoreHeader);
   QByteArray prefix=QByteArray(codecName)=="UTF-16LE"?QByteArray::fromHex("fffe"):QByteArray(codecName)=="UTF-16BE"?QByteArray::fromHex("feff"):QByteArray(codecName)=="UTF-8"?QByteArray::fromHex("efbbbf"):QByteArray();
   writeBytes(path,prefix+codec->fromUnicode(sample.constData(),sample.size(),&state));
   auto page=queryLogFile(env,path,{},0),match=queryLogFile(env,path,"100%_! '引号'",0);
   require(page.rows.size()==3&&page.rows[0][1]=="中文金条 100%_! '引号'"&&page.rows[1][1].isEmpty()&&page.rows[2][1]=="最后一行"&&!page.more,QString("文件日志编码及真实空行：")+codecName);
   require(match.rows.size()==1&&match.rows[0][0]=="1",QString("文件日志普通文字匹配：")+codecName);
   auto content=QString("填充上甲乙0123456789\r\n").repeated(600000)+QString("尾部中文标记\r\n");
   QTextCodec::ConverterState largeState(QTextCodec::IgnoreHeader);
   writeBytes(path,prefix+codec->fromUnicode(content.constData(),content.size(),&largeState));
   auto tail=queryLogFile(env,path,"尾部中文标记",0);
   require(QFileInfo(path).size()>8*1024*1024&&tail.rows.size()==1&&tail.rows[0][1]=="尾部中文标记"&&tail.note.contains("8MB"),QString("超过8MB日志按完整字符及换行读取：")+codecName);
  }
  writeBytes(path,QByteArray());require(queryLogFile(env,path).rows.isEmpty(),"空日志不产生伪记录");
  writeBytes(path,QByteArray("a\n"));require(queryLogFile(env,path).rows.size()==1,"日志末尾换行不产生伪记录");
  writeBytes(path,QByteArray("a\0b",3));bool binary=false;try{queryLogFile(env,path);}catch(...){binary=true;}require(binary,"二进制日志明确拒绝");
  writeBytes(path,QByteArray::fromHex("fffe41000a"));bool incomplete=false;try{queryLogFile(env,path);}catch(...){incomplete=true;}require(incomplete,"UTF16不完整字符明确拒绝");
 }
 IniDoc deletedIni(iniPath);require(QFile::remove(iniPath),"移除隔离INI以模拟外部删除");bool deletedConflict=false;try{deletedIni.save();}catch(...){deletedConflict=true;}require(deletedConflict&&!QFileInfo::exists(iniPath),"INI外部删除不会被静默重建");
 IniDoc createdIni(iniPath);writeBytes(iniPath,raw);bool createdConflict=false;try{createdIni.save();}catch(...){createdConflict=true;}require(createdConflict&&readBytes(iniPath)==raw,"INI外部新建不会被覆盖");
 CentralService service;bool missing=false;try{service.start(env,pathJoin(root,"missing-HPSocket4C.dll"),true);}catch(...){missing=true;}require(missing&&!portOpen(port),"HPSocket缺失明确拒绝启动");
 require(service.start(env,library,true),"隔离中央服务启动");require(service.socketLibraryPath()==QFileInfo(library).absoluteFilePath()&&service.socketLibraryVersion()!=0,"直接加载天龙HPSocket4C.dll");
 auto socketVersion=service.socketLibraryVersion();auto address="http://127.0.0.1:"+QString::number(port);
 require(QJsonDocument::fromJson(httpGet(QUrl(address+"/reg?id=bad&psw=bad&safecode=bad"))).object()["des"].toString()=="注册失败！\r\n密码不能小于6位，不能大于12位","HPSocket注册校验与天龙提示一致");
 require(httpGet(QUrl(address+"/project.manifest"))==readBytes(manifest),"中央静态资源响应");
 require(onlyLoopbackListeners({port}),"自检中央仅监听IPv4回环地址");
 auto exchange=[&](const QByteArray &first,const QByteArray &second=QByteArray()){QTcpSocket socket;socket.connectToHost(QHostAddress::LocalHost,port);if(!socket.waitForConnected(3000))fail("HPSocket测试连接失败");socket.write(first);socket.waitForBytesWritten(3000);if(!second.isEmpty()){QThread::msleep(40);socket.write(second);socket.waitForBytesWritten(3000);}QByteArray response;QElapsedTimer timeout;timeout.start();while(socket.state()!=QAbstractSocket::UnconnectedState&&timeout.elapsed()<10000){if(socket.waitForReadyRead(100))response+=socket.readAll();}response+=socket.readAll();return response;};
 auto fragmented=exchange("GET /project.manifest HTTP/1.1\r\nHost: local", "host\r\n\r\n");require(fragmented.endsWith(readBytes(manifest)),"HPSocket分段请求处理");
 auto head=exchange("HEAD /project.manifest HTTP/1.1\r\nHost: localhost\r\n\r\n");require(head.startsWith("HTTP/1.1 200")&&head.endsWith("\r\n\r\n")&&head.contains("Content-Length: "+QByteArray::number(readBytes(manifest).size())),"HPSocket HEAD不发送正文");
 auto traversal=exchange("GET /assets/%2e%2e/%2e%2e/test.ini HTTP/1.1\r\nHost: localhost\r\n\r\n");require(traversal.startsWith("HTTP/1.1 403"),"HPSocket路径越界拒绝");
 writeBytes(pathJoin(env.www,"serverlist.json"),"{\"servers\":[],\"verinfo\":[]}");auto posted=exchange("POST /account HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n\r\n");require(posted.startsWith("HTTP/1.1 200")&&posted.contains("\"serverlist\""),"HPSocket服务器列表POST响应");
 QDir().mkpath(pathJoin(env.www,"DownLoad"));QByteArray large(512*1024+13,'x');large[65536]='y';writeBytes(pathJoin(env.www,"DownLoad/test.bin"),large);
 require(httpGet(QUrl(address+"/DownLoad/test.bin"),{},10000,1024*1024)==large,"HPSocket大文件分块发送完整");
 QList<QFuture<QByteArray>> concurrent;for(int i=0;i<6;++i)concurrent<<QtConcurrent::run([address]{return httpGet(QUrl(address+"/project.manifest"));});bool concurrentOk=true;for(auto future:concurrent){future.waitForFinished();concurrentOk=concurrentOk&&future.result()==readBytes(manifest);}require(concurrentOk,"HPSocket并发资源请求");
 QTcpSocket incomplete;incomplete.connectToHost(QHostAddress::LocalHost,port);require(incomplete.waitForConnected(3000),"HPSocket停止前建立未完成连接");incomplete.write("GET /");incomplete.waitForBytesWritten(1000);service.stop();require(!portOpen(port),"中央服务停止释放端口");
 require(service.start(env,library,true)&&httpGet(QUrl(address+"/project.manifest"))==readBytes(manifest),"HPSocket停止后重新启动");
 {
  const auto helper=pathJoin(root,"listener-child.exe");
  require(QFile::copy(QCoreApplication::applicationFilePath(),helper),"建立隔离子进程副本");
  const auto child=launchProgram(helper,{"--shutdown-child","helper",root},false);
  auto cleanup=qScopeGuard([&]{writeBytes(pathJoin(root,"saved"),"done");QElapsedTimer wait;wait.start();while(sameProcess(child)&&wait.elapsed()<6000)QThread::msleep(50);});
  QElapsedTimer ready;ready.start();while(!QFileInfo::exists(pathJoin(root,"ready-helper"))&&ready.elapsed()<5000)QThread::msleep(50);
  require(QFileInfo::exists(pathJoin(root,"ready-helper"))&&sameProcess(child),"隔离子进程已运行");
  service.stop();require(!portOpen(port),"子进程仍运行时停止中央服务释放监听端口");
  require(service.start(env,library,true)&&httpGet(QUrl(address+"/project.manifest"))==readBytes(manifest),"子进程仍运行时中央服务可重新启动");service.stop();
 }

 auto asset=pathJoin(env.www,"assets/res/test.bin");QDir().mkpath(QFileInfo(asset).absolutePath());writeBytes(asset,"first");
 auto original=readBytes(manifest);auto hot=previewManifest(env,"1.0.1");require(readBytes(manifest)==original,"天龙热更获取信息不写清单");
 writeBytes(asset,"other");auto changed=previewManifest(env,"1.0.1");require(hot["assets"]!=changed["assets"],"天龙热更识别等长资源变更");
 bool obsolete=false;try{saveManifest(env,hot);}catch(...){obsolete=true;}require(obsolete,"天龙热更拒绝保存过期预览");
 saveManifest(env,changed);require(readJson(manifest).object()==changed&&!readJson(pathJoin(env.www,"version.manifest")).object().contains("assets"),"天龙热更双清单保存结构");
 bool duplicate=false;try{strictJson("{\"a\":1,\"\\u0061\":2}");}catch(...){duplicate=true;}require(duplicate,"迁移JSON拒绝转义重复字段");require(strictJson("{\"a\":[1,true,null,{\"b\":\"x\"}]}").isObject(),"迁移JSON嵌套结构");require(migrationDecode(migrationValue(QByteArray("a\0b",3))).toByteArray()==QByteArray("a\0b",3),"合区包base64二进制往返");bool invalid=false;try{migrationDecode(QJsonObject{{"bytes","!bad"}});}catch(...){invalid=true;}require(invalid,"合区包拒绝无效base64");
 auto mongo=pathJoin(root,"normal.json");writeBytes(mongo,R"json([{"normal_id":"测试账号","pt_id":"pt1","password":"明文","safecode":"安全","login_ip":"127.0.0.1","create_time":{"$date":{"$numberLong":"1700000000000"}}}])json");auto accounts=parseMongoAccounts(mongo);require(accounts.size()==1&&display(accounts[0]["uid"])=="测试账号"&&!accounts[0]["create_time"].toString().isEmpty(),"Mongo账号字段及日期转换");
 Player p;p.name="甲";p.info["ip"]="127.0.0.1";Player q=p;q.name="乙";require(excessPlayers({p,q},1).size()==1&&excessPlayers({p,q},1)[0].name=="乙","同IP超额候选");bool names=false;try{excessPlayers({p,p},1);}catch(...){names=true;}require(names,"同名角色暂停自动断线");
 auto sites=readJson(":/resources/extension-sites.json").object()["mfd"].toArray();QByteArray image;for(auto item:sites){auto row=item.toArray();auto before=row[0].toString();before.replace("??","12");image+=QByteArray::fromHex(before.toLatin1())+QByteArray::fromHex(row[1].toString().toLatin1())+QByteArray::fromHex(row[2].toString().toLatin1())+QByteArray(12,0);}auto plan=quantityPlan(image,0x400000,"mfd",true);require(plan.first.size()==4&&!plan.second,"扩展四处指令一致性识别");for(auto patch:plan.first)image.replace(int(patch.address-0x400000),patch.after.size(),patch.after);auto disable=quantityPlan(image,0x400000,"mfd",false);require(disable.second&&disable.first.size()==4,"扩展恢复原指令计划");image[int(plan.first[0].address-0x400000)]=char(0xcc);bool unknown=false;try{quantityPlan(image,0x400000,"mfd",false);}catch(...){unknown=true;}require(unknown,"扩展拒绝未知第三方修改");require(heroHookBlob(0x100000,0x400000,0x401000,QByteArray::fromHex("a100204000")).size()==19,"英雄跳转块长度及返回结构");
 
 // The original service button opens central + up to three optional HTTP
 // listeners through the same request handler. Engine shutdown retains them.
 QTcpServer probes[3];QVector<quint16> extraPorts;
 for(int i=0;i<3;++i){require(probes[i].listen(QHostAddress::LocalHost,0),"获取隔离通讯端口");extraPorts<<probes[i].serverPort();conf.set("config","prot"+QString::number(i+1),QString::number(extraPorts.last()));}
 conf.save();for(auto &probe:probes)probe.close();
 ProcessManager lifecycle(env);require(lifecycle.central.start(env,library,true),"启动中央及三路通讯服务");
 auto allPorts=extraPorts;allPorts.prepend(port);require(onlyLoopbackListeners(allPorts),"自检中央及三路通讯均仅监听回环地址");
 for(auto extra:extraPorts)require(httpGet(QUrl("http://127.0.0.1:"+QString::number(extra)+"/project.manifest"))==readBytes(manifest),"通讯端口共用HTTP处理器");
 lifecycle.stopAll();require(lifecycle.central.running()&&portOpen(port),"一键关闭引擎保留中央服务");
 for(auto extra:extraPorts)require(portOpen(extra),"一键关闭引擎保留通讯服务");
 lifecycle.central.stop();require(!portOpen(port),"停止服务关闭中央端口");for(auto extra:extraPorts)require(!portOpen(extra),"停止服务关闭通讯端口");
 require(probes[1].listen(QHostAddress::LocalHost,extraPorts[1]),"模拟通讯端口占用");
 bool partialFailed=false;try{lifecycle.central.start(env,library,true);}catch(...){partialFailed=true;}
 require(partialFailed&&!lifecycle.central.running()&&!portOpen(port)&&!portOpen(extraPorts[0]),"通讯端口失败清理本轮已开启监听");probes[1].close();
 for(auto check:tianlongMergeChecks(root))checks.append(check);
 require(temporary.remove(),"隔离测试文件清理");return {{"ok",true},{"checks",checks},{"socket_library",library},{"socket_library_version",double(socketVersion)}};}
QJsonObject serverReadChecks(const QString &root){Environment env(root);if(!env.valid())fail("服务端目录无效");Database db(env.password());QJsonObject report{{"root",root}};auto values=db.query("SELECT 123, NULL, ?, ?, ?",{gbk("阳振"),QByteArray("a\0b",3),QString("x' OR 1=1 --")});if(values.rows.size()!=1||display(values.rows[0][0])!="123"||!values.rows[0][1].isNull()||display(values.rows[0][2])!="阳振"||values.rows[0][3].toByteArray()!=QByteArray("a\0b",3)||display(values.rows[0][4])!="x' OR 1=1 --")fail("MySQL 协议与参数验证失败");report["mysql_protocol"]=true;report["central_credentials"]=centralCredentialChecks(env);report["stditems_count"]=display(db.query("SELECT COUNT(*) FROM mir3.stditems").rows[0][0]);report["role_count"]=display(db.query("SELECT COUNT(*) FROM mir3.user_index").rows[0][0]);report["log_table_count"]=logTablePlan(env.password()).size();QJsonArray procs;for(auto key:{"mysql","db","itemlog","lg","gg","m2"})for(auto p:processes(env.exe(key)))procs.append(QJsonObject{{"key",key},{"pid",double(p.pid)},{"created",QString::number(p.created)}});report["processes"]=procs;if(!processes(env.exe("m2")).isEmpty()){auto players=onlinePlayers(env);report["online_count"]=players.size();auto identity=processes(env.exe("m2"));if(identity.size()==1){report["m2_window_count"]=windows(identity[0].pid).size();HANDLE h=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,identity[0].pid);if(!h)fail("M2只读进程访问失败");try{auto image=engineImage(h);report["runtime_registry"]=image.registry.size();CloseHandle(h);}catch(...){CloseHandle(h);throw;}}}report["ok"]=true;return report;}
}
