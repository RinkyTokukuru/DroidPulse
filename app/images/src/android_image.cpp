#include "images/inc/android_image.hpp"
#include "images/inc/image_catalog.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace Lab {
// Разбираем только константы каталога. Внешние идентификаторы проходят точный поиск в get().
AndroidImage::AndroidImage(const QString &packageId, const QString &title, const QString &displayTag,
                           const QString &release, int revision, qint64 bytes, qint64 expandedBytes,
                           const QByteArray &sha1, const QString &archive, std::optional<int> generatedSince)
    : id(packageId), name(title), tag(packageId.section(';', 2, 2)), tagDisplay(displayTag),
      abi(packageId.section(';', 3, 3)), androidLabel(release),
      apiLevel(packageId.section(';', 1, 1).section('-', 1, 1).toInt()),
      revision(revision), bytes(bytes), expandedBytes(expandedBytes), sha1(sha1),
      archive(archive), generatedSince(generatedSince)
{}

bool AndroidImage::valid() const
{
    return !id.isEmpty() && *this == ImageCatalog::get(id);
}

QString AndroidImage::target() const
{
    if (!valid()) return {};
    return QStringLiteral("system-images/android-%1/%2/%3").arg(apiLevel).arg(tag, abi);
}

QString AndroidImage::url() const
{
    return valid() ? archive : QString();
}

QString AndroidImage::label() const
{
    if (!valid()) return {};
    return QStringLiteral("%1 · %2 · API %3 · %4").arg(name, androidLabel).arg(apiLevel).arg(abi);
}

bool AndroidImage::complete(const QString &dir) const
{
    if (!valid() || dir.isEmpty()) return false;
    const QDir root(dir);
    for (const auto &name : ImageCatalog::requiredFiles()) {
        const QFileInfo file(root.filePath(name));
        if (!file.isFile() || !file.size()) return false;
    }
    // В новых образах эмулятор сам создаёт диск данных при первом запуске.
    const QFileInfo data(root.filePath("userdata.img"));
    const bool generated = !data.exists();
    const QFileInfo seed = generated ? QFileInfo(root.filePath("data/empty_data_disk")) : data;
    if (!seed.isFile() || !seed.size()) return false;
    const auto source = root.filePath("source.properties");
    if (!QFileInfo::exists(source)) return !generated; // Старые SDK с готовым userdata.img.
    const QSettings meta(source, QSettings::IniFormat);
    if (generated) {
        if (!generatedSince) return false;
        const int installed = meta.value("Pkg.Revision").toString().section('.', 0, 0).toInt();
        if (installed < *generatedSince) return false;
    }
    return meta.value("AndroidVersion.ApiLevel").toInt() == apiLevel &&
           meta.value("SystemImage.TagId").toString() == tag &&
           meta.value("SystemImage.Abi").toString() == abi && meta.status() == QSettings::NoError;
}
}
