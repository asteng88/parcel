#include "modern_icon_provider.h"

#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QUrl>
#include <QUrlQuery>

ModernIconProvider::ModernIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage ModernIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const QUrl parsed("modernrust:///" + id);
    QString name = parsed.path();
    while (name.startsWith('/'))
        name.remove(0, 1);
    if (name.endsWith(".svg", Qt::CaseInsensitive))
        name.chop(4);

    const QUrlQuery query(parsed);
    QString fg = query.queryItemValue(QStringLiteral("fg"));
    QString accent = query.queryItemValue(QStringLiteral("accent"));
    if (fg.isEmpty())
        fg = QStringLiteral("#eef2fb");
    if (!fg.startsWith('#'))
        fg.prepend('#');
    if (accent.isEmpty())
        accent = fg;
    if (!accent.startsWith('#'))
        accent.prepend('#');

    const int w = requestedSize.width() > 0 ? requestedSize.width() : 32;
    const int h = requestedSize.height() > 0 ? requestedSize.height() : w;
    const QSize targetSize(w, h);
    const QString cacheKey = QString("%1|%2|%3|%4x%5").arg(name, fg, accent).arg(w).arg(h);

    QMutexLocker locker(&m_mutex);
    if (const auto it = m_imageCache.constFind(cacheKey); it != m_imageCache.cend()) {
        if (size)
            *size = it->size();
        return *it;
    }

    QByteArray rawSvg;
    if (const auto it = m_svgCache.constFind(name); it != m_svgCache.cend()) {
        rawSvg = *it;
    } else {
        QFile f(":/icons/" + name + ".svg");
        if (f.open(QIODevice::ReadOnly)) {
            rawSvg = f.readAll();
            m_svgCache.insert(name, rawSvg);
        }
    }

    if (rawSvg.isEmpty()) {
        QImage empty(targetSize, QImage::Format_ARGB32_Premultiplied);
        empty.fill(Qt::transparent);
        if (size)
            *size = empty.size();
        return empty;
    }

    // Match ModernRust's dual-tone SVG recoloring: `currentColor` -> fg, `#0067C0` -> accent.
    QByteArray colored = rawSvg;
    colored.replace("currentColor", fg.toUtf8());
    colored.replace("#0067C0", accent.toUtf8());
    colored.replace("#0067c0", accent.toUtf8());

    QBuffer buf(&colored);
    buf.open(QIODevice::ReadOnly);
    QImageReader reader(&buf, "svg");
    reader.setScaledSize(targetSize);
    QImage img = reader.read();
    if (img.isNull()) {
        img = QImage(targetSize, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    }

    if (m_imageCache.size() > 512)
        m_imageCache.clear();
    m_imageCache.insert(cacheKey, img);
    if (size)
        *size = img.size();
    return img;
}
