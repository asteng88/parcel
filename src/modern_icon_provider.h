#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>

// Renders embedded ModernRust 24x24 SVG icons with dual-tone dynamic recoloring
// (`currentColor` -> fg, `#0067C0` -> accent), matching asteng88/ModernRust.
class ModernIconProvider : public QQuickImageProvider {
public:
    ModernIconProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QMutex m_mutex;
    QHash<QString, QByteArray> m_svgCache;
    QHash<QString, QImage> m_imageCache;
};
