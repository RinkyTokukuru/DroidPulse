/** @file
 * @ingroup window
 * @brief Заполнение таблиц с сохранением выбора при обновлении данных.
 */
#pragma once

#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVariantMap>

namespace UiLab {
/** Выравнивает заголовки по тексту ячеек и помещает сообщение о пустой таблице в центр области строк. */
inline void setupTable(QTableWidget *table,QLabel *emptyHint)
{
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    emptyHint->setAttribute(Qt::WA_TransparentForMouseEvents);
    emptyHint->setParent(table->viewport());
    auto *layout=new QVBoxLayout(table->viewport());
    layout->addWidget(emptyHint);
    emptyHint->show();
}

/** Возвращает исходные данные выделенной строки или пустую карту после снятия выделения. */
inline QVariantMap selectedRecord(const QTableWidget *table)
{
    const auto rows=table->selectionModel()->selectedRows();
    return rows.isEmpty() ? QVariantMap{} : rows.constFirst().data(Qt::UserRole).toMap();
}

/** Заполняет строки и восстанавливает выделение по ключу, даже если изменился порядок записей. */
template<typename Format>
void setTableRows(QTableWidget *table,const QVariantList &records,const QString &key,Format format)
{
    const auto selected=selectedRecord(table).value(key).toString();
    table->setRowCount(0);
    table->setRowCount(records.size());
    int current=0;
    for (int i=0;i<records.size();++i) {
        const auto row=records.at(i).toMap();
        if (!selected.isEmpty() && row.value(key).toString()==selected) current=i;
        const auto cells=format(row);
        for (int j=0;j<cells.size();++j) {
            auto *item=new QTableWidgetItem(cells.at(j));
            if (j==0) item->setData(Qt::UserRole,row);
            table->setItem(i,j,item);
        }
    }
    if (!records.isEmpty()) table->selectRow(current);
}
} // namespace UiLab
