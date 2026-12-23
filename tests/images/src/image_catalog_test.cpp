#include "images/inc/image_catalog_test.hpp"
#include "images/inc/image_catalog.hpp"

#include <QSet>
#include <QTest>

using Lab::ImageCatalog;

void ImageCatalogTest::packages()
{
    QSet<QString> ids, paths, archives;
    QCOMPARE(ImageCatalog::all().size(), 10);
    const Lab::AndroidImage *previous = nullptr;
    for (const auto &image : ImageCatalog::all()) {
        QVERIFY(image.valid());
        if (previous) {
            QVERIFY(previous->name <= image.name);
            if (previous->name == image.name) QVERIFY(previous->apiLevel <= image.apiLevel);
        }
        previous = &image;
        QCOMPARE(&ImageCatalog::get(image.id), &image);
        QVERIFY(!ids.contains(image.id));
        QVERIFY(!paths.contains(image.target()));
        QVERIFY(!archives.contains(image.url()));
        ids.insert(image.id);
        paths.insert(image.target());
        archives.insert(image.url());
        QCOMPARE(image.id, QString("system-images;android-%1;%2;%3").arg(image.apiLevel).arg(image.tag, image.abi));
        QCOMPARE(image.target(), QString("system-images/android-%1/%2/%3").arg(image.apiLevel).arg(image.tag, image.abi));
        QCOMPARE(image.androidLabel, ImageCatalog::androidLabel(image.apiLevel));
        QVERIFY(image.url().startsWith("sys-img/"));
        QVERIFY(image.url().endsWith(QString("/%1-%2_r%3.zip").arg(image.abi).arg(image.apiLevel)
                                     .arg(image.revision, 2, 10, QChar('0'))));
        QVERIFY(image.apiLevel > 0 && image.revision > 0);
        QVERIFY(image.expandedBytes > image.bytes && image.bytes > 0);
        QCOMPARE(image.sha1.size(), 40);
        QCOMPARE(QByteArray::fromHex(image.sha1).toHex(), image.sha1);
    }
    const auto aosp = ImageCatalog::get(ImageCatalog::aosp34Id());
    const auto google = ImageCatalog::get(ImageCatalog::google34Id());
    QCOMPARE(aosp.label(), QStringLiteral("AOSP · Android 14 · API 34 · x86_64"));
    QCOMPARE(google.label(), QStringLiteral("Google APIs · Android 14 · API 34 · x86_64"));
    QCOMPARE(aosp.url(), "sys-img/android/x86_64-34_r04.zip");
    QCOMPARE(google.url(), "sys-img/google_apis/x86_64-34_r14.zip");
}

void ImageCatalogTest::legacy()
{
    QCOMPARE(ImageCatalog::fromLegacy("light", 34), ImageCatalog::aosp34Id());
    QCOMPARE(ImageCatalog::fromLegacy("compatible", 34), ImageCatalog::google34Id());
    QCOMPARE(ImageCatalog::fromLegacy("compatible", 31), "system-images;android-31;google_apis;x86_64");
    QCOMPARE(ImageCatalog::fromLegacy("light", 36), "system-images;android-36;default;x86_64");
    QVERIFY(ImageCatalog::fromLegacy("other", 34).isEmpty());
    QVERIFY(ImageCatalog::fromLegacy("light", 32).isEmpty());
    QCOMPARE(ImageCatalog::androidLabel(31), "Android 12");
    QCOMPARE(ImageCatalog::androidLabel(33), "Android 13");
    QCOMPARE(ImageCatalog::androidLabel(34), "Android 14");
    QCOMPARE(ImageCatalog::androidLabel(35), "Android 15");
    QCOMPARE(ImageCatalog::androidLabel(36), "Android 16");
    QCOMPARE(ImageCatalog::androidLabel(99), "API 99");
}

void ImageCatalogTest::unknown()
{
    for (const auto id : {"", "../other", "system-images;android-34;../../other;x86_64",
                          "system-images;android-34;default;arm64-v8a", "system-images;android-34;default;x86_64;r04"}) {
        const auto image = ImageCatalog::get(id);
        QVERIFY(!image.valid());
        QVERIFY(image.id.isEmpty());
        QVERIFY(image.target().isEmpty());
        QVERIFY(image.url().isEmpty());
        QVERIFY(image.label().isEmpty());
        QVERIFY(!image.complete({}));
    }
    auto copy = ImageCatalog::get(ImageCatalog::aosp34Id());
    copy.tag = "../other";
    QVERIFY(!copy.valid());
    QVERIFY(copy.target().isEmpty());
    QVERIFY(copy.url().isEmpty());
}

QTEST_GUILESS_MAIN(ImageCatalogTest)
