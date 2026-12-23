/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Helpers.cpp

File Description:
##  Window front-end: its free helpers (pictures of chips, colours, texts)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

QString cluster::gui_ui::pill_(const std::string& text, const std::string& fg, const std::string& bg, const bool mono, const bool bold,
    const double points, const bool outline)
{
    static std::map<std::string, QString> made;
    const std::string key = text + "\x1f" + fg + "\x1f" + bg + (mono ? "m" : "") + (bold ? "b" : "") + (outline ? "o" : "") + std::to_string(points);
    if (const auto it = made.find(key); it != made.end()) return it->second;
    QFont font = mono ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QApplication::font();
    font.setPointSizeF(points * 2);
    font.setBold(bold);
    const QFontMetricsF metrics(font);
    const QString label = QString::fromStdString(text);
    const double height = std::ceil(metrics.height() + 6);
    const double width = std::ceil(metrics.horizontalAdvance(label) + 20);
    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(outline ? QPen(QColor(QString::fromStdString(fg)), 2) : Qt::NoPen);
    painter.setBrush(outline ? QBrush(Qt::transparent) : QBrush(QColor(QString::fromStdString(bg))));
    painter.drawRoundedRect(QRectF(1, 1, width - 2, height - 2), (height - 2) / 2, (height - 2) / 2);
    painter.setPen(QColor(QString::fromStdString(fg)));
    painter.setFont(font);
    painter.drawText(QRectF(0, 0, width, height), Qt::AlignCenter, label);
    painter.end();
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const QString html = "<img src=\"data:image/png;base64," + QString::fromLatin1(png.toBase64()) + "\" width=\"" + QString::number(static_cast<int>(width / 2))
        + "\" height=\"" + QString::number(static_cast<int>(height / 2)) + "\" style=\"vertical-align:middle\">";
    if (made.size() > 600) made.clear();
    made[key] = html;
    return html;
}

std::string cluster::gui_ui::chip_color_(const std::string& label)
{
    // the color of a category / a tag: made from its text (the same label, the same color everywhere)
    std::uint32_t hash = 2166136261U;
    for (const char c: label)
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619U;
    return QColor::fromHsv(static_cast<int>(hash % 360), 150, 215).name().toStdString();
}

std::string cluster::gui_ui::mix_(const std::string& a, const std::string& b, const double weight)
{
    // a + (b - a) * weight, as #rrggbb (the tints of the style sheet)
    const QColor x(QString::fromStdString(a));
    const QColor y(QString::fromStdString(b));
    const std::function<int(int, int)> at = [weight](const int p, const int q) {return static_cast<int>(p + (q - p) * weight + 0.5);};
    return QColor(at(x.red(), y.red()), at(x.green(), y.green()), at(x.blue(), y.blue())).name().toStdString();
}
