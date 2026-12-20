#include "diagnostics.h"
#include "history.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSaveFile>
#include <QSet>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTableView>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

namespace {
constexpr int capacity = 20000;
constexpr int batchSize = 512;

struct Diagnosis {
    const char *pattern;
    const char *title;
    const char *advice;
};

const Diagnosis *diagnose(const QString &text)
{
    static const Diagnosis rules[] = {
        {"NullPointerException", "Обращение к пустой ссылке",
         "Проверьте, какие данные или объекты ещё не были получены в момент вызова. Найдите первый кадр приложения в стеке."},
        {"SecurityException", "Отказ в доступе",
         "Проверьте разрешения приложения и ограничения Android на вызов указанной операции."},
        {"IllegalStateException", "Операция в неподходящем состоянии",
         "Проверьте порядок действий и состояние экрана или объекта до вызова. Найдите первое упоминание вашего кода в стеке."},
        {"OutOfMemoryError", "Не хватило памяти",
         "Сопоставьте ошибку с графиком памяти и размером последнего выделения. Проверьте загрузку изображений и крупных файлов."},
        {"SocketTimeoutException", "Истекло время ожидания сети",
         "Проверьте соединение и время ответа сервера. По одному сообщению нельзя определить, на какой стороне задержка."},
        {"UnknownHostException", "Не удалось определить адрес сервера",
         "Проверьте имя узла, соединение и настройки DNS виртуального телефона."},
        {"SSLHandshakeException", "Не удалось установить защищённое соединение",
         "Проверьте дату устройства, срок действия и цепочку сертификатов сервера."},
        {"SQLiteException", "Ошибка локальной базы данных",
         "Изучите сообщение SQLite. Возможны несовпадение схемы и запроса, блокировка или нехватка места."},
        {"UnsatisfiedLinkError", "Ошибка загрузки нативной библиотеки",
         "Сравните ABI устройства с архитектурами библиотек APK. Проверьте наличие зависимостей."},
        {"FATAL EXCEPTION", "Необработанное исключение",
         "Найдите первое исключение и вложенные причины (Caused by) в стеке процесса."},
        {"Fatal signal", "Аварийный сигнал процесса",
         "Проверьте тип сигнала и стек нативного кода. Для точных имён функций могут требоваться символы сборки."},
        {"ANR in ", "Приложение не отвечает",
         "Найдите причину (Reason) и предыдущие события. Проверьте длительные операции и блокировки главного потока."}
    };
    for (const auto &rule : rules)
        if (text.contains(QLatin1StringView(rule.pattern)))
            return &rule;
    return nullptr;
}

int severity(const QString &level)
{
    return std::max(0, int(QStringLiteral("VDIWEF").indexOf(level)));
}

// Choreographer also reports delayed frames at INFO level. Preserve Android's
// original severity and keep this advice separate from failures and alerts.
int skippedFrames(const QString &tag, const QString &text)
{
    if (tag != "Choreographer" || !text.contains("Skipped")) return 0;
    static const QRegularExpression pattern(QStringLiteral(R"(\bSkipped\s+(\d+)\s+frames?\b)"));
    return pattern.match(text).captured(1).toInt();
}

struct Entry {
    qint64 ts{};
    QString time, level, pid, tag, text, issue;
    bool app{}, event{};
    int count{1};
    int skipped{};

