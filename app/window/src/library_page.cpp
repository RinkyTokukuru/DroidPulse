#include "window/inc/library_page.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/table_rows.hpp"
#include "ui_library.h"

#include <QContextMenuEvent>
#include <QDir>
#include <QMenu>

LibraryPage::LibraryPage(QWidget *parent)
    : QWidget(parent),ui(std::make_unique<Ui::LibraryPage>())
{
    ui->setupUi(this);
    UiLab::setupTable(ui->library,ui->emptyHint);
    UiLab::setButtonIcon(ui->view,"open");
    ui->library->setColumnWidth(0,200);
    ui->library->setColumnWidth(1,90);
    ui->library->setColumnWidth(2,175);
    ui->library->installEventFilter(this);
    ui->library->viewport()->installEventFilter(this);
    connect(ui->library,&QTableWidget::itemSelectionChanged,this,[this] {
        ui->view->setEnabled(!UiLab::selectedRecord(ui->library).value("path").toString().isEmpty());
    });
    connect(ui->view,&QPushButton::clicked,this,&LibraryPage::openSelected);
    connect(ui->library,&QTableWidget::cellDoubleClicked,this,&LibraryPage::openSelected);
}

LibraryPage::~LibraryPage() = default;

bool LibraryPage::eventFilter(QObject *watched,QEvent *event)
{
    if (event->type()!=QEvent::ContextMenu) return QWidget::eventFilter(watched,event);

    auto *table=ui->library;
    auto *view=table->viewport();
    const auto *context=static_cast<QContextMenuEvent *>(event);
    const bool keyboard=context->reason()==QContextMenuEvent::Keyboard;
    const auto pos=watched==view ? context->pos() : view->mapFrom(table,context->pos());
    const auto index=keyboard ? table->currentIndex() : table->indexAt(pos);
    if (!index.isValid()) return true;
    if (keyboard) {
        if (!table->selectionModel()->isSelected(index)) return true;
        table->scrollTo(index);
    } else {
        table->setCurrentCell(index.row(),index.column(),QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    }

    // Пока меню открыто, фоновое обновление может изменить строки и выделение.
    const auto path=UiLab::selectedRecord(table).value("path").toString();
    if (path.isEmpty()) return true;
    auto *menu=new QMenu(table);
    connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
    menu->addAction(tr("Открыть APK"),this,[this,path]{emit apkRequested(path);});
    menu->addAction(tr("Показать в Проводнике"),this,[this,path]{emit revealRequested(path);});
    menu->addAction(tr("Удалить из библиотеки"),this,[this,path]{emit removeRequested(path);});
    menu->popup(view->mapToGlobal(keyboard ? table->visualRect(index).center() : pos));
    return true;
}

void LibraryPage::openSelected()
{
    const auto path=UiLab::selectedRecord(ui->library).value("path").toString();
    if (!path.isEmpty()) emit apkRequested(path);
}

void LibraryPage::setItems(const QVariantList &items)
{
    ui->emptyHint->setVisible(items.isEmpty());
    UiLab::setTableRows(ui->library,items,"path",[](const QVariantMap &row) {
        return QStringList{row.value("label").toString(),row.value("version").toString(),
                           row.value("package").toString(),QDir::toNativeSeparators(row.value("path").toString())};
    });
}

void LibraryPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type()==QEvent::LanguageChange) ui->retranslateUi(this);
}
