// SPDX-License-Identifier: MIT
#pragma once
#include <QImage>
#include <QJsonObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <stdexcept>

namespace Devout {
class QuoteRenderer final {
public:
    static void initializeFonts();
    static QString defaultFooter();
    static QStringList footerPresets();
    static void validateFooter(const QString &text, const QSize &size = QSize(3840,2160));
    static QJsonObject layout(const QSize &size, const QJsonObject &quote, const QString &style);
    static QImage render(const QImage &source, const QJsonObject &quote,
                         const QString &style, const QString &footer,
                         const QSize &target = QSize());
};
}