    bool error() const { return level == "E" || level == "F" || !issue.isEmpty(); }
    QString adviceTitle() const
    {
        return skipped ? QString("Пропущено кадров — %1").arg(skipped) : issue;
    }
    bool same(const Entry &b) const
    {
        return app == b.app && event == b.event && pid == b.pid && level == b.level
            && tag == b.tag && text == b.text;
    }
    QString line() const
    {
        return time + "  " + level + "  " + pid + "  " + tag + ": " + text;
    }
    QVariantMap map() const
    {
        return {{"ts",ts}, {"time",time}, {"level",level}, {"pid",pid}, {"tag",tag},
                {"text",text}, {"app",app}, {"event",event}, {"issue",issue}};
    }
    static Entry from(const QVariantMap &m)
    {
        Entry e;
        e.ts = m.value("ts").toLongLong();
        e.time = m.value("time").toString();
        if (e.time.isEmpty())
            e.time = QDateTime::fromMSecsSinceEpoch(e.ts).toString("HH:mm:ss.zzz");
        e.level = m.value("level").toString();
        e.pid = m.value("pid").toString();
        e.tag = m.value("tag").toString();
        e.text = m.value("text").toString();
        e.app = m.value("app").toBool();
        e.event = m.value("event").toBool();
        e.issue = m.value("issue").toString();
        e.skipped = skippedFrames(e.tag, e.text);
        return e;
    }
};

// Keep all live rows even while collapsing repeats. A run's first row stores its length.
class LogModel final : public QAbstractTableModel {
public:
    QList<Entry> rows;
    bool grouped{true};
    int tail{};

    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : rows.size(); }
    int columnCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : 5; }
    QVariant headerData(int i, Qt::Orientation o, int role) const override
    {
        static const QStringList labels = {"Время", "Тип", "PID", "Тег", "Сообщение"};
        return o == Qt::Horizontal && role == Qt::DisplayRole ? QVariant(labels.value(i)) : QVariant();
    }
    QVariant data(const QModelIndex &i, int role) const override
    {
        if (!i.isValid()) return {};
        const auto &r = rows.at(i.row());
        if (role == Qt::ForegroundRole) {
            if (i.column() == 0 || i.column() == 2) return QColor("#746777");
            if (r.error()) return QColor("#a52c20");
            if (r.level == "W" || r.skipped) return QColor("#814809");
            if (r.event || i.column() == 3) return QColor("#562f63");
            return severity(r.level) < 2 ? QColor("#675b6b") : QColor("#302536");
        }
        if (role == Qt::TextAlignmentRole && (i.column() == 1 || i.column() == 2))
            return int(Qt::AlignCenter);
        if (role == Qt::ToolTipRole) {
            const auto context = r.event ? "Действие DroidPulse" : r.app ? "Приложение" : "Система";
            return QString("<b>%1</b> · %2<br>%3").arg(QString::fromUtf8(context),
                r.adviceTitle().isEmpty() ? QString("Нажмите для подробностей") : r.adviceTitle().toHtmlEscaped(),
                r.line().left(360).toHtmlEscaped());
        }
        if (role != Qt::DisplayRole) return {};
        switch (i.column()) {
        case 0: return r.time.section(' ', -1);
        case 1: return r.level;
        case 2: return r.pid;
        case 3: return r.tag;
        default: return grouped && r.count > 1 ? QString("×%1   %2").arg(r.count).arg(r.text) : r.text;
        }
    }
    void clear()
    {
        beginResetModel();
        rows.clear();
        tail = 0;
        endResetModel();
    }
    void append(const QList<Entry> &incoming)
    {
        if (incoming.isEmpty()) return;
        const int offset = std::max(0, int(incoming.size()) - capacity);
        const int size = int(incoming.size()) - offset;
        const int excess = rowCount() + size - capacity;
        if (excess > 0) {
            const int trim = std::min(rowCount(), std::max(1024, excess));
            beginRemoveRows({}, 0, trim - 1);
            rows.remove(0, trim);
            tail = std::max(0, tail - trim);
            if (!rows.isEmpty() && !rows.first().count) {
                int n = 1;
                while (n < rowCount() && !rows.at(n).count) ++n;
                rows.first().count = n;
            }
            endRemoveRows();
            if (!rows.isEmpty()) emit dataChanged(index(0,0), index(0,4));
        }
        const int oldTail = tail;
        const bool updateTail = !rows.isEmpty() && rows.last().same(incoming.at(offset));
        beginInsertRows({}, rowCount(), rowCount() + size - 1);
        for (int i = offset; i < incoming.size(); ++i) {
            Entry r = incoming.at(i);
            if (!rows.isEmpty() && rows.last().same(r)) {
                ++rows[tail].count;
                r.count = 0;
            } else {
                tail = rowCount();
            }
            rows.append(std::move(r));
        }
        endInsertRows();
        if (updateTail) emit dataChanged(index(oldTail,4), index(oldTail,4));
    }
};

