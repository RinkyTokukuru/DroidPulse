#include "window/inc/device_art.hpp"

#include <QPainter>

namespace UiLab {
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
}
