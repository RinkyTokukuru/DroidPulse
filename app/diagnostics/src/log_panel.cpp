#include "diagnostics/inc/log_panel.hpp"

#include "core/inc/redaction.hpp"
#include "diagnostics/inc/analyzer.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "diagnostics/inc/log_delegate.hpp"
#include "diagnostics/inc/log_filter.hpp"
#include "diagnostics/inc/log_level_picker.hpp"
#include "diagnostics/inc/log_model.hpp"
#include "ui_logpanel.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSaveFile>
#include <QScreen>
#include <QShortcut>
#include <QSplitter>
#include <QTabBar>
#include <QTableView>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <algorithm>

using namespace Diagnostics;

namespace {

enum class Glyph { Search, Follow, Pause, Resume, Copy, Save, Close };

QIcon glyph(Glyph symbol)
{
    QPixmap pixmap(36,36);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = QApplication::palette().color(QPalette::Base).lightness() < 128;
    p.setPen(QPen(QColor(dark ? "#e5cceb" : "#472d54"), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (symbol) {
    case Glyph::Search:
        p.drawEllipse(QRectF(2.5,2.5,10,10)); p.drawLine(11,11,16,16);
        break;
    case Glyph::Follow:
    case Glyph::Save:
        p.drawLine(9,2,9,12); p.drawLine(5,8,9,12); p.drawLine(9,12,13,8);
        p.drawLine(3,15,15,15);
        if (symbol == Glyph::Save) { p.drawLine(3,12,3,15); p.drawLine(15,12,15,15); }
        break;
    case Glyph::Pause:
        p.drawLine(6,4,6,14); p.drawLine(12,4,12,14);
        break;
    case Glyph::Resume:
        p.drawLine(5,3,14,9); p.drawLine(14,9,5,15); p.drawLine(5,15,5,3);
        break;
    case Glyph::Copy:
        p.drawRoundedRect(QRectF(6,6,9,10),1.5,1.5);
        p.drawLine(3,12,3,2); p.drawLine(3,2,11,2);
        break;
    case Glyph::Close:
        p.drawLine(5,5,13,13); p.drawLine(5,13,13,5);
        break;
    }
    p.end();
    return QIcon(pixmap);
}

} // namespace

struct LogPanel::Impl {
    LogPanel *q;
    QPointer<DiagnosticsStream> stream;
    Analyzer analyzer;
    LogModel model;
    LogFilter filter{model};
    Ui::LogPanelForm ui;
    LogLevelPicker *levels = nullptr;
    QAction *searchIcon = nullptr;
    QTimer ticker;
    QList<LogEntry> paused;

    explicit Impl(LogPanel *owner) : q(owner) {}
    QString pauseName;
    void setup();
    void updateTabs();
    void updateLevels();
    void showLevels();
    void updatePauseName();
    void refreshFilter(bool resetView);
    void retranslate();
    void refreshIcons();
    void styleHeading();
    void display(const QList<LogEntry> &batch);
    void publish(const Analyzer::Batch &batch, const QVariantList &records);
    void updateCounter();
    void copy();
    void exportText();
    void inspect();
};

void LogPanel::Impl::setup()
{
    ui.setupUi(q);
    QFile styles(":/styles/logpanel.qss");
    if (styles.open(QIODevice::ReadOnly))
        q->setStyleSheet(QString::fromUtf8(styles.readAll()));

    updateTabs();
    levels = new LogLevelPicker(ui.logSeverity);
    levels->setObjectName("logLevels");
    levels->setWindowFlags(Qt::Popup);
    levels->setAttribute(Qt::WA_StyledBackground);
    levels->setContentsMargins(15, 13, 15, 13);
    updateLevels();

    searchIcon = ui.logSearch->addAction(QIcon(), QLineEdit::LeadingPosition);
    refreshIcons();
    ui.logPid->setValidator(new QRegularExpressionValidator(QRegularExpression("\\d{0,10}"), ui.logPid));

    ui.logTable->setModel(&filter);
    ui.logTable->setItemDelegateForColumn(1, new LogDelegate(ui.logTable));
    ui.logTable->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    ui.logTable->verticalHeader()->setDefaultSectionSize(std::max(26, ui.logTable->fontMetrics().height() + 8));
    ui.logTable->setColumnWidth(0, ui.logTable->fontMetrics().horizontalAdvance("00:00:00.000") + 16);
    ui.logTable->setColumnWidth(1, 56);
    ui.logTable->setColumnWidth(2, 56);
    ui.logTable->setColumnWidth(3, 122);
    ui.logSplitter->setStretchFactor(0, 3);
    ui.logSplitter->setStretchFactor(1, 1);
    ui.logSplitter->setSizes({400,125});
    QObject::connect(ui.logClose, &QToolButton::clicked, ui.detailPane, &QWidget::hide);

    auto refresh = [this] { refreshFilter(true); };
    QObject::connect(ui.logTabs, &QTabBar::currentChanged, q, refresh);
    QObject::connect(ui.logAppOnly, &QCheckBox::toggled, q, refresh);
    QObject::connect(ui.logSeverity, &QPushButton::clicked, q, [this]{ showLevels(); });
    QObject::connect(levels, &LogLevelPicker::labelsChanged, q, [this]{ updateLevels(); });
    QObject::connect(levels, &LogLevelPicker::levelsChanged, q, [this, refresh]{
        updateLevels();
        refresh();
    });
    QObject::connect(ui.logPid, &QLineEdit::textChanged, q, refresh);
    QObject::connect(ui.logSearch, &QLineEdit::textChanged, q, refresh);
    QObject::connect(ui.logGroup, &QPushButton::toggled, q, [this, refresh](bool on) {
        model.setGrouped(on);
        refresh();
    });
    QObject::connect(ui.logFollow, &QPushButton::toggled, q, [this](bool on) {
        if (on) ui.logTable->scrollToBottom();
    });
    pauseName = ui.logPause->accessibleName();
    QObject::connect(ui.logPause, &QPushButton::toggled, q, [this](bool on) {
        ui.logPause->setIcon(glyph(on ? Glyph::Resume : Glyph::Pause));
        updatePauseName();
        if (!on) {
            model.append(paused);
            paused.clear();
            if (ui.logFollow->isChecked()) ui.logTable->scrollToBottom();
        }
        updateCounter();
    });
    QObject::connect(ui.logCopy, &QPushButton::clicked, q, [this]{ copy(); });
    QObject::connect(ui.logSave, &QPushButton::clicked, q, [this]{ exportText(); });
    auto *shortcut = new QShortcut(QKeySequence::Copy, ui.logTable);
    shortcut->setContext(Qt::WidgetShortcut);
    QObject::connect(shortcut, &QShortcut::activated, q, [this]{ copy(); });
    QObject::connect(ui.logTable, &QTableView::clicked, q, [this]{ inspect(); });
    QObject::connect(ui.logTable, &QTableView::activated, q, [this]{ inspect(); });
    QObject::connect(ui.logTable->selectionModel(), &QItemSelectionModel::currentRowChanged, q, [this] {
        if (ui.logDetails->isVisible()) inspect();
    });
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), q);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(escape, &QShortcut::activated, q, [this]{
        if (levels->isVisible()) levels->hide();
        else ui.detailPane->hide();
    });
    QObject::connect(ui.logTable, &QTableView::customContextMenuRequested, q, [this](const QPoint &pos) {
        const auto i = ui.logTable->indexAt(pos);
        if (!i.isValid()) return;
        if (!ui.logTable->selectionModel()->isSelected(i)) ui.logTable->setCurrentIndex(i);
        const QString block = Analyzer::stack(model.entries(), filter.mapToSource(i).row());
        QMenu menu(ui.logTable);
        menu.addAction(LogPanel::tr("Копировать строки"), q, [this]{ copy(); });
        menu.addAction(LogPanel::tr("Копировать стек"), q, [block]{ QApplication::clipboard()->setText(block); });
        menu.addAction(LogPanel::tr("Скрыть подробности  (Esc)"), ui.detailPane, &QWidget::hide);
        menu.exec(ui.logTable->viewport()->mapToGlobal(pos));
    });
    QObject::connect(&ticker, &QTimer::timeout, q, [this] {
        if (!analyzer.waitingForProcess()) q->flush();
    });
    ticker.start(120);
    refresh();
}

