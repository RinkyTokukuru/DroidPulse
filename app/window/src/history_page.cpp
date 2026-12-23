#include "window/inc/history_page.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/table_rows.hpp"
#include "core/inc/formatting.hpp"
#include "ui_history.h"

#include <QEvent>

HistoryPage::HistoryPage(QWidget *parent)
    : QWidget(parent),ui(std::make_unique<Ui::HistoryPage>())
{
    ui->setupUi(this);
    UiLab::setupTable(ui->sessions,ui->emptyHint);
    UiLab::setButtonIcon(ui->view,"history");
    UiLab::setButtonIcon(ui->save,"save");
    ui->sessions->setColumnWidth(0,200);
    ui->sessions->setColumnWidth(1,90);
    ui->sessions->setColumnWidth(2,175);
    ui->sessions->setColumnWidth(3,175);
    connect(ui->sessions,&QTableWidget::itemSelectionChanged,this,[this] {
        const bool available=!UiLab::selectedRecord(ui->sessions).value("id").toString().isEmpty();
        ui->view->setEnabled(available);
        ui->save->setEnabled(available);
    });
    connect(ui->view,&QPushButton::clicked,this,&HistoryPage::reviewSelected);
    connect(ui->sessions,&QTableWidget::cellDoubleClicked,this,&HistoryPage::reviewSelected);
    connect(ui->save,&QPushButton::clicked,this,[this] {
        const auto id=UiLab::selectedRecord(ui->sessions).value("id").toString();
        if (!id.isEmpty()) emit exportRequested(id);
    });
}

HistoryPage::~HistoryPage() = default;

void HistoryPage::reviewSelected()
{
    const auto id=UiLab::selectedRecord(ui->sessions).value("id").toString();
    if (!id.isEmpty()) emit reviewRequested(id);
}

QString HistoryPage::duration(const QVariantMap &row) const
{
    const auto end=row.value("end").toLongLong();
    if (!end)
        return !activeId.isEmpty() && row.value("id").toString()==activeId ? tr("Идёт запись") : tr("Прерван");
    const auto seconds=qMax(0LL,(end-row.value("start").toLongLong())/1000);
    return tr("%1 мин %2 с").arg(seconds/60).arg(seconds%60);
}

void HistoryPage::setItems(const QVariantList &items,const QString &activeSession)
{
    activeId=activeSession;
    ui->emptyHint->setVisible(items.isEmpty());
    UiLab::setTableRows(ui->sessions,items,"id",[this](const QVariantMap &row) {
        const auto version=row.value("version").toString();
        return QStringList{row.value("label").toString(),version.isEmpty() ? QStringLiteral("—") : version,
                           row.value("device").toString(),Lab::clockText(row.value("start").toLongLong()),duration(row)};
    });
}

void HistoryPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    ui->retranslateUi(this);
    for (int i=0;i<ui->sessions->rowCount();++i) {
        const auto row=ui->sessions->item(i,0)->data(Qt::UserRole).toMap();
        for (const int col:{3,4}) {
            const auto text=col==3 ? Lab::clockText(row.value("start").toLongLong()) : duration(row);
            ui->sessions->item(i,col)->setText(text);
        }
    }
}
