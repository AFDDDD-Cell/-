#pragma once
#include "ui_helpers.h"
namespace jl {
class ReferenceStyle:public QProxyStyle {
public:ReferenceStyle():QProxyStyle(QStyleFactory::create("windows")){}
 void drawItemText(QPainter *p,const QRect &r,int flags,const QPalette &palette,bool enabled,const QString &text,QPalette::ColorRole role=QPalette::NoRole)const override{
  p->save();if((flags&Qt::AlignHCenter)&&!(flags&Qt::TextWordWrap)){auto width=p->fontMetrics().horizontalAdvance(text);p->setClipRect(QRect(r.x()+(r.width()-width)/2,r.y(),width,r.height()),Qt::IntersectClip);}QProxyStyle::drawItemText(p,r,flags,palette,enabled,text,role);p->restore();
 }
 int styleHint(StyleHint hint,const QStyleOption *option=nullptr,const QWidget *widget=nullptr,QStyleHintReturn *data=nullptr)const override{if(hint==SH_EtchDisabledText)return 0;return QProxyStyle::styleHint(hint,option,widget,data);}
 int pixelMetric(PixelMetric metric,const QStyleOption *option=nullptr,const QWidget *widget=nullptr)const override{if(metric==PM_IndicatorWidth||metric==PM_IndicatorHeight||metric==PM_ExclusiveIndicatorWidth||metric==PM_ExclusiveIndicatorHeight)return 13;return QProxyStyle::pixelMetric(metric,option,widget);}
 void drawComplexControl(ComplexControl control,const QStyleOptionComplex *option,QPainter *painter,const QWidget *widget=nullptr)const override{
  if(control!=CC_ComboBox){QProxyStyle::drawComplexControl(control,option,painter,widget);return;}
  painter->save();painter->fillRect(option->rect,Qt::white);painter->setPen(QColor("#646464"));painter->drawRect(option->rect.adjusted(0,0,-1,-1));auto arrow=subControlRect(CC_ComboBox,option,SC_ComboBoxArrow,widget);QStyleOption a;a.rect=arrow;a.state=option->state;drawPrimitive(PE_IndicatorArrowDown,&a,painter,widget);painter->restore();
 }
 void drawPrimitive(PrimitiveElement element,const QStyleOption *option,QPainter *painter,const QWidget *widget=nullptr)const override{
  if(element!=PE_IndicatorCheckBox&&element!=PE_IndicatorRadioButton&&element!=PE_IndicatorArrowDown){QProxyStyle::drawPrimitive(element,option,painter,widget);return;}
  painter->save();auto r=option->rect;bool enabled=option->state&State_Enabled;painter->setPen(QColor(enabled?"#707070":"#bcbcbc"));painter->setBrush(Qt::white);
  if(element==PE_IndicatorArrowDown){auto c=r.center();painter->drawPolyline(QPolygon()<<QPoint(c.x()-3,c.y()-1)<<QPoint(c.x(),c.y()+2)<<QPoint(c.x()+3,c.y()-1));}
  else if(element==PE_IndicatorCheckBox){painter->drawRect(r.adjusted(0,0,-1,-1));if(option->state&State_On){painter->setPen(QPen(enabled?Qt::black:Qt::gray,2));painter->drawPolyline(QPolygon()<<QPoint(r.left()+3,r.top()+6)<<QPoint(r.left()+5,r.top()+9)<<QPoint(r.left()+10,r.top()+3));}}
  else{painter->setRenderHint(QPainter::Antialiasing);painter->drawEllipse(r.adjusted(0,0,-1,-1));if(option->state&State_On){painter->setPen(Qt::NoPen);painter->setBrush(enabled?Qt::black:Qt::gray);painter->drawEllipse(r.adjusted(4,4,-4,-4));}}
  painter->restore();
 }
 void drawControl(ControlElement element,const QStyleOption *option,QPainter *painter,const QWidget *widget=nullptr)const override{
  if(element==CE_ComboBoxLabel){
   // The reference combo keeps a white background while focused. Windows style
   // otherwise chooses highlightedText (white), making the selected name vanish.
   if(auto combo=qstyleoption_cast<const QStyleOptionComboBox*>(option)){auto label=*combo;label.state&=~State_HasFocus;QProxyStyle::drawControl(element,&label,painter,widget);return;}
  }
  if(element!=CE_ScrollBarAddLine&&element!=CE_ScrollBarSubLine&&element!=CE_ScrollBarSlider&&element!=CE_ScrollBarAddPage&&element!=CE_ScrollBarSubPage){QProxyStyle::drawControl(element,option,painter,widget);return;}
  auto slider=qstyleoption_cast<const QStyleOptionSlider*>(option);if(!slider){QProxyStyle::drawControl(element,option,painter,widget);return;}
  auto r=option->rect;bool horizontal=slider->orientation==Qt::Horizontal;bool enabled=(option->state&State_Enabled)&&slider->maximum>slider->minimum;painter->save();painter->fillRect(r,Qt::white);
  if(element==CE_ScrollBarSlider&&enabled){painter->fillRect(r,QColor("#dddddd"));painter->setPen(QColor("#bcbcbc"));painter->drawRect(r.adjusted(0,0,-1,-1));painter->setPen(QColor("#707070"));for(int d=-2;d<=2;d+=2){if(horizontal)painter->drawLine(r.center().x()+d,r.center().y()-3,r.center().x()+d,r.center().y()+3);else painter->drawLine(r.center().x()-3,r.center().y()+d,r.center().x()+3,r.center().y()+d);}}
  else if(element==CE_ScrollBarAddLine||element==CE_ScrollBarSubLine){painter->setPen(QColor("#bcbcbc"));painter->drawRect(r.adjusted(0,0,-1,-1));bool visibleArrow=enabled||(widget&&widget->property("referenceIdleArrows").toBool());painter->setPen(QColor(visibleArrow?"#606060":"#bcbcbc"));auto c=r.center();int sign=element==CE_ScrollBarAddLine?1:-1;QPolygon arrow;if(horizontal)arrow<<QPoint(c.x()-sign,c.y()-3)<<QPoint(c.x()+2*sign,c.y())<<QPoint(c.x()-sign,c.y()+3);else arrow<<QPoint(c.x()-3,c.y()-sign)<<QPoint(c.x(),c.y()+2*sign)<<QPoint(c.x()+3,c.y()-sign);painter->drawPolyline(arrow);}
  painter->restore();
 }
};
class ReferenceTabBar:public QTabBar {
protected:
 QSize tabSizeHint(int index)const override{auto text=tabText(index);int width=text=="SQL"?50:text=="NPC信息"?52:text=="GM命令"||text=="超级GM"||text=="M2配置"||text=="数据库"?50:fontMetrics().horizontalAdvance(text)+11;return QSize(width,24);}
 void paintEvent(QPaintEvent*)override{
  QPainter painter(this);auto draw=[&](int index){bool selected=index==currentIndex();auto r=tabRect(index).adjusted(selected?-2:0,selected?0:2,selected?2:-1,-2);QLinearGradient shade(r.topLeft(),r.bottomLeft());shade.setColorAt(0,QColor(selected?"#eeeeee":"#e7e7e7"));shade.setColorAt(1,QColor(selected?"#f0f0f0":"#d6d6d6"));painter.fillRect(r,shade);painter.setPen(QColor("#91a7b4"));painter.drawLine(r.left()+1,r.top(),r.right()-1,r.top());painter.drawLine(r.left(),r.top()+1,r.left(),r.bottom());painter.drawLine(r.right(),r.top()+1,r.right(),r.bottom());if(!selected)painter.drawLine(r.bottomLeft(),r.bottomRight());painter.setPen(selected?Qt::blue:Qt::black);painter.drawText(tabRect(index).adjusted(0,selected?-1:1,0,selected?-1:1),Qt::AlignCenter,tabText(index));};
  for(int i=0;i<count();++i){if(i!=currentIndex())draw(i);}
  if(currentIndex()>=0)draw(currentIndex());
 }
public:explicit ReferenceTabBar(QWidget *parent=nullptr):QTabBar(parent){setDrawBase(false);setExpanding(false);}
};
class ReferenceTabs:public QTabWidget {
 bool nested;
 void alignContents(){auto stack=findChild<QStackedWidget*>();if(!stack)return;int left=nested?5:4,top=nested?26:24;QRect target(left,top,width()-left-(nested?0:4),height()-top-(nested?0:4));if(stack->geometry()!=target)stack->setGeometry(target);auto bar=tabBar();auto position=QPoint(nested?4:2,0);if(bar->pos()!=position)bar->move(position);}
protected:
 bool event(QEvent *e)override{bool result=QTabWidget::event(e);if(e->type()==QEvent::Resize||e->type()==QEvent::Show||e->type()==QEvent::LayoutRequest||e->type()==QEvent::PolishRequest)alignContents();return result;}
public:explicit ReferenceTabs(bool child=false,QWidget *parent=nullptr):QTabWidget(parent),nested(child){setTabBar(new ReferenceTabBar(this));}
};
inline QJsonObject referenceControl(int id){
 static auto controls=readJson(":/resources/ui-reference.json").object();
 return controls[QString::number(id)].toObject();
}
inline QWidget *referencePage(bool nested=false){auto w=new QWidget;w->setProperty("referenceOrigin",nested?QPoint(35,150):QPoint(31,124));return w;}
template<class T>T *referencePlace(T *control,QWidget *parent,int id){
 auto rect=referenceControl(id)["rect"].toArray();Q_ASSERT(rect.size()==4);
 QPoint origin=parent->property("referenceOrigin").toPoint();
 if(origin.isNull())origin=QPoint(31,124);
 control->setParent(parent);control->setMinimumSize(0,0);control->setMaximumSize(QWIDGETSIZE_MAX,QWIDGETSIZE_MAX);
 control->setGeometry(rect[0].toInt()-origin.x(),rect[1].toInt()-origin.y(),rect[2].toInt()-rect[0].toInt(),rect[3].toInt()-rect[1].toInt());
 if(qobject_cast<QPushButton*>(control))control->setProperty("referenceEvenButton",control->height()%2==0);
 control->setObjectName("reference_"+QString::number(id));control->setProperty("referenceId",id);control->setProperty("referenceOrigin",QPoint(rect[0].toInt(),rect[1].toInt()));
 control->show();return control;
}
inline QLabel *referenceLabel(QWidget *p,int id){auto c=referencePlace(new ReferenceLabel(referenceControl(id)["text"].toString()),p,id);c->setWordWrap(c->height()>28||c->text().contains('\n'));if(c->height()%2)c->setContentsMargins(0,0,0,1);return c;}
inline QGroupBox *referenceGroup(QWidget *p,int id){return referencePlace(new ReferenceGroupBox(referenceControl(id)["text"].toString()),p,id);}
inline QPushButton *referenceButton(QWidget *p,int id,QObject *owner,std::function<void()> fn){return referencePlace(button(referenceControl(id)["text"].toString(),owner,std::move(fn)),p,id);}
class ReferenceCellDelegate:public QStyledItemDelegate {
public:explicit ReferenceCellDelegate(QTableWidget *table):QStyledItemDelegate(table){}
 void paint(QPainter *painter,const QStyleOptionViewItem &option,const QModelIndex &index)const override{
  auto view=static_cast<QTableWidget*>(parent());QStyleOptionViewItem styled(option);initStyleOption(&styled,index);bool focus=styled.state&QStyle::State_HasFocus;
  const int tableId=view->property("referenceId").toInt();
  const bool searchTable=tableId==570||tableId==2950||tableId==3030||tableId==430||tableId==330||tableId==270||tableId==210;
  const bool highlight=searchTable&&(styled.state&QStyle::State_Selected);
  styled.state&=~QStyle::State_HasFocus;if(!highlight)styled.state&=~QStyle::State_Selected;
  styled.rect.adjust(1,0,0,0);if(index.column()==0&&!highlight)styled.backgroundBrush=QColor("#f0f0f0");if(index.column()==0&&index.row()==view->currentRow()){styled.font.setBold(true);styled.fontMetrics=QFontMetrics(styled.font);}view->style()->drawControl(QStyle::CE_ItemViewItem,&styled,painter,view);if(focus){painter->save();painter->setPen(Qt::black);painter->drawRect(option.rect.adjusted(1,1,-2,-2));painter->restore();}
 }
};
inline void referenceTable(QTableWidget *t){int tableId=t->property("referenceId").toInt();if(tableId!=3180&&tableId!=3190){QFont gridFont("Microsoft YaHei");gridFont.setPixelSize(12);gridFont.setStyleStrategy(QFont::PreferAntialias);t->setFont(gridFont);QFont headerFont(gridFont);headerFont.setFamilies({"Verdana","Microsoft YaHei"});t->horizontalHeader()->setFont(headerFont);}t->setTextElideMode(Qt::ElideNone);t->verticalHeader()->hide();t->horizontalHeader()->setMinimumSectionSize(1);t->horizontalHeader()->setFixedHeight(23);t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);t->verticalHeader()->setMinimumSectionSize(20);t->verticalHeader()->setDefaultSectionSize(24);t->setSelectionBehavior(QAbstractItemView::SelectItems);t->setWordWrap(false);int id=t->property("referenceId").toInt();if(id!=3180&&id!=3190)t->setProperty("nativeGrid",true);if(id!=3180&&id!=3190&&!t->property("referenceDelegate").toBool()){t->setItemDelegate(new ReferenceCellDelegate(t));t->setProperty("referenceDelegate",true);}}
inline void referenceColumns(QTableWidget *t,const QVector<int> &widths){for(int c=0;c<widths.size()&&c<t->columnCount();++c)t->setColumnWidth(c,widths[c]);}
inline int referenceAttributeWidth(const QString &header,int column){if(column==0)return header=="ID"?35:98;if(header=="AllowFlag")return 52;if(header.endsWith("名称"))return 100;if(header=="可否观测隐形"||header=="默认最大威力")return 80;if(header.contains("所需等级"))return 75;return 60;}
inline void referenceNumeric(QAbstractSpinBox *s){s->setButtonSymbols(QAbstractSpinBox::NoButtons);s->setFrame(true);}
class ColorPalette:public QWidget {
 int hovered=-1;
 QRect cell(int n)const{return QRect(4+(n%7)*18,4+(n/7)*18,12,12);}
 int hit(QPoint p)const{for(int n=0;n<values.size();++n)if(cell(n).adjusted(-2,-2,2,2).contains(p))return n;return p.y()>=97?values.size():-1;}
protected:
 void paintEvent(QPaintEvent*)override{QPainter p(this);p.fillRect(rect(),QColor("#f0f0f0"));p.setPen(Qt::white);p.drawLine(0,0,width()-1,0);p.drawLine(0,0,0,height()-1);p.setPen(QColor("#808080"));p.drawLine(width()-1,0,width()-1,height()-1);p.drawLine(0,height()-1,width()-1,height()-1);for(int n=0;n<values.size();++n){auto r=cell(n);if(n==hovered||values[n]==selected){p.setPen(QColor("#808080"));p.drawRect(r.adjusted(-2,-2,2,2));}p.fillRect(r,values[n]);p.setPen(QColor("#a0a0a0"));p.drawRect(r.adjusted(0,0,-1,-1));}p.setPen(QColor("#a0a0a0"));p.drawLine(4,94,123,94);if(hovered==values.size())p.fillRect(QRect(2,97,126,27),QColor("#d8e8f8"));p.setPen(Qt::black);p.drawText(QRect(2,97,126,27),Qt::AlignCenter,"其它颜色...");}
 void mouseMoveEvent(QMouseEvent *e)override{hovered=hit(e->pos());update();}
 void leaveEvent(QEvent*)override{hovered=-1;update();}
 void mouseReleaseEvent(QMouseEvent *e)override{if(e->button()!=Qt::LeftButton)return;auto n=hit(e->pos());if(n<0)return;hide();choose(n<values.size()?values[n]:QColor());}
 void keyPressEvent(QKeyEvent *e)override{if(e->key()==Qt::Key_Escape){hide();return;}if(e->key()==Qt::Key_Return||e->key()==Qt::Key_Space){hide();choose(hovered==values.size()?QColor():values[qMax(0,hovered)]);return;}int step=e->key()==Qt::Key_Right?1:e->key()==Qt::Key_Left?-1:e->key()==Qt::Key_Down?7:e->key()==Qt::Key_Up?-7:0;if(step){hovered=qBound(0,(hovered<0?0:hovered)+step,values.size());update();}}
public:
 QVector<QColor> values;QColor selected;std::function<void(QColor)> choose;
 explicit ColorPalette(QWidget *owner):QWidget(owner,Qt::Popup){setObjectName("gmColorPalette");setFixedSize(130,128);setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);for(auto value:{"#000000","#000080","#008000","#008080","#800000","#800080","#808000","#c0c0c0","#808080","#0000ff","#00ff00","#00ffff","#ff0000","#ff00ff","#ffff00","#ffffff","#8080ff","#5830e0","#80e000","#00e080","#c06000","#ffa8ff","#d8d800","#ececec","#9000ff","#0088ff","#80a080","#0060c0","#ff8000","#ff5080","#ff80c0","#606060"})values<<QColor(value);}
 void setSelection(QColor color){selected=color;hovered=values.indexOf(color);update();}
};
class ColorCombo:public QComboBox {
 ColorPalette *popup=nullptr;
public:
 void showPopup()override{if(!popup){popup=new ColorPalette(this);popup->choose=[this](QColor color){if(!color.isValid()){color=referenceColorDialog(this,QColor(currentData().toString()));if(!color.isValid())return;}auto value=color.name();int index=findData(value);if(index<0){addItem(value,value);index=count()-1;}setCurrentIndex(index);update();};}popup->setSelection(QColor(currentData().toString()));popup->setAttribute(Qt::WA_DontShowOnScreen,window()->testAttribute(Qt::WA_DontShowOnScreen));auto pos=mapToGlobal(QPoint(0,height()));if(auto screen=QGuiApplication::screenAt(pos)){auto area=screen->availableGeometry();pos.setX(qBound(area.left(),pos.x(),area.right()-popup->width()+1));if(pos.y()+popup->height()>area.bottom()+1)pos.setY(mapToGlobal(QPoint()).y()-popup->height());}popup->move(pos);popup->show();popup->setFocus();}
 void hidePopup()override{if(popup)popup->hide();QComboBox::hidePopup();}
protected:void paintEvent(QPaintEvent*)override{QStylePainter painter(this);QStyleOptionComboBox option;initStyleOption(&option);option.currentText.clear();painter.drawComplexControl(QStyle::CC_ComboBox,option);auto rect=style()->subControlRect(QStyle::CC_ComboBox,&option,QStyle::SC_ComboBoxEditField,this);painter.setPen(Qt::black);painter.setBrush(QColor(currentData().toString()));painter.drawRect(rect.adjusted(1,1,-2,-2));}
};
class CommitOnOutsideClick:public QObject {
 QTableWidget *table;
public:explicit CommitOnOutsideClick(QTableWidget *t):QObject(t),table(t){qApp->installEventFilter(this);}
protected:bool eventFilter(QObject *obj,QEvent *event)override{if(event->type()==QEvent::MouseButtonPress){auto focus=QApplication::focusWidget();auto target=qobject_cast<QWidget*>(obj);if(focus&&qobject_cast<QLineEdit*>(focus)&&table->isAncestorOf(focus)&&target&&target!=focus&&!focus->isAncestorOf(target))focus->clearFocus();}return false;}
};
}