void LogPanel::Impl::updateTabs()
{
    int index = 0;
    for (const auto &name : {LogPanel::tr("Приложение"), LogPanel::tr("Система"),
                             LogPanel::tr("Ошибки"), LogPanel::tr("Действия")}) {
        if (index == ui.logTabs->count()) ui.logTabs->addTab(name);
        else ui.logTabs->setTabText(index, name);
        ++index;
    }
}

void LogPanel::Impl::updateLevels()
{
    const auto names = levels->checkedNames();
    QStringList codes;
    for (const auto &name : names) codes.append(name.left(1));
    const auto summary = levels->levels() == Lab::LogLevels::all
        ? LogPanel::tr("Все уровни") : codes.join(" · ");
    ui.logSeverity->setText(summary + "  ▾");
    ui.logSeverity->setAccessibleDescription(names.join(", "));
}

void LogPanel::Impl::showLevels()
{
    const auto *button = ui.logSeverity;
    const auto screen = button->screen()->availableGeometry();
    levels->ensurePolished();
    levels->resize(levels->sizeHint());
    const auto origin = button->mapToGlobal(QPoint());
    const int left = origin.x() + (button->width() - levels->width()) / 2;
    int top = origin.y() + button->height() + 4;
    if (top + levels->height() > screen.bottom() + 1)
        top = origin.y() - levels->height() - 4;
    levels->move(qBound(screen.left(), left, qMax(screen.left(), screen.right() + 1 - levels->width())),
                 qBound(screen.top(), top, qMax(screen.top(), screen.bottom() + 1 - levels->height())));
    levels->show();
    levels->setFocus(Qt::PopupFocusReason);
}

