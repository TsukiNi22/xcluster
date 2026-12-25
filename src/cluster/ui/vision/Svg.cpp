/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Svg.cpp

File Description:
##  The time axis of the vision view drawn as an SVG (the window, the web page)
\**************************************************************/

#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include "cluster/ui/Vision.hpp"
#include <functional>
#include <algorithm>
#include <cstdio>
#include <ctime>

//----------------------------------------------------------------//
/* FUNCTION */

_cold static std::string esc_(const std::string& text)
{
    std::string out;
    for (const char c: text)
        out += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : c == '"' ? "&quot;" : std::string(1, c);
    return out;
}

_cold std::string cluster::vision_svg(const cluster::Json& data)
{
    // the common time axis drawn (A.a): one row per project, ─ worked from its first to its last activity, ▶ a session running now, ✓ every
    // step done, ··· ○ the steps still to come (as long as their share), dates under the axis; fixed colours readable on light and dark
    const cluster::Json projects = cluster::json_field(data, "projects", cluster::Json::array());
    const std::int64_t now = data.value("now", cluster::now());
    const std::int64_t from = std::min(data.value("from", now), now - 3600);
    const int left = 150;
    const int axis = 520;
    const int future = 90;
    const int row = 26;
    const int height = 40 + row * static_cast<int>(std::max<std::size_t>(1, projects.size())) + 24;
    const int width = left + axis + future + 20;
    const std::function<double(const std::int64_t)> x = [&](const std::int64_t t) {
        return left + static_cast<double>(axis) * static_cast<double>(std::clamp(t, from, now) - from) / static_cast<double>(std::max<std::int64_t>(1, now - from));
    };
    char buffer[512];
    std::string out = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + std::to_string(width) + "\" height=\"" + std::to_string(height) + "\" viewBox=\"0 0 "
        + std::to_string(width) + " " + std::to_string(height) + "\" font-family=\"sans-serif\" font-size=\"12\">";
    out += "<text x=\"0\" y=\"16\" fill=\"#8a8f98\">✓ done   ─ worked   ▶ running   ○ to come</text>";
    std::snprintf(buffer, sizeof(buffer), "<line x1=\"%d\" y1=\"30\" x2=\"%d\" y2=\"%d\" stroke=\"#8a8f98\" stroke-dasharray=\"2 3\"/>", left + axis, left + axis,
        height - 20);
    out += buffer;
    int y = 40;
    for (const cluster::Json& p: projects) {
        const std::int64_t first = p.value("first", std::int64_t{0}) > 0 ? p.value("first", std::int64_t{0}) : from;
        const std::int64_t last = std::max(p.value("last", std::int64_t{0}), first);
        const long done = p.value("done", 0L);
        const long total = p.value("total", 0L);
        const bool working = p.value("working", false);
        const double x1 = x(first);
        const double x2 = std::max(x1 + 3.0, x(last));
        const int percent = p.value("percent", -1);
        out += "<text x=\"0\" y=\"" + std::to_string(y + 13) + "\" fill=\"#8a8f98\">" + esc_(cluster::cell_cut(p.value("name", std::string()), 16))
            + (percent >= 0 ? " " + std::to_string(percent) + "%" : std::string()) + "</text>";
        std::snprintf(buffer, sizeof(buffer), "<line x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\" stroke=\"#3b82f6\" stroke-width=\"6\" stroke-linecap=\"round\"/>",
            x1, y + 9, x2, y + 9);
        out += buffer;
        if (total > done) { // to come: dotted, as long as the share left
            const double x3 = left + axis + static_cast<double>(future - 12) * static_cast<double>(total - done) / static_cast<double>(total);
            std::snprintf(buffer, sizeof(buffer), "<line x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\" stroke=\"#8a8f98\" stroke-width=\"2\" stroke-dasharray=\"2 4\"/>"
                "<circle cx=\"%.1f\" cy=\"%d\" r=\"5\" fill=\"none\" stroke=\"#8a8f98\" stroke-width=\"2\"/>", x2 + 4, y + 9, x3, y + 9, x3 + 5, y + 9);
            out += buffer;
        } else if (total > 0) {
            std::snprintf(buffer, sizeof(buffer), "<text x=\"%.1f\" y=\"%d\" fill=\"#16a34a\" font-weight=\"bold\">✓</text>", x2 + 6, y + 14);
            out += buffer;
        }
        if (working) {
            std::snprintf(buffer, sizeof(buffer), "<path d=\"M%.1f %d l10 6 l-10 6 z\" fill=\"#f59e0b\"/>", x(now) - 4, y + 3);
            out += buffer;
        }
        y += row;
    }
    // the dates: the start, the middle, now
    for (const std::int64_t t: {from, from + (now - from) / 2, now}) {
        const std::time_t at = static_cast<std::time_t>(t);
        std::tm tm{};
        ::localtime_r(&at, &tm);
        char date[32];
        std::strftime(date, sizeof(date), now - from > 2 * 86400 ? "%d/%m" : "%H:%M", &tm);
        std::snprintf(buffer, sizeof(buffer), "<text x=\"%.1f\" y=\"%d\" fill=\"#8a8f98\" text-anchor=\"middle\" font-size=\"11\">%s</text>", x(t), height - 6, date);
        out += buffer;
    }
    return out + "</svg>";
}
