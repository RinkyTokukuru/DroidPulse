#include "appearance.h"
#include <QPainter>
#include <QApplication>
#include <QSvgRenderer>
#include <QPainterPath>
#include <QPalette>

namespace UiLab {
static QIcon render(const QString &body) {
    QSvgRenderer svg(("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"+body+"</svg>").toUtf8());
    QIcon result;
    for (int n : {16,20,24,32,48,64,96,128}) {
        QPixmap px(n,n); px.fill(Qt::transparent);
        QPainter p(&px);
        svg.render(&p);
        p.end();
        result.addPixmap(px);
    }
    return result;
}
QIcon brand() {
    return render("<path d='M1 6L12 0.6L23 6L12 11.6Z' fill='#ff9b67'/>"
        "<path d='M1 7.5L11.3 12.8V23.7L1 18.3Z' fill='#bf4023'/>"
        "<path d='M12.7 12.8L23 7.5V18.3L12.7 23.7Z' fill='#472951'/>"
        "<path d='M16 14L20 14L16 18Z' fill='#ffedd8'/>");
}
QIcon icon(const QString &key, const QString &color) {
    static const QHash<QString, QString> symbols {
        {"home","M3 4H12V13H3ZM16 4H21V9H16ZM3 17H12V20H3ZM16 13H21V20H16Z"},
        {"library","M4 4V20M8 4V20M12 5V20M15 5L21 19"},
        {"history","M3 11a9 9 0 1 1 2 7M3 4v7h6M12 7v5l4 2"},
        {"settings","M4 6H9M13 6H20M4 12H14M18 12H20M4 18H6M10 18H20M9 4V8H13V4ZM14 10V14H18V10ZM6 16V20H10V16Z"},
        {"phone","M7 2H17Q19 2 19 4V20Q19 22 17 22H7Q5 22 5 20V4Q5 2 7 2ZM11 18H13"},
        {"refresh","M20 5V11H14M20 11A8 8 0 1 0 19 16"},
        {"open","M3 18V5H10L12 8H21V11M3 19L6 11H22L19 19Z"},
        {"package","M12 2L22 7V17L12 22L2 17V7ZM2 7L12 12L22 7M12 12V22M7 4.5L17 9.5"},
        {"play","M6 4L20 12L6 20Z"},
        {"stop","M5 5H19V19H5Z"},
        {"rotate","M3 12A9 9 0 0 1 18 5L21 8M21 3V8H16M21 12A9 9 0 0 1 6 19L3 16M3 21V16H8"},
        {"mark","M5 21V4C10 1 14 7 20 4V15C14 18 10 12 5 15"},
        {"menu","M5 12h.2M12 12h.2M19 12h.2"},
        {"save","M12 3V15M7 10L12 15L17 10M4 15V20H20V15"},
        {"list","M4 6H20M4 12H20M4 18H14"},
        {"camera","M3 7H7L9 4H15L17 7H21V20H3ZM16 13A4 4 0 1 1 8 13A4 4 0 1 1 16 13"},
        {"link","M9 15L15 9M6 12L4 14A4 4 0 0 0 10 20L13 17M11 7L14 4A4 4 0 0 1 20 10L18 12"}
    };
    return render("<path d='"+symbols.value(key)+"' fill='none' stroke='"+color+"' stroke-width='"+
                  (key=="menu"?"3.3":"1.75")+"' stroke-linecap='round' stroke-linejoin='round'/>");
}
void applyTheme(QApplication &app) {
    app.setStyle("Fusion");
    app.setFont(QFont("Segoe UI",10));
    QPalette p;
    p.setColor(QPalette::Window,QColor("#f8f5ef"));
    p.setColor(QPalette::Base,QColor("#fffdf9"));
    p.setColor(QPalette::AlternateBase,QColor("#f8f4ef"));
    p.setColor(QPalette::Button,QColor("#fffdf9"));
    p.setColor(QPalette::Highlight,QColor("#ffddcc"));
    p.setColor(QPalette::HighlightedText,QColor("#44232a"));
    for (auto role : { QPalette::Text, QPalette::WindowText, QPalette::ButtonText }) {
        p.setColor(role,QColor("#302536"));
        p.setColor(QPalette::Disabled,role,QColor("#837b80"));
    }
    p.setColor(QPalette::PlaceholderText,QColor("#786d79"));
    p.setColor(QPalette::Link,QColor("#9c3316"));
    app.setPalette(p);
    app.setStyleSheet(R"CSS(
        QMainWindow, QDialog, QWidget#shell, QWidget#page { background:#f8f5ef; }
        QFrame#top { background:#fffdf9; border-bottom:1px solid #dcd5ce; }
        QFrame#slab { background:#402949; border:0px; }
        QFrame#slab QLabel { color:#fff9ed; }
        QFrame#slab QLabel#caption { color:#dbcce2; }
        QFrame#slab QLabel#railTitle {font-size:21px; font-weight:600; color:#fffbf6;}
        QFrame#slab QLabel#railOverline {font-size:11px; letter-spacing:1.6px; font-weight:600; color:#d5b9df;}
        QFrame#slab QLabel#railStatus {font-size:13px;font-weight:600;color:#ffc28d;}
        QFrame#slab QComboBox {background:#553c5f; border:1px solid #816c8b;color:#fff7f2; padding:7px;}
        QFrame#slab QComboBox:disabled {color:#ebdcee;}
        QFrame#slab QPushButton {background:#553c5f;color:#fffaf0;border:1px solid #80678a;}
        QFrame#slab QPushButton:hover {background:#664970;}
        QFrame#slab QPushButton:disabled {background:#4b3554;border:1px solid #654f70;color:#ae99b5;}
        QFrame#slab QPushButton#light {background:#ffbc91;color:#361f32;border:none;padding:10px;font-weight:650;}
        QFrame#slab QPushButton#light:hover {background:#ffd2af;}
        QFrame#slab QPushButton#light:disabled {background:#644d6c;color:#ecdeec;}
        QFrame#slab QPushButton#subtle {background:transparent;color:#ebdcee; border:none; padding:3px;}
        QFrame#slab QPushButton#subtle:hover {color:#ffcca7;}
        QFrame#slab QPushButton#subtle:disabled {color:#a990ae;}
        QFrame#rule { background:#ddd4cb; min-height:1px;max-height:1px; }
        QFrame#slab QFrame#rule {background:#705879;}
        QFrame#actions {background:#eee7df; border-radius:8px;}
        QLabel#title { font-size:23px; font-weight:650; color:#38253e; }
        QLabel#hero {font-size:38px; font-weight:700; color:#38253e;}
        QLabel#eyebrow {color:#a6361d; font-size:11px; font-weight:650; letter-spacing:2px;}
        QLabel#blurb {color:#726474; font-size:15px;}
        QLabel#caption { color:#756978; font-size:13px; }
        QLabel#subtitle { color:#402d45; font-size:16px; font-weight:600; }
        QLabel#brand { font-size:21px; font-weight:750; color:#38233e; }
        QLabel#accent { color:#a6351c; font-weight:600; }
        QLabel#clock { color:#583a5d; font-size:15px;font-weight:600; }
        QPushButton, QToolButton, QComboBox, QLineEdit, QSpinBox {
           background:#fffdf9; border:1px solid #d7cec7; border-radius:6px; padding:6px 10px; min-height:18px;
        }
        QPushButton:hover, QToolButton:hover, QComboBox:hover {background:#f7ede7; border-color:#c49c90;}
        QPushButton:pressed, QToolButton:pressed, QPushButton:checked, QToolButton:checked {background:#ffded0; color:#8d291b;}
        QPushButton#primary {background:#b93d22; color:white; border:1px solid #b93d22; font-weight:600;padding:9px 16px;}
        QPushButton#primary:hover {background:#99301c;}
        QPushButton#primary:pressed {background:#86281a;}
        QPushButton:disabled,QPushButton#primary:disabled,QToolButton:disabled {background:#eeeae6; color:#90878b; border-color:#ded6d0;}
        QPushButton#nav {padding:17px 13px 15px; border:none; border-radius:0px; border-bottom:3px solid transparent; background:transparent; color:#716476;font-size:14px;}
        QPushButton#nav:hover {background:#f6efea;}
        QPushButton#nav:checked {border-bottom:3px solid #c44526; color:#9a301a; font-weight:600;}
        QPushButton#textButton {color:#a7351c;border:none; background:transparent; padding:5px 2px;font-weight:600;}
        QPushButton#textButton:hover {color:#791e12;text-decoration:underline;}
        QPushButton#recent {text-align:left; background:transparent; padding:7px; border:0; border-bottom:1px solid #e4dcd4; border-radius:0;}
        QPushButton#recent:hover {background:#efe5df;}
        QPushButton:focus,QToolButton:focus,QLineEdit:focus,QPlainTextEdit:focus,QTextEdit:focus {border:1px solid #b93d22;}
        QLineEdit, QPlainTextEdit, QTextEdit { background:#fffdf9; selection-background-color:#ffddcc;selection-color:#452339; }
        QComboBox {padding-right:16px;}
        QMenu, QComboBox QAbstractItemView {background:#fffefa; color:#302536; border:1px solid #dacfc8; padding:4px;}
        QMenu::item {padding:7px 22px 7px 12px;}
        QMenu::item:selected {background:#fbe2d8;}
        QTableView, QListWidget, QPlainTextEdit, QTextEdit { border:1px solid #ded5ce; border-radius:5px;gridline-color:#eadfd6; }
        QTableView::item:selected {background:#ffdfcb;color:#302336;}
        QHeaderView::section {background:#ece6df; border:none; padding:6px; color:#574858; font-weight:600;}
        QTabBar::tab { background:transparent; padding:7px 12px; color:#726475; border-bottom:2px solid transparent; }
        QTabBar::tab:selected {border-bottom:2px solid #b73b20; color:#9c321c;}
        QTabWidget::pane {border:0;}
        QSplitter::handle, QMainWindow::separator { background:#e4dbd3; height:4px; width:4px; }
        QSplitter::handle:hover, QMainWindow::separator:hover {background:#c96a4c;}
        QStatusBar {background:#f1ece5; border-top:1px solid #ded5ce; color:#716275; padding:2px 9px;}
        QStatusBar::item {border:0px;}
        QScrollBar { background:#f2ece6; border:none; }
        QScrollBar:vertical {width:11px;} QScrollBar:horizontal {height:11px;}
        QScrollBar::handle {background:#b6a7af; border-radius:4px; min-height:24px; min-width:24px;}
        QScrollBar::add-line, QScrollBar::sub-line {height:0; width:0;}
        QScrollBar::add-page,QScrollBar::sub-page {background:transparent;}
        QToolTip {color:#fffdfa; background:#46304d; padding:5px; border:none;}
        QProgressBar {background:#eadfd7; border:none; border-radius:4px;height:9px;}
        QProgressBar::chunk {background:#c34222;border-radius:4px;}
    )CSS");
}

DeviceArt::DeviceArt(QWidget *parent):QWidget(parent) {
    setMinimumSize(204,146);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
}

void DeviceArt::paintEvent(QPaintEvent *) {
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    const double scale=qMin(width()/252.,height()/245.);
    p.translate(width()/2.-126*scale,height()/2.-122*scale); p.scale(scale,scale);
    p.setPen(Qt::NoPen);
    for(int x=6;x<250;x+=14) for(int y=10;y<240;y+=14) {
        p.setBrush(QColor("#795580")); p.drawEllipse(QPointF(x,y),.8,.8);
    }
    p.setBrush(QColor("#53365f")); p.drawEllipse(QPointF(126,125),96,96);
    p.save(); p.translate(126,125); p.rotate(-27);
    p.setPen(QPen(QColor("#d79c94"),1.1));p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(0,0),130,58);
    p.setPen(Qt::NoPen);p.setBrush(QColor("#ffac82"));p.drawEllipse(QPointF(127,12),4,4);
    p.restore();
    p.save();
    p.translate(120,126);p.rotate(14);
    p.setPen(QPen(QColor("#2b1735"),2));
    p.setBrush(QColor("#271633"));p.drawRoundedRect(QRectF(-50,-93,110,194),17,17);
    p.setBrush(QColor("#f19a79"));p.drawRoundedRect(QRectF(-54,-96,110,194),17,17);
    p.setBrush(QColor("#fff1da"));p.drawRoundedRect(QRectF(-57,-98,110,194),17,17);
    p.setBrush(QColor("#b69bcc"));p.drawRoundedRect(QRectF(-50,-91,96,180),11,11);
    p.setPen(Qt::NoPen);p.setBrush(QColor("#392044"));p.drawRoundedRect(QRectF(-18,-87,32,6),3,3);
    p.setBrush(QColor("#fff0dc")); p.drawRoundedRect(QRectF(-21,80,40,3),2,2);
    p.setBrush(QColor("#6b457b"));p.drawRoundedRect(QRectF(-37,31,71,6),3,3);
    p.setBrush(QColor("#ead6ee"));p.drawRoundedRect(QRectF(-37,44,47,5),2,2);
    p.setBrush(QColor("#6b457b"));p.drawRoundedRect(QRectF(-37,60,71,10),4,4);
    p.setBrush(QColor("#ffdeb8"));p.drawRoundedRect(QRectF(-37,60,52,10),4,4);
    p.restore();
    auto face=[&p](QPolygonF poly, QColor color){
        p.setPen(QPen(QColor("#301b36"),2.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(color);p.drawPolygon(poly);
    };
    face({{61,88},{112,62},{165,88},{113,114}},"#ffdfb4");
    face({{61,88},{113,114},{113,168},{61,141}},"#ff925f");
    face({{113,114},{165,88},{165,141},{113,168}},"#c64c31");
    p.setPen(Qt::NoPen);p.setBrush(QColor("#663658"));
    p.drawPolygon(QPolygonF{{79,98},{130,72},{142,77},{91,104},{91,121},{79,115}});
    p.setBrush(QColor("#fff0cb"));p.drawPolygon(QPolygonF{{129,120},{149,120},{129,141}});
    p.setPen(QPen(QColor("#ffd8ae"),2.8,Qt::SolidLine,Qt::RoundCap));
    for(auto pt:{QPointF(43,48),QPointF(210,176),QPointF(192,24)}) {
        p.drawLine(pt-QPointF(0,6),pt+QPointF(0,6));p.drawLine(pt-QPointF(6,0),pt+QPointF(6,0));
    }
}

Plot::Plot(QWidget *parent):QWidget(parent) {
    setMinimumSize(200,62); setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
}
void Plot::updateData(const QVariantList &samples) { data=samples.mid(qMax(0, int(samples.size())-60)); update(); }
void Plot::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    auto area=QRectF(rect()).adjusted(3,5,-3,-5);
    p.setPen(QPen(QColor(property("plum").toBool()?"#775c81":"#d6ccc5"),1,Qt::DashLine));
    for (int i=0;i<4;i++) p.drawLine(QPointF(0,area.top()+i*area.height()/3),QPointF(width(),area.top()+i*area.height()/3));
    bool hasValue=false;
    for (const QString &field : {QString("ram"),QString("cpu")}) {
        double top=field=="ram"?32:10;
        for(const auto &v:data) top=qMax(top,v.toMap().value(field).toDouble());
        const QColor c(property("plum").toBool()?(field=="ram"?"#d3b4ff":"#ff9b68"):(field=="ram"?"#75498e":"#bb4025"));
        p.setPen(QPen(c,2,Qt::SolidLine,Qt::RoundCap));
        QPointF prev;
        for (int i=0;i<data.size();i++) {
            double value=data.at(i).toMap().value(field,-1).toDouble();
            if(value<0) { prev={}; continue; }
            hasValue=true;
            QPointF pt(area.left()+area.width()*i/qMax(1,int(data.size())-1),area.bottom()-area.height()*value/top);
            if(!prev.isNull()) p.drawLine(prev,pt);
            p.drawPoint(pt); prev=pt;
        }
    }
    if(!hasValue) {p.setPen(QColor(property("plum").toBool()?"#dbc9dd":"#7d6b7b"));p.drawText(rect(),Qt::AlignCenter,"Нет измерений");}
}
}
