#include "mail_database.h"
#include "log_encoding.h"
namespace jl {
quint64 mailRecipientId(Database &db,const QString &name,const QString &database){
 const auto table=qualified(database,"user_index");
 const auto codec=logColumnCodecs(db,table).value("chrname");QVariantList params;
 const auto condition=encodedTextEquals("ChrName",name,codec,params);
 auto rows=db.query("SELECT UserId FROM "+table+" WHERE "+condition+" AND COALESCE(IsDelete,0)=0",params).rows;
 if(rows.size()!=1||display(rows[0][0]).isEmpty())fail("角色数据库身份无效或不唯一");
 return databaseUnsignedId(rows[0][0]);
}
void validateMailItems(Database &db,const QSet<QString> &names,const QString &database){
 if(names.isEmpty())return;
 const auto table=qualified(database,"stditems");const auto codec=logColumnCodecs(db,table).value("iname");
 for(const auto &name:names){
  QVariantList params;const auto condition=encodedTextEquals("iname",name,codec,params);
  if(db.query("SELECT idx FROM "+table+" WHERE "+condition,params).rows.size()!=1)fail("物品名称不存在或不唯一："+name);
 }
}
MailReceiptReader::MailReceiptReader(Database &database,const QString &schema):db(database),mailTable(qualified(schema,"mailitem")),attachmentTable(qualified(schema,"attachitem")),codecs(logColumnCodecs(db,mailTable)){}
quint64 MailReceiptReader::find(quint64 userId,const QString &name,const QString &context,int type,int amount,int count){
 QVariantList params{userId};QStringList conditions{"recvId=?"};
 conditions<<encodedTextEquals("recvName",name,codecs.value("recvname"),params);
 conditions<<encodedTextEquals("title","邮件系统",codecs.value("title"),params);
 conditions<<encodedTextEquals("context",context,codecs.value("context"),params);
 auto rows=db.query("SELECT idx,moneyType,moneyCount,attachNum FROM "+mailTable+" WHERE "+conditions.join(" AND "),params).rows;
 if(rows.size()>1)fail("发现重复邮件记录");
 if(rows.isEmpty())return 0;
 const auto &row=rows.first();
 if(display(row[1]).toInt()!=type||display(row[2]).toInt()!=amount||display(row[3]).toInt()!=count)fail("邮件货币或附件数量回读不一致");
 const auto id=databaseUnsignedId(row[0]);
 auto attachments=db.query("SELECT LENGTH(data) FROM "+attachmentTable+" WHERE mailId=?",{id}).rows;
 if(attachments.size()!=count)return 0;
 for(const auto &attachment:attachments)if(display(attachment[0]).toInt()!=208)return 0;
 return id;
}
}