class LogFilter final : public QSortFilterProxyModel {
public:
    LogModel source;
    int category{}, threshold{};
    bool appErrorsOnly{true};
    QString query, pid;
    LogFilter() { setSourceModel(&source); }
    void refresh()
    {
        beginFilterChange();
        endFilterChange(Direction::Rows);
    }
    bool filterAcceptsRow(int row, const QModelIndex &) const override
    {
        const Entry &r = source.rows.at(row);
        if (source.grouped && !r.count) return false;
        if (category == 0 && !r.app && !r.event) return false;
        if (category == 1 && r.event) return false;
        if (category == 2 && (!r.error() || (appErrorsOnly && !r.app))) return false;
        if (category == 3 && !r.event) return false;
        if (!pid.isEmpty() && pid != r.pid) return false;
        if (threshold && severity(r.level) < threshold) return false;
        return query.isEmpty() || r.text.contains(query, Qt::CaseInsensitive)
               || r.tag.contains(query, Qt::CaseInsensitive) || r.adviceTitle().contains(query, Qt::CaseInsensitive);
    }
    QString render(int row) const
    {
        const auto &r = source.rows.at(row);
        return r.line() + (source.grouped && r.count > 1 ? QString(" (×%1)").arg(r.count) : QString());
    }
};

class LogTable final : public QTableView {
public:
    QString emptyText;
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QTableView::paintEvent(event);
        if (!model() || model()->rowCount()) return;
        QPainter p(viewport());
        p.setPen(QColor("#746777"));
        p.drawText(viewport()->rect().adjusted(6,0,-6,0), Qt::AlignCenter | Qt::TextWordWrap, emptyText);
    }
};

class LevelDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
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
        const auto &badge = badges[severity(level)];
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
};

enum class Glyph { Search, Follow, Pause, Resume, Copy, Save, Close };

QIcon glyph(Glyph symbol)
{
    QPixmap pixmap(36,36);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#472d54"), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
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

bool isFrame(const Entry &r)
{
    const auto text = QStringView(r.text).trimmed();
    return text.startsWith(u"at ") || text.startsWith(u"... ") || text.startsWith(u"Caused by:")
        || text.startsWith(u"Suppressed:") || text.startsWith(u"Process:") || text.startsWith(u"#")
        || text.contains(u"Exception") || text.contains(u"Error:") || text.contains(u"FATAL EXCEPTION");
}

} // namespace

struct LogPanel::Impl {
    LogPanel *q;
    LogFilter filter;
    LogTable *table{};
    QWidget *detailPane{};
    QPlainTextEdit *details{};
    QTabBar *tabs{};
    QLineEdit *find{}, *pid{};
    QComboBox *level{};
    QCheckBox *appOnly{};
    QPushButton *pause{}, *follow{};
    QLabel *counter{};
    QTimer ticker;
    QString package;
    QRegularExpression packagePattern;
    QSet<QString> pids, seen;
    QList<Entry> pending, paused;
    QString lastPid, lastTag, lastLevel;

    explicit Impl(LogPanel *owner) : q(owner) {}
    void setup();
    void display(const QList<Entry> &batch);
    void updateCounter();
    void copy();
    void exportText();
    QString stack(int row) const;
    void inspect();
    void parse(const QString &line);
};

