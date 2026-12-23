#include "diagnostics/inc/log_delegate.hpp"
#include "diagnostics/inc/log_entry.hpp"

#include <QApplication>
#include <QPainter>
#include <QStyle>

namespace Diagnostics {

void LogDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    const QString level = opt.text;
    opt.text.clear();
    auto *style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, p, opt.widget);
    struct Badge { const char *label, *ink, *paper; };
    static const Badge badges[] = {
        {"VERB","#665967","#f1ebe6"}, {"DBG","#665967","#f1ebe6"},
        {"INFO","#472d54","#f0e5f1"}, {"WARN","#804403","#ffebc5"},
        {"ERR","#9c2c1f","#ffded0"}, {"FATAL","#fffcf6","#94261e"}
    };
    static const Badge darkBadges[] = {
        {"VERB","#d1c5d6","#3b3441"}, {"DBG","#d1c5d6","#3b3441"},
        {"INFO","#e4cbff","#453552"}, {"WARN","#ffda93","#583d23"},
        {"ERR","#ffaea0","#623136"}, {"FATAL","#32191b","#ff998b"}
    };
    const bool dark = option.palette.color(QPalette::Base).lightness() < 128;
    const auto &badge = (dark ? darkBadges : badges)[severity(level)];
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    auto font = opt.font;
    font.setPixelSize(10);
    font.setWeight(QFont::DemiBold);
    p->setFont(font);
    QRect chip(0,0,44,18);
    chip.moveCenter(opt.rect.center());
    p->setClipRect(opt.rect);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(badge.paper));
    p->drawRoundedRect(chip, 4, 4);
    p->setPen(QColor(badge.ink));
    p->drawText(chip, Qt::AlignCenter, QString::fromLatin1(badge.label));
    p->restore();
}

} // namespace Diagnostics
