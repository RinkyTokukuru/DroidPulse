#include "appearance.h"
#include <QApplication>
#include <QDataStream>
#include <QBuffer>
#include <QFile>
int main(int argc,char **argv){
    QApplication app(argc,argv);
    QFile file("resources/app.ico");
    if (!file.open(QIODevice::WriteOnly)) return 1;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    QList<QByteArray> blocks;
    const auto logo=UiLab::brand();
    QList<int> sizes{16,24,32,48,64,128};
    out<<quint16(0)<<quint16(1)<<quint16(sizes.size());
    quint32 pos=6+16*sizes.size();
    for(int n:sizes){
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (!logo.pixmap(n,n).save(&png,"PNG")) return 2;
        out<<quint8(n)<<quint8(n)<<quint16(0)<<quint16(1)<<quint16(32)<<quint32(png.size())<<pos;
        pos+=png.size();
        blocks.push_back(png.data());
    }
    for(const auto &bytes:blocks) file.write(bytes);
}
