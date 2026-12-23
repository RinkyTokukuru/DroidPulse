#include "window/inc/metrics_plot.hpp"

#include <QCoreApplication>
#include <QPainter>

namespace UiLab {
Plot::Plot(QWidget *parent):QWidget(parent) {
    setMinimumSize(200,62); setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
}
void Plot::updateData(const QVariantList &samples) { data=samples.mid(qMax(0, int(samples.size())-60)); update(); }
void Plot::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    auto area=QRectF(rect()).adjusted(3,5,-3,-5);
    const bool dark = property("plum").toBool() || palette().color(QPalette::Window).lightness() < 128;
    p.setPen(QPen(QColor(dark?"#775c81":"#d6ccc5"),1,Qt::DashLine));
    for (int i=0;i<4;i++) p.drawLine(QPointF(0,area.top()+i*area.height()/3),QPointF(width(),area.top()+i*area.height()/3));
    bool hasValue=false;
    for (const QString &field : {QString("ram"),QString("cpu")}) {
        double top=field=="ram"?32:10;
        for(const auto &v:data) top=qMax(top,v.toMap().value(field).toDouble());
        const QColor c(dark?(field=="ram"?"#d3b4ff":"#ff9b68"):(field=="ram"?"#75498e":"#bb4025"));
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
    if(!hasValue) {p.setPen(QColor(dark?"#dbc9dd":"#7d6b7b"));p.drawText(rect(),Qt::AlignCenter,QCoreApplication::translate("MetricsPlot", "Нет измерений"));}
}
}