void LogPanel::Impl::setup()
{
    auto *layout = new QVBoxLayout(q);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(5);
    auto *top = new QHBoxLayout;
    auto *tools = new QHBoxLayout;
    layout->addLayout(top);
    layout->addLayout(tools);
    top->setSpacing(5);
    tools->setSpacing(5);
    tabs = new QTabBar;
    tabs->setObjectName("logTabs");
    tabs->setAccessibleName("Источники журнала");
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    for (const auto &name : {"Приложение", "Система", "Ошибки", "Действия"})
        tabs->addTab(QString::fromUtf8(name));
    tabs->setTabToolTip(0, "Процессы приложения, события о нём и действия DroidPulse");
    tabs->setTabToolTip(1, "Все доступные записи Android");
    tabs->setTabToolTip(2, "Ошибки приложения. Снимите флажок для просмотра системных ошибок.");
    tabs->setTabToolTip(3, "Действия и отметки в DroidPulse");
    top->addWidget(tabs);
    appOnly = new QCheckBox("Только приложение");
    appOnly->setObjectName("logAppOnly");
    appOnly->setChecked(true);
    appOnly->setToolTip("Снимите флажок, чтобы увидеть также ошибки Android и DroidPulse");
    appOnly->hide();
    top->addWidget(appOnly);
    top->addStretch();
    counter = new QLabel;
    counter->setStyleSheet("color:#665669; background:#f2eae4; padding:2px 6px; border-radius:7px; font-size:12px;");
    counter->setToolTip("Количество видимых строк. Окно хранит до 20 000 последних записей.");
    top->addWidget(counter);
    auto button = [](QHBoxLayout *bar, const QString &label, bool on = false) {
        auto *b = new QPushButton(label);
        b->setCheckable(on);
        b->setChecked(on);
        bar->addWidget(b);
        return b;
    };
    auto compact = [](QPushButton *b, Glyph symbol, const QString &hint) {
        b->setIcon(glyph(symbol));
        b->setIconSize(QSize(17,17));
        b->setFixedWidth(34);
        b->setStyleSheet("padding:5px 6px;");
        b->setToolTip(hint);
        b->setAccessibleName(hint);
    };
    follow = button(top, {}, true);
    compact(follow, Glyph::Follow, "Автопрокрутка к последней записи");
    pause = button(top, {});
    pause->setObjectName("logPause");
    pause->setCheckable(true);
    compact(pause, Glyph::Pause, "Приостановить показ. Сбор записей продолжится.");
    find = new QLineEdit;
    find->setObjectName("logSearch");
    find->setAccessibleName("Поиск по тексту, тегу или описанию ошибки");
    find->addAction(glyph(Glyph::Search), QLineEdit::LeadingPosition);
    find->setPlaceholderText("Поиск по журналу");
    find->setToolTip("Искать по тексту, тегу или описанию ошибки");
    find->setClearButtonEnabled(true);
    tools->addWidget(find, 1);
    level = new QComboBox;
    level->setObjectName("logSeverity");
    level->setAccessibleName("Минимальный уровень сообщения");
    level->addItems({"Все уровни", "Debug +", "Info +", "Warn +", "Error +", "Fatal"});
    tools->addWidget(level);
    pid = new QLineEdit;
    pid->setObjectName("logPid");
    pid->setAccessibleName("Идентификатор процесса");
    pid->setPlaceholderText("PID");
    pid->setValidator(new QRegularExpressionValidator(QRegularExpression("\\d{0,10}"), pid));
    pid->setFixedWidth(82);
    pid->setToolTip("Показывать только указанный процесс");
    pid->setClearButtonEnabled(true);
    tools->addWidget(pid);
    auto *group = button(tools, "Группировать", true);
    group->setToolTip("Объединять соседние одинаковые записи");
    group->setObjectName("logGroup");
    auto *copyBtn = button(tools, {});
    compact(copyBtn, Glyph::Copy, "Скопировать выделенные строки (Ctrl+C)");
    auto *saveBtn = button(tools, "TXT");
    saveBtn->setIcon(glyph(Glyph::Save));
    saveBtn->setToolTip("Сохранить видимые строки в TXT");

    auto *split = new QSplitter(Qt::Vertical);
    split->setHandleWidth(5);
    layout->addWidget(split, 1);
    table = new LogTable;
    table->emptyText = "Здесь появятся сообщения приложения";
    table->setMinimumHeight(70);
    table->setObjectName("logTable");
    table->setAccessibleName("Журнал Android");
    table->setModel(&filter);
    table->setItemDelegateForColumn(1, new LevelDelegate(table));
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->setShowGrid(false);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideRight);
    table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->verticalHeader()->hide();
    table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table->verticalHeader()->setDefaultSectionSize(std::max(26, table->fontMetrics().height() + 8));
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setHighlightSections(false);
    table->setColumnWidth(0, table->fontMetrics().horizontalAdvance("00:00:00.000") + 16);
    table->setColumnWidth(1, 56);
    table->setColumnWidth(2, 56);
    table->setColumnWidth(3, 122);
    split->addWidget(table);
    detailPane = new QWidget;
    auto *detailLayout = new QHBoxLayout(detailPane);
    detailLayout->setContentsMargins(0,0,0,0);
    detailLayout->setSpacing(3);
    details = new QPlainTextEdit;
    details->setObjectName("logDetails");
    details->setAccessibleName("Подробности записи");
    details->setReadOnly(true);
    details->setMinimumHeight(48);
    details->setStyleSheet("QPlainTextEdit { background:#fffcf6; color:#302536; padding:4px 6px; }");
    details->setPlaceholderText("Выберите запись журнала");
    detailLayout->addWidget(details,1);
    auto *close = new QToolButton;
    close->setIcon(glyph(Glyph::Close));
    close->setToolTip("Скрыть подробности (Esc)");
    close->setAccessibleName("Скрыть подробности");
    close->setStyleSheet("QToolButton { border:none; background:transparent; padding:3px; }"
                         "QToolButton:hover { background:#ffded0; }");
    detailLayout->addWidget(close,0,Qt::AlignTop);
    QObject::connect(close, &QToolButton::clicked, detailPane, &QWidget::hide);
    split->addWidget(detailPane);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);
    split->setSizes({400,125});
    detailPane->hide();

    auto refresh = [this] {
        filter.category = tabs->currentIndex();
        appOnly->setVisible(filter.category == 2);
        filter.appErrorsOnly = appOnly->isChecked();
        filter.pid = pid->text();
        filter.threshold = level->currentIndex();
        filter.query = find->text().trimmed();
        filter.refresh();
        detailPane->hide();
        if (filter.threshold || !filter.query.isEmpty() || !filter.pid.isEmpty())
            table->emptyText = "Нет записей по заданным условиям";
        else if (filter.category == 2)
            table->emptyText = filter.appErrorsOnly ? "В журнале нет ошибок этого приложения" : "В журнале нет ошибок";
        else if (filter.category == 3)
            table->emptyText = "Здесь появятся действия и отметки";
        else
            table->emptyText = filter.category ? "Здесь появятся сообщения Android" : "Здесь появятся сообщения приложения";
        table->viewport()->update();
        updateCounter();
        if (follow->isChecked()) table->scrollToBottom();
    };
    QObject::connect(tabs, &QTabBar::currentChanged, q, refresh);
    QObject::connect(appOnly, &QCheckBox::toggled, q, refresh);
    QObject::connect(level, &QComboBox::currentIndexChanged, q, refresh);
    QObject::connect(pid, &QLineEdit::textChanged, q, refresh);
    QObject::connect(find, &QLineEdit::textChanged, q, refresh);
    QObject::connect(group, &QPushButton::toggled, q, [this, refresh](bool on) {
        filter.source.grouped = on;
        refresh();
        table->viewport()->update();
    });
    QObject::connect(follow, &QPushButton::toggled, q, [this](bool on) {
        if (on) table->scrollToBottom();
    });
    QObject::connect(pause, &QPushButton::toggled, q, [this](bool on) {
        pause->setIcon(glyph(on ? Glyph::Resume : Glyph::Pause));
        pause->setToolTip(on ? "Продолжить показ" : "Приостановить показ. Сбор записей продолжится.");
        pause->setAccessibleName(pause->toolTip());
        if (!on) {
            filter.source.append(paused);
            paused.clear();
            if (follow->isChecked()) table->scrollToBottom();
        }
        updateCounter();
    });
    QObject::connect(copyBtn, &QPushButton::clicked, q, [this]{ copy(); });
    QObject::connect(saveBtn, &QPushButton::clicked, q, [this]{ exportText(); });
    auto *shortcut = new QShortcut(QKeySequence::Copy, table);
    shortcut->setContext(Qt::WidgetShortcut);
    QObject::connect(shortcut, &QShortcut::activated, q, [this]{ copy(); });
    QObject::connect(table, &QTableView::clicked, q, [this]{ inspect(); });
    QObject::connect(table, &QTableView::activated, q, [this]{ inspect(); });
    QObject::connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, q, [this] {
        if (details->isVisible()) inspect();
    });
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), q);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(escape, &QShortcut::activated, detailPane, &QWidget::hide);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(table, &QTableView::customContextMenuRequested, q, [this](const QPoint &pos) {
        const auto i = table->indexAt(pos);
        if (!i.isValid()) return;
        if (!table->selectionModel()->isSelected(i)) table->setCurrentIndex(i);
        const QString block = stack(filter.mapToSource(i).row());
        QMenu menu(table);
        menu.addAction("Копировать строки", q, [this]{ copy(); });
        menu.addAction("Копировать стек", q, [block]{ QApplication::clipboard()->setText(block); });
        menu.addAction("Скрыть подробности  (Esc)", detailPane, &QWidget::hide);
        menu.exec(table->viewport()->mapToGlobal(pos));
    });
    QObject::connect(&ticker, &QTimer::timeout, q, [this] {
        // Keep the fatal header with the Process line when adb splits a crash across reads.
        if (!pending.isEmpty() && pending.last().text.contains("FATAL EXCEPTION")
            && QDateTime::currentMSecsSinceEpoch() - pending.last().ts < 250) return;
        q->flush();
    });
    ticker.start(120);
    updateCounter();
}

