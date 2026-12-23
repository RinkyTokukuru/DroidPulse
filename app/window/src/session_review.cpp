#include "window/inc/session_review.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/screenshot_dialog.hpp"
#include "core/inc/formatting.hpp"
#include "core/inc/localization.hpp"
#include "diagnostics/inc/log_model.hpp"
#include "history/inc/mark_context.hpp"
#include "history/inc/session_environment.hpp"
#include "ui_sessionreview.h"

#include <QEvent>
#include <QMouseEvent>

using namespace UiLab;

SessionReview::SessionReview(const QString &id,const QVariantList &logs,const QVariantList &values,
                             const QVariantList &marks,QWidget *parent,const QVariantMap &environment,bool truncated)
    : QDialog(parent),form(std::make_unique<Ui::SessionReview>()),shortId(id.left(8)),
      entries(logs),bookmarks(marks),snapshot(History::sessionEnvironment(environment)),contextLimited(truncated) {
    setAttribute(Qt::WA_DeleteOnClose);
    auto &ui=*form;
    ui.setupUi(this);
    if (parent) resize(size().boundedTo(parent->size()));
    setButtonIcon(ui.save,"save");
    connect(ui.save,&QPushButton::clicked,this,[this,id]{emit exportRequested(id);});
    if (snapshot.isEmpty()) {
        ui.tabs->removeTab(ui.tabs->indexOf(ui.environmentPage));
    } else {
        const bool canRestore=History::canRestoreEnvironment(snapshot);
        ui.restoreEnvironment->setVisible(canRestore);
        if (canRestore) {
            setButtonIcon(ui.restoreEnvironment,"refresh");
            connect(ui.restoreEnvironment,&QPushButton::clicked,this,[this]{
                emit restoreEnvironmentRequested(snapshot);
            });
        }
    }
    ui.logs->loadHistory(logs);
    setRole(ui.limitHint,"caption");
    ui.limitHint->setVisible(logs.size()>Diagnostics::LogModel::capacity);
    ui.chart->updateData(values);
    auto *grid=ui.metrics;
    const auto alignment=[](int c){
        const auto side=(c==1 || c==2) ? Qt::AlignRight : Qt::AlignLeft;
        return side|Qt::AlignVCenter;
    };
    for (int c=0;c<grid->columnCount();++c) grid->horizontalHeaderItem(c)->setTextAlignment(alignment(c));
    grid->setRowCount(values.size());
    grid->setColumnWidth(0,175);
    int r=0;
    for(const auto &value:values) {
        auto m=value.toMap(); int c=0;
        for(const auto &field:QStringList{Lab::clockText(m.value("ts").toLongLong()),m.value("cpu","—").toString(),
             m.value("ram","—").toString(),m.value("pids").toStringList().join(", "),m.value("activity").toString()})
        {
            auto *cell=new QTableWidgetItem(field);
            cell->setTextAlignment(alignment(c));
            grid->setItem(r,c++,cell);
        }
        grid->item(r,0)->setData(Qt::UserRole,m.value("ts"));
        ++r;
    }
    showSummary();
    auto *box=ui.marks;
    auto *preview=ui.preview;
    auto *openShot=ui.openShot;
    preview->installEventFilter(this);
    setButtonIcon(openShot,"camera");
    for (const auto &v:marks) {
        auto item=v.toMap();
        box->addItem(Lab::clockText(item.value("ts").toLongLong())+"\n"+item.value("note").toString().simplified().left(28));
    }
    connect(box,&QListWidget::currentRowChanged,this,[this,preview](int row){
        if (row<0) form->context->clear();
        else showContext(row,false);
        const auto file=bookmarks.value(row).toMap().value("screenshot").toString();
        screenshot=file.isEmpty() ? QPixmap() : QPixmap(file,"PNG");
        if (!screenshot.isNull())
            preview->setPixmap(screenshot.scaled(240,420,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        updatePreviewState();
    });
    connect(openShot,&QPushButton::clicked,this,[this]{
        if (!screenshot.isNull()) (new ScreenshotDialog(screenshot,this))->show();
    });
    if(marks.isEmpty()) ui.context->setPlainText(tr("В этом сеансе нет отметок."));
    else box->setCurrentRow(0);
}

SessionReview::~SessionReview() = default;

bool SessionReview::eventFilter(QObject *watched,QEvent *event) {
    if (event->type()==QEvent::MouseButtonDblClick && watched==form->preview && !screenshot.isNull()
        && static_cast<QMouseEvent *>(event)->button()==Qt::LeftButton) {
        form->openShot->click();
        return true;
    }
    return QDialog::eventFilter(watched,event);
}

void SessionReview::updatePreviewState() {
    auto *preview=form->preview;
    form->openShot->setEnabled(!screenshot.isNull());
    if (screenshot.isNull()) {
        preview->setText(tr("Снимок недоступен"));
        preview->unsetCursor();
    } else {
        preview->setCursor(Qt::PointingHandCursor);
    }
}

void SessionReview::showSummary() {
    setWindowTitle(windowTitle()+"   /   "+shortId);
    const QLocale locale(Lab::languageCode());
    const auto count=qMin(entries.size(),qsizetype(Diagnostics::LogModel::capacity));
    form->subtitle->setText(form->subtitle->text().arg(locale.toString(count)).arg(form->metrics->rowCount()).arg(bookmarks.size()));
    form->limitHint->setText(form->limitHint->text().arg(locale.toString(Diagnostics::LogModel::capacity)));
    if (!snapshot.isEmpty()) updateReadOnlyText(form->environmentDetails,History::describeEnvironment(snapshot));
}

void SessionReview::showContext(int row,bool preservePosition) {
    if (row<0 || row>=bookmarks.size()) return;
    const auto mark=bookmarks.at(row).toMap();
    const auto ts=mark.value("ts").toLongLong();
    const auto range=History::MarkContext::range(ts);
    const auto m=mark.value("metrics").toMap();
    QString text=mark.value("note").toString()+"\n\n"+m.value("activity").toString()+
        tr("\nCPU   %1 %     PSS   %2 МиБ\n\nКонтекст за %3 с до отметки и %4 с после\n")
            .arg(m.value("cpu","—").toString(),m.value("ram","—").toString(),
                 QString::number(History::MarkContext::beforeSeconds),QString::number(History::MarkContext::afterSeconds));
    bool found=false;
    for (const auto &v:entries) {
        const auto line=v.toMap();
        const auto time=line.value("ts").toLongLong();
        if (time>=range.from && time<=range.to) {
            const auto delta=time-ts;
            found=true;
            text+=tr("\n%1 с   %2  %3    %4").arg(delta/1000.,0,'f',2).arg(line.value("level").toString(),
                    line.value("tag").toString(),line.value("text").toString());
        }
    }
    if (!found) text+='\n'+tr("В выборке нет записей за этот интервал.");
    if (contextLimited && (!found || entries.first().toMap().value("ts").toLongLong()>=range.from))
        text+='\n'+tr("Ранние строки не вошли в выборку. Экспортируйте сеанс, чтобы проверить весь журнал.");
    if (preservePosition) updateReadOnlyText(form->context,text);
    else form->context->setPlainText(text);
}

void SessionReview::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    form->retranslateUi(this);
    showSummary();
    for (int i=0;i<form->metrics->rowCount();++i) {
        auto *cell=form->metrics->item(i,0);
        cell->setText(Lab::clockText(cell->data(Qt::UserRole).toLongLong()));
    }
    for (int i=0;i<bookmarks.size();++i) {
        const auto mark=bookmarks.at(i).toMap();
        form->marks->item(i)->setText(Lab::clockText(mark.value("ts").toLongLong())+
                                    "\n"+mark.value("note").toString().simplified().left(28));
    }
    if (bookmarks.isEmpty()) form->context->setPlainText(tr("В этом сеансе нет отметок."));
    else {
        showContext(form->marks->currentRow(),true);
        updatePreviewState();
    }
    form->chart->update();
}