void LogPanel::Impl::updatePauseName()
{
    ui.logPause->setAccessibleName(ui.logPause->isChecked() ? LogPanel::tr("Продолжить показ") : pauseName);
}

void LogPanel::Impl::refreshFilter(bool resetView)
{
    using Category = LogFilter::Category;
    LogFilter::Criteria criteria;
    criteria.category = static_cast<Category>(ui.logTabs->currentIndex());
    ui.logAppOnly->setVisible(criteria.category == Category::Errors);
    criteria.appErrorsOnly = ui.logAppOnly->isChecked();
    criteria.pid = ui.logPid->text();
    criteria.levels = levels->levels();
    criteria.query = ui.logSearch->text().trimmed();
    filter.setCriteria(criteria);
    if (resetView || !ui.logTable->currentIndex().isValid()) ui.detailPane->hide();
    QString emptyText;
    if (criteria.levels != Lab::LogLevels::all || !criteria.query.isEmpty() || !criteria.pid.isEmpty())
        emptyText = LogPanel::tr("Нет записей по заданным условиям");
    else if (criteria.category == Category::Errors)
        emptyText = criteria.appErrorsOnly ? LogPanel::tr("В журнале нет ошибок этого приложения") : LogPanel::tr("В журнале нет ошибок");
    ui.logTable->setEmptyText(emptyText);
    updateCounter();
    if (resetView && ui.logFollow->isChecked()) ui.logTable->scrollToBottom();
}

void LogPanel::Impl::retranslate()
{
    ui.retranslateUi(q);
    pauseName = ui.logPause->accessibleName();
    updatePauseName();
    updateTabs();
    updateLevels();
    emit model.headerDataChanged(Qt::Horizontal, 0, model.columnCount() - 1);
    // Поиск учитывает переведённое название проблемы.
    refreshFilter(false);
    if (!ui.detailPane->isHidden()) inspect();
}

void LogPanel::Impl::updateCounter()
{
    ui.logCounter->setText(paused.isEmpty() ? QString::number(filter.rowCount())
                                            : QString("+%1").arg(paused.size()));
}

void LogPanel::Impl::display(const QList<LogEntry> &batch)
{
    if (ui.logPause->isChecked()) {
        paused.append(batch);
        if (paused.size() > LogModel::capacity) paused.remove(0, paused.size() - LogModel::capacity);
    } else {
        model.append(batch);
        if (ui.logFollow->isChecked()) ui.logTable->scrollToBottom();
    }
    updateCounter();
}

void LogPanel::Impl::copy()
{
    auto selection = ui.logTable->selectionModel()->selectedRows();
    std::sort(selection.begin(), selection.end(), [](const auto &a, const auto &b){ return a.row() < b.row(); });
    QStringList lines;
    for (const auto &i : selection) lines << filter.render(i);
    if (!lines.isEmpty()) QApplication::clipboard()->setText(lines.join('\n'));
}

void LogPanel::Impl::exportText()
{
    if (!filter.rowCount()) {
        QMessageBox::information(q, LogPanel::tr("Экспорт"), LogPanel::tr("Нет строк для экспорта с текущим фильтром."));
        return;
    }
    QStringList lines;
    for (int i = 0; i < filter.rowCount(); ++i)
        lines << filter.render(filter.index(i, 0));
    if (QMessageBox::question(q, LogPanel::tr("Экспорт журнала"),
        LogPanel::tr("Сохранить видимые строки (%1)?\n\nDroidPulse скроет распространённые форматы паролей и токенов. "
                     "Перед отправкой файла проверьте, остались ли в нём личные данные.")
        .arg(lines.size())) != QMessageBox::Yes) return;
    const auto path = QFileDialog::getSaveFileName(q, LogPanel::tr("Сохранить журнал"), "DroidPulse.txt", LogPanel::tr("Текст (*.txt)"));
    if (path.isEmpty()) return;
    QSaveFile file(path);
    const auto bytes = maskSecrets(lines.join('\n')).toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        QMessageBox::warning(q, LogPanel::tr("Ошибка экспорта"), file.errorString());
}