void LogPanel::Impl::updateCounter()
{
    counter->setText(paused.isEmpty() ? QString::number(filter.rowCount())
                                     : QString("+%1").arg(paused.size()));
    counter->setToolTip(paused.isEmpty()
        ? QString("Количество видимых строк. Окно хранит до 20 000 последних записей.")
        : QString("Показ приостановлен. В таблице %1 строк, накоплено новых записей — %2.")
            .arg(filter.rowCount()).arg(paused.size()));
}

void LogPanel::Impl::display(const QList<Entry> &batch)
{
    if (pause->isChecked()) {
        paused.append(batch);
        if (paused.size() > capacity) paused.remove(0, paused.size() - capacity);
    } else {
        filter.source.append(batch);
        if (follow->isChecked()) table->scrollToBottom();
    }
    updateCounter();
}

void LogPanel::Impl::copy()
{
    auto selection = table->selectionModel()->selectedRows();
    std::sort(selection.begin(), selection.end(), [](const auto &a, const auto &b){ return a.row() < b.row(); });
    QStringList lines;
    for (const auto &i : selection) lines << filter.render(filter.mapToSource(i).row());
    if (!lines.isEmpty()) QApplication::clipboard()->setText(lines.join('\n'));
}

void LogPanel::Impl::exportText()
{
    if (!filter.rowCount()) {
        QMessageBox::information(q, "Экспорт", "Нет строк для экспорта с текущим фильтром.");
        return;
    }
    QStringList lines;
    for (int i = 0; i < filter.rowCount(); ++i)
        lines << filter.render(filter.mapToSource(filter.index(i,0)).row());
    if (QMessageBox::question(q, "Экспорт журнала",
        QStringLiteral("Сохранить видимые строки (%1)?\n\nDroidPulse скроет распространённые форматы паролей и токенов. "
                       "Перед отправкой файла проверьте, остались ли в нём личные данные.")
        .arg(lines.size())) != QMessageBox::Yes) return;
    const auto path = QFileDialog::getSaveFileName(q, "Сохранить журнал", "DroidPulse.txt", "Текст (*.txt)");
    if (path.isEmpty()) return;
    QSaveFile file(path);
    const auto bytes = maskSecrets(lines.join('\n')).toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        QMessageBox::warning(q, "Ошибка экспорта", file.errorString());
}

