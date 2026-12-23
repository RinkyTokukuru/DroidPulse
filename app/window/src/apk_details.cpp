#include "window/inc/apk_details.hpp"
#include "window/inc/appearance.hpp"
#include "core/inc/formatting.hpp"
#include "ui_apkdetails.h"

#include <QDir>
#include <QEvent>
#include <QFutureWatcher>

ApkDetails::ApkDetails(const QString &path,const QVariantMap &metadata,QWidget *parent,
                       const QFuture<QVariantMap> &fingerprint)
    : QDialog(parent),form(std::make_unique<Ui::ApkDetails>()),currentPath(path),apk(metadata),
      sha256(metadata.value("sha256").toString()) {
    form->setupUi(this);
    if (!fingerprint.isCanceled()) {
        // Диалог подписан только на своё вычисление, даже если этот путь открыли повторно.
        pending=true;
        auto *watch=new QFutureWatcher<QVariantMap>(this);
        connect(watch,&QFutureWatcher<QVariantMap>::finished,this,[this,watch]{
            pending=false;
            sha256.clear();
            if (!watch->isCanceled() && watch->future().resultCount()>0) {
                const auto result=watch->result();
                if (!apk.contains("size") || result.value("size")==apk.value("size"))
                    sha256=result.value("sha256").toString();
            }
            renderSummary();
            watch->deleteLater();
        });
        watch->setFuture(fingerprint);
    }
    render();
}

ApkDetails::~ApkDetails() = default;

void ApkDetails::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    form->retranslateUi(this);
    render();
}

void ApkDetails::render() {
    auto &ui=*form;
    auto fill=[](QPlainTextEdit *box,const QStringList &items){
        const auto text=items.join('\n');
        UiLab::updateReadOnlyText(box,text.isEmpty()?tr("Нет данных"):text);
    };
    renderSummary();
    fill(ui.permissions,apk.value("permissions").toStringList());
    fill(ui.components,apk.value("components").toStringList());
    fill(ui.nativeLibs,apk.value("nativeLibs").toStringList());
}

void ApkDetails::renderSummary() {
    QStringList lines={tr("Файл    %1").arg(QDir::toNativeSeparators(currentPath)),
                       tr("Размер    %1").arg(Lab::prettySize(apk.value("size").toLongLong()))};
    const QList<QPair<QString,QString>> keys={{tr("Название"),"label"},{tr("Пакет"),"package"},{tr("Версия"),"version"},
        {tr("Номер сборки"),"versionCode"},{tr("Минимальный API"),"minSdk"},{tr("Целевой API"),"targetSdk"},
        {tr("Архитектуры"),"abi"},{tr("Точка входа"),"launcher"}};
    for (const auto &[title,key]:keys) {
        auto value=apk.value(key).toString();
        lines<<title+"    "+(value.isEmpty()?"—":value);
    }
    lines<<"SHA-256    "+(pending ? tr("Вычисляется…") : sha256.isEmpty() ? QStringLiteral("—") : sha256);
    UiLab::updateReadOnlyText(form->summary,lines.join("\n\n"));
}