void LogPanel::Impl::inspect()
{
    const int row = filter.mapToSource(ui.logTable->currentIndex()).row();
    if (row < 0) return;
    ui.logDetails->setPlainText(Analyzer::details(model.entries(), row));
    styleHeading();
    ui.detailPane->show();
}

void LogPanel::Impl::styleHeading()
{
    QTextCursor heading(ui.logDetails->document());
    heading.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    QTextCharFormat style;
    style.setFontWeight(QFont::DemiBold);
    const auto tag = ui.logTable->currentIndex().siblingAtColumn(3);
    style.setForeground(tag.data(Qt::ForegroundRole).value<QColor>());
    heading.mergeCharFormat(style);
}

void LogPanel::Impl::refreshIcons()
{
    searchIcon->setIcon(glyph(Glyph::Search));
    ui.logFollow->setIcon(glyph(Glyph::Follow));
    ui.logPause->setIcon(glyph(ui.logPause->isChecked() ? Glyph::Resume : Glyph::Pause));
    ui.logCopy->setIcon(glyph(Glyph::Copy));
    ui.logSave->setIcon(glyph(Glyph::Save));
    ui.logClose->setIcon(glyph(Glyph::Close));
}

void LogPanel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (d->searchIcon && event->type() == QEvent::LanguageChange) d->retranslate();
    if (d->searchIcon && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        d->refreshIcons();
        if (!d->ui.detailPane->isHidden()) d->styleHeading();
        d->ui.logTable->viewport()->update();
    }
}

LogPanel::LogPanel(QWidget *parent) : QWidget(parent), d(std::make_unique<Impl>(this))
{
    d->setup();
}

LogPanel::~LogPanel() = default;

void LogPanel::bindStream(DiagnosticsStream *stream)
{
    if (d->stream == stream) return;
    flush();
    if (d->stream) disconnect(d->stream, nullptr, this, nullptr);
    d->stream = stream;
    if (!stream) {
        d->ticker.start(120);
        return;
    }
    d->ticker.stop();
    connect(stream, &DiagnosticsStream::batchReady, this,
            [this](const Analyzer::Batch &batch, const QVariantList &records) {
                d->publish(batch, records);
            });
    connect(stream, &QObject::destroyed, this, [this] { d->ticker.start(120); });
}

void LogPanel::setInitialLogLevels(int mask)
{
    d->levels->setLevels(mask);
}

void LogPanel::reset(const QString &packageName)
{
    flush();
    if (!d->stream) d->analyzer.reset(packageName);
    d->paused.clear();
    d->model.clear();
    d->ui.logPause->setEnabled(true);
    d->ui.logPause->setChecked(false);
    d->ui.logSearch->clear();
    d->ui.logPid->clear();
    d->levels->setLevels(Lab::LogLevels::all);
    d->ui.logTabs->setCurrentIndex(0);
    d->ui.logAppOnly->setChecked(true);
    d->ui.detailPane->hide();
    d->updateCounter();
}

void LogPanel::setPids(const QStringList &pids)
{
    if (!d->stream) d->analyzer.setPids(pids);
}

void LogPanel::appendLine(const QString &raw)
{
    if (d->stream) return;
    for (const auto &part : QStringView(raw).tokenize(u'\n', Qt::SkipEmptyParts)) {
        auto line = part;
        if (line.endsWith(u'\r')) line.chop(1);
        if (line.isEmpty()) continue;
        if (d->analyzer.appendLine(line.toString())) flush();
    }
}

void LogPanel::addEvent(const QString &text, bool error)
{
    if (d->stream) return d->stream->addEvent(text, error);
    if (d->analyzer.addEvent(text, error)) flush();
}

void LogPanel::flush()
{
    if (d->stream) return d->stream->flush();
    const auto batch = d->analyzer.takeBatch();
    if (batch.entries.isEmpty()) return;
    QVariantList records;
    records.reserve(batch.entries.size());
    for (const auto &entry : batch.entries) records.append(entry.toMap());
    d->publish(batch, records);
}

void LogPanel::Impl::publish(const Analyzer::Batch &batch, const QVariantList &records)
{
    display(batch.entries);
    emit q->recordsReady(records);
    for (const auto &alert : batch.alerts()) emit q->issueFound(alert);
}

void LogPanel::loadHistory(const QVariantList &logs)
{
    reset({});
    QList<LogEntry> rows;
    rows.reserve(std::min(LogModel::capacity, int(logs.size())));
    for (int i = std::max(0, int(logs.size()) - LogModel::capacity); i < logs.size(); ++i)
        rows.append(LogEntry::fromMap(logs.at(i).toMap()));
    d->display(rows);
    d->ui.logPause->setEnabled(false);
    if (!d->filter.rowCount()) d->ui.logTabs->setCurrentIndex(1);
}