QString LogPanel::Impl::stack(int row) const
{
    const auto &rows = filter.source.rows;
    const auto &r = rows.at(row);
    if (!r.error() && !isFrame(r)) return r.line();
    // Stack frames may be interleaved with messages from other processes.
    auto related = [&r](const Entry &b) {
        return b.pid == r.pid && b.tag == r.tag && qAbs(r.ts - b.ts) <= 5000;
    };
    QStringList result{r.line()};
    for (int i = row - 1; i >= 0 && i >= row - 512 && !r.text.contains("FATAL EXCEPTION"); --i) {
        const auto &b = rows.at(i);
        if (!related(b)) continue;
        if (!isFrame(b)) break;
        result.prepend(b.line());
        if (b.text.contains("FATAL EXCEPTION")) break;
    }
    for (int i = row + 1; i < rows.size() && i <= row + 512; ++i) {
        const auto &b = rows.at(i);
        if (!related(b)) continue;
        if (!isFrame(b) || b.text.contains("FATAL EXCEPTION")) break;
        result.append(b.line());
    }
    return result.join('\n');
}

void LogPanel::Impl::inspect()
{
    const int row = filter.mapToSource(table->currentIndex()).row();
    if (row < 0) return;
    const auto &entry = filter.source.rows.at(row);
    const QString block = stack(row);
    QString title, advice;
    if (entry.skipped) {
        title = entry.adviceTitle();
        advice = "Интерфейс мог ненадолго замереть. Сверьте время с нагрузкой на процессор. "
                 "Если задержка повторяется, проверьте долгие операции в главном потоке.";
    } else if (const auto *diagnosis = diagnose(block)) {
        title = QString::fromUtf8(diagnosis->title);
        advice = QString::fromUtf8(diagnosis->advice);
    }
    const QString origin = entry.event ? "Действие DroidPulse" : entry.app ? "Приложение" : "Система";
    if (title.isEmpty()) title = origin;
    else title += "  ·  " + origin;
    details->setPlainText(title + (advice.isEmpty() ? QString() : "\n" + advice) + "\n" + block);
    QTextCursor heading(details->document());
    heading.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    QTextCharFormat style;
    style.setFontWeight(QFont::DemiBold);
    style.setForeground(QColor(entry.error() ? "#a52c20" : entry.skipped ? "#814809" : "#472d54"));
    heading.mergeCharFormat(style);
    detailPane->show();
}

