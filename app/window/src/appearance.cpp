#include "window/inc/appearance.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"

#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QAbstractButton>
#include <QSettings>
#include <QStyle>
#include <QSvgRenderer>

namespace UiLab {
void updateReadOnlyText(QPlainTextEdit *box,const QString &text) {
    if (box->toPlainText()==text) return;
    const auto scroll=box->verticalScrollBar()->value();
    const auto horizontal=box->horizontalScrollBar()->value();
    const auto caret=box->textCursor();
    const auto anchor=box->document()->findBlock(caret.anchor());
    const int first=anchor.blockNumber(), offset=caret.anchor()-anchor.position();
    const int last=caret.blockNumber(), column=caret.positionInBlock();
    box->setPlainText(text);
    auto position=[box](int row,int col) {
        const auto line=box->document()->findBlockByNumber(qMin(row,box->blockCount()-1));
        return line.position()+qMin(col,line.length()-1);
    };
    auto cursor=box->textCursor();
    cursor.setPosition(position(first,offset));
    cursor.setPosition(position(last,column),QTextCursor::KeepAnchor);
    box->setTextCursor(cursor);
    box->verticalScrollBar()->setValue(scroll);
    box->horizontalScrollBar()->setValue(horizontal);
}

static QIcon render(const QString &path, const QColor &tint = {}) {
    QSvgRenderer svg(path);
    if (!svg.isValid()) {
        qWarning() << "Invalid icon resource" << path;
        return {};
    }
    QIcon result;
    for (int n : {16,20,24,32,48,64,96,128}) {
        QPixmap px(n,n);
        px.fill(Qt::transparent);
        QPainter p(&px);
        svg.render(&p);
        if (tint.isValid()) {
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(px.rect(), tint);
        }
        p.end();
        result.addPixmap(px);
    }
    return result;
}

QIcon brand() {
    return render(QStringLiteral(":/icons/logo.svg"));
}

QIcon icon(const QString &key, const QString &color) {
    return render(QStringLiteral(":/icons/%1.svg").arg(key), QColor(color));
}

Theme currentTheme() {
    return QApplication::palette().color(QPalette::Window).lightness() < 128 ? Theme::Dark : Theme::Light;
}

static QPalette themePalette(Theme theme) {
    const bool dark = theme == Theme::Dark;
    QPalette p = QApplication::style()->standardPalette();
    p.setColor(QPalette::Window,QColor(dark ? "#19161e" : "#f8f5ef"));
    p.setColor(QPalette::Base,QColor(dark ? "#211d27" : "#fffdf9"));
    p.setColor(QPalette::AlternateBase,QColor(dark ? "#2a2430" : "#f8f4ef"));
    p.setColor(QPalette::Button,QColor(dark ? "#302937" : "#fffdf9"));
    p.setColor(QPalette::Highlight,QColor(dark ? "#653e40" : "#ffddcc"));
    p.setColor(QPalette::HighlightedText,QColor(dark ? "#fff7ef" : "#44232a"));
    for (auto role : { QPalette::Text, QPalette::WindowText, QPalette::ButtonText }) {
        p.setColor(role,QColor(dark ? "#f5eef7" : "#302536"));
        p.setColor(QPalette::Disabled,role,QColor(dark ? "#a99eaf" : "#837b80"));
    }
    p.setColor(QPalette::PlaceholderText,QColor(dark ? "#b3a5bb" : "#786d79"));
    p.setColor(QPalette::Link,QColor(dark ? "#ffac89" : "#9c3316"));
    p.setColor(QPalette::LinkVisited,QColor(dark ? "#dcbbff" : "#673e73"));
    p.setColor(QPalette::Accent,QColor(dark ? "#ff9976" : "#b93d22"));
    if (dark) {
        p.setColor(QPalette::Light,QColor("#53475c"));
        p.setColor(QPalette::Midlight,QColor("#453b4c"));
        p.setColor(QPalette::Mid,QColor("#3a3042"));
        p.setColor(QPalette::Dark,QColor("#18131d"));
        p.setColor(QPalette::Shadow,QColor("#0d0a11"));
    }
    return p;
}

static QString styleSheet(const QString &resource) {
    QFile file(resource);
    if (file.open(QIODevice::ReadOnly)) return QString::fromUtf8(file.readAll());
    qWarning() << "Cannot load application theme:" << resource << file.errorString();
    return {};
}

static void refreshButtonIcon(QAbstractButton *button) {
    const auto symbol=button->property("themeIcon").toString();
    if (symbol.isEmpty()) return;
    const bool primary=button->property("styleRole").toString()=="primary";
    if (button->property("railButton").toBool()) {
        button->setIcon(icon(symbol,primary ? "#3b2338" : "#ffefe2"));
        return;
    }
    const bool dark = currentTheme() == Theme::Dark;
    button->setIcon(icon(symbol,primary ? (dark ? "#351b1c" : "#ffffff") : (dark ? "#e5cceb" : "#57395b")));
}

void setPackageIcon(QLabel *label,int size) {
    label->setProperty("packageIconSize",size);
    if (size>0)
        label->setPixmap(icon("package",currentTheme() == Theme::Dark ? "#ff9f79" : "#ad4025").pixmap(size,size));
}

static void applyPalette(QApplication &app,Theme theme) {
    auto rules = styleSheet(":/styles/theme.qss");
    if (theme == Theme::Dark) rules += '\n' + styleSheet(":/styles/dark.qss");
    app.setPalette(themePalette(theme));
    app.setStyleSheet(rules);

    // Уже растеризованные SVG не перекрашиваются вместе с палитрой Qt.
    for (auto *widget : QApplication::allWidgets()) {
        if (auto *button=qobject_cast<QAbstractButton *>(widget)) {
            refreshButtonIcon(button);
        } else if (auto *label=qobject_cast<QLabel *>(widget)) {
            const int size=label->property("packageIconSize").toInt();
            if (size>0) setPackageIcon(label,size);
        }
    }
}

void applyTheme(QApplication &app) {
    app.setStyle("Fusion");
    app.setFont(QFont("Segoe UI",10));
    QSettings settings(Lab::settingsPath(),QSettings::IniFormat);
    applyPalette(app,settings.value(Lab::SettingsKeys::theme).toString()=="dark" ? Theme::Dark : Theme::Light);
}

bool setTheme(Theme theme) {
    if (currentTheme()!=theme) applyPalette(*qApp,theme);
    QSettings settings(Lab::settingsPath(),QSettings::IniFormat);
    settings.setValue(Lab::SettingsKeys::theme,theme==Theme::Dark ? "dark" : "light");
    settings.sync();
    return settings.status()==QSettings::NoError;
}

QLabel *label(const QString &text,const QString &role) {
    auto *w=new QLabel(text);
    setRole(w,role);
    w->setTextFormat(Qt::PlainText);
    return w;
}
static void repolish(QWidget *widget) {
    if (!widget->testAttribute(Qt::WA_WState_Polished)) return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}
void setTone(QLabel *label,const QString &tone) {
    if (label->property("tone").toString()==tone) return;
    label->setProperty("tone",tone);
    repolish(label);
}
void setRole(QWidget *widget,const QString &role) {
    if (widget->property("styleRole").toString()==role) return;
    widget->setProperty("styleRole",role);
    repolish(widget);
    if (auto *button=qobject_cast<QAbstractButton *>(widget)) refreshButtonIcon(button);
}
void setButtonIcon(QAbstractButton *b,const QString &symbol,bool primary) {
    if (primary) setRole(b,"primary");
    b->setProperty("themeIcon",symbol);
    refreshButtonIcon(b);
}
}
