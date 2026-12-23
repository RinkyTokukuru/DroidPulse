#include "images/inc/image_catalog.hpp"

namespace Lab {
namespace {
constexpr auto aosp34 = "system-images;android-34;default;x86_64";
constexpr auto google34 = "system-images;android-34;google_apis;x86_64";
constexpr qint64 GiB = 1024LL * 1024 * 1024;
}

const QList<AndroidImage> &ImageCatalog::all()
{
    // dl.google.com/android/repository/sys-img/{android/sys-img2-4,google_apis/sys-img2-3}.xml
    // channel-0, android-sdk-license. ZIP проверяется до распаковки.
    static const QList<AndroidImage> catalog{
        {"system-images;android-31;default;x86_64", "AOSP", "Default", "Android 12", 5, 657246510, 4 * GiB,
         "58bff3cb182c79bbfe3980fe77b87b51b9f7ad71", "sys-img/android/x86_64-31_r05.zip"},
        {"system-images;android-33;default;x86_64", "AOSP", "Default", "Android 13", 2, 694005732, 4 * GiB,
         "d4698590184a21fe1e8754284130ad3006b5fc79", "sys-img/android/x86_64-33_r02.zip"},
        {aosp34, "AOSP", "Default", "Android 14", 4, 720747116, 4 * GiB,
         "5f6a249f9bc3b1b4c459b13ce2eb646c9680bed1", "sys-img/android/x86_64-34_r04.zip", 4},
        {"system-images;android-35;default;x86_64", "AOSP", "Default", "Android 15", 2, 782404023, 4 * GiB,
         "2d857d170c0d1b827149565da34b3383e5306f7f", "sys-img/android/x86_64-35_r02.zip", 0},
        {"system-images;android-36;default;x86_64", "AOSP", "Default", "Android 16", 2, 844217077, 4 * GiB,
         "829c076e8ff448a336097ae25a355b495ba36e2c", "sys-img/android/x86_64-36_r02.zip", 0},
        {"system-images;android-31;google_apis;x86_64", "Google APIs", "Google APIs", "Android 12", 14, 1470822277, 6 * GiB,
         "9aedd3e85cad7a479146f6858f4a94840c2a3f29", "sys-img/google_apis/x86_64-31_r14.zip"},
        {"system-images;android-33;google_apis;x86_64", "Google APIs", "Google APIs", "Android 13", 17, 1707857511, 6 * GiB,
         "2b96f5bd5c79bfe1cc645e70b3e630b5755d9711", "sys-img/google_apis/x86_64-33_r17.zip"},
        {google34, "Google APIs", "Google APIs", "Android 14", 14, 1563721130, 6 * GiB,
         "e0f6c9a0691aa27bd597d0deb1bcfdc943ac8ca7", "sys-img/google_apis/x86_64-34_r14.zip"},
        {"system-images;android-35;google_apis;x86_64", "Google APIs", "Google APIs", "Android 15", 9, 1738815903, 6 * GiB,
         "0103e6dab21290c4b9d16550a3ce99476f884eef", "sys-img/google_apis/x86_64-35_r09.zip", 0},
        {"system-images;android-36;google_apis;x86_64", "Google APIs", "Google APIs", "Android 16", 7, 1895447397, 6 * GiB,
         "c6bf44bdcd885bb902b4ba752d111a073ad7a817", "sys-img/google_apis/x86_64-36_r07.zip", 0}
    };
    return catalog;
}

const AndroidImage &ImageCatalog::get(const QString &id)
{
    for (const auto &image : all())
        if (image.id == id) return image;
    static const AndroidImage unknown;
    return unknown;
}

QString ImageCatalog::aosp34Id() { return aosp34; }
QString ImageCatalog::google34Id() { return google34; }

QString ImageCatalog::fromLegacy(const QString &mode, int apiLevel)
{
    QString tag;
    if (mode == "light") tag = "default";
    else if (mode == "compatible") tag = "google_apis";
    else return {};
    for (const auto &image : all())
        if (image.apiLevel == apiLevel && image.tag == tag && image.abi == "x86_64") return image.id;
    return {};
}

QString ImageCatalog::androidLabel(int api)
{
    for (const auto &image : all())
        if (image.apiLevel == api) return image.androidLabel;
    return QStringLiteral("API %1").arg(api);
}

QStringList ImageCatalog::requiredFiles()
{
    return {"system.img", "vendor.img", "kernel-ranchu", "ramdisk.img"};
}
}