LogPanel::LogPanel(QWidget *parent) : QWidget(parent), d(std::make_unique<Impl>(this))
{
    d->setup();
}

LogPanel::~LogPanel() = default;

void LogPanel::reset(const QString &packageName)
{
    flush();
    d->package = packageName;
    d->packagePattern = QRegularExpression(
        QStringLiteral(R"((?<![\w.])%1(?![\w.]))").arg(QRegularExpression::escape(packageName)));
    d->pids.clear();
    d->seen.clear();
    d->lastPid.clear();
    d->lastTag.clear();
    d->lastLevel.clear();
    d->paused.clear();
    d->filter.source.clear();
    d->pause->setEnabled(true);
    d->pause->setChecked(false);
    d->find->clear();
    d->pid->clear();
    d->level->setCurrentIndex(0);
    d->tabs->setCurrentIndex(0);
    d->appOnly->setChecked(true);
    d->detailPane->hide();
    d->updateCounter();
}

void LogPanel::setPids(const QStringList &pids)
{
    d->pids.clear();
    for (const auto &pid : pids)
        if (pid.toLongLong() > 0) d->pids.insert(pid);
    // A fatal exception often arrives before its Process: line or the first metrics sample.
    for (auto &row : d->pending)
        if (!row.event && d->pids.contains(row.pid)) row.app = true;
}

void LogPanel::Impl::parse(const QString &line)
{
    static const QRegularExpression threadtime(QStringLiteral(
        R"(^\s*((?:\d{4}-)?\d\d-\d\d\s+\d\d:\d\d:\d\d(?:\.\d+)?)\s+(\d+)\s+\d+\s+([VDIWEFAS])\s+([^:]*?)\s*:\s?(.*)$)"));
    static const QRegularExpression startProcess(QStringLiteral(R"(\bStart proc (\d+):([\w.]+))"));
    static const QRegularExpression crashProcess(QStringLiteral(R"(^Process: ([\w.]+)(?::[^,]+)?,\s*PID:\s*(\d+))"));
    Entry e;
    e.ts = QDateTime::currentMSecsSinceEpoch();
    auto match = threadtime.match(line);
    if (match.hasMatch()) {
        e.time = match.captured(1);
        lastPid = e.pid = match.captured(2);
        lastLevel = e.level = match.captured(3);
        lastTag = e.tag = match.captured(4);
        e.text = match.captured(5);
    } else {
        e.time = QDateTime::fromMSecsSinceEpoch(e.ts).toString("HH:mm:ss.zzz");
        e.text = line;
        if (line.startsWith("---------") || lastLevel.isEmpty()) {
            e.level = "I";
            e.tag = "Logcat";
            lastLevel.clear();
        } else {
            e.pid = lastPid;
            e.level = lastLevel;
            e.tag = lastTag;
        }
    }

    e.app = pids.contains(e.pid);
    if (!package.isEmpty()) {
        if (!e.app && ((e.text.contains(package) && packagePattern.match(e.text).hasMatch())
                       || (e.tag.contains(package) && packagePattern.match(e.tag).hasMatch())))
            e.app = true;
        QString discovered;
        if (e.tag == "ActivityManager" && e.text.contains("Start proc ")) {
            const auto m = startProcess.match(e.text);
            if (m.hasMatch() && m.captured(2) == package) discovered = m.captured(1);
        } else if (e.tag == "AndroidRuntime" && e.text.startsWith("Process:")) {
            const auto m = crashProcess.match(e.text);
            if (m.hasMatch() && m.captured(1) == package) discovered = m.captured(2);
        }
        if (!discovered.isEmpty() && !pids.contains(discovered)) {
            pids.insert(discovered);
            for (auto &previous : pending)
                if (previous.pid == discovered) previous.app = true;
        }
    }
    e.skipped = skippedFrames(e.tag, e.text);
    if (e.error() || e.level == "W" || e.text.contains("ANR in ") || e.text.contains("Fatal signal")) {
        if (const auto *diagnosis = diagnose(e.text)) e.issue = QString::fromUtf8(diagnosis->title);
        else if (e.error() && (!isFrame(e) || e.text.contains("Exception") || e.text.contains("Error:")))
            e.issue = e.tag + " · " + e.text.simplified().left(160);
    }
    pending.append(std::move(e));
}

void LogPanel::appendLine(const QString &raw)
{
    for (const auto &part : QStringView(raw).tokenize(u'\n', Qt::SkipEmptyParts)) {
        auto line = part;
        if (line.endsWith(u'\r')) line.chop(1);
        if (line.isEmpty()) continue;
        d->parse(line.toString());
        if (d->pending.size() >= batchSize
            && (d->pending.size() > batchSize || !line.contains(u"FATAL EXCEPTION"))) flush();
    }
}

void LogPanel::addEvent(const QString &text, bool error)
{
    Entry e;
    e.ts = QDateTime::currentMSecsSinceEpoch();
    e.time = QDateTime::fromMSecsSinceEpoch(e.ts).toString("HH:mm:ss.zzz");
    e.level = error ? "E" : "I";
    e.tag = "DroidPulse";
    e.text = text;
    e.event = true;
    d->pending.append(std::move(e));
    if (d->pending.size() >= batchSize) flush();
}

void LogPanel::flush()
{
    if (d->pending.isEmpty()) return;
    QList<Entry> batch;
    batch.swap(d->pending);
    QVariantList records;
    records.reserve(batch.size());
    QStringList alerts;
    for (const auto &r : std::as_const(batch)) {
        records.append(r.map());
        if (r.app && !r.event && !r.issue.isEmpty() && !d->seen.contains(r.issue)) {
            if (d->seen.size() >= 512) d->seen.clear();
            d->seen.insert(r.issue);
            alerts.append(r.issue);
        }
    }
    d->display(batch);
    emit recordsReady(records);
    for (const auto &alert : std::as_const(alerts)) emit issueFound(alert);
}

void LogPanel::loadHistory(const QVariantList &logs)
{
    reset({});
    QList<Entry> rows;
    rows.reserve(std::min(capacity, int(logs.size())));
    for (int i = std::max(0, int(logs.size()) - capacity); i < logs.size(); ++i)
        rows.append(Entry::from(logs.at(i).toMap()));
    d->display(rows);
    d->pause->setEnabled(false);
    if (!d->filter.rowCount()) d->tabs->setCurrentIndex(1);
}
