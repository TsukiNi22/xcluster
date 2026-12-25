/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Charts.cpp

File Description:
##  Window front-end: the displays drawn (charts, timelines, heatmaps, forms)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/session/Embedded.hpp"
#include "cluster/ui/gui/GuiUi.hpp"
#include "cluster/base/Field.hpp"

QImage cluster::gui_ui::chart_(const cluster::Json& d, const cluster::Style& st)
{
    // bars (grouped by label), lines, or a pie (the first series), with their legend
    QImage image(680, 280, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(q_(st.surface)));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const std::vector<QColor> colors = {QColor(q_(st.accent)), QColor(q_(st.ok)), QColor(q_(st.warn)), QColor(q_(st.error)), QColor(q_(st.text))};
    const std::string kind = d.value("kind", std::string("bar"));
    const cluster::Json labels = cluster::json_field(d, "labels", cluster::Json::array());
    const cluster::Json& series = d["series"];
    const std::function<double(const cluster::Json&)> number = [](const cluster::Json& v) {return v.is_number() ? v.get<double>() : 0.0;};
    const std::function<QString(const cluster::Json&)> label = [](const cluster::Json& v) {return v.is_string() ? q_(v.get<std::string>()) : q_(v.dump(-1, ' ', false, cluster::JSON_LENIENT));};
    p.setPen(QColor(q_(st.text)));
    QFont font = p.font();
    font.setPointSize(8);
    p.setFont(font);
    const std::size_t count = series[0]["values"].size();
    if (kind == "pie") {
        double total = 0.0;
        for (const cluster::Json& v: series[0]["values"])
            total += std::max(0.0, number(v));
        double angle = 90.0 * 16;
        const QRectF circle(20, 20, 240, 240);
        for (std::size_t i = 0; i < count; ++i) {
            const double share = total > 0 ? std::max(0.0, number(series[0]["values"][i])) / total : 0.0;
            p.setBrush(colors[i % colors.size()]);
            p.setPen(QColor(q_(st.surface)));
            p.drawPie(circle, static_cast<int>(angle), static_cast<int>(-share * 360.0 * 16));
            angle -= share * 360.0 * 16;
            p.setPen(QColor(q_(st.text)));
            p.fillRect(QRectF(290, 30 + static_cast<double>(i) * 22, 12, 12), colors[i % colors.size()]);
            p.drawText(QPointF(310, 41 + static_cast<double>(i) * 22), (i < labels.size() ? label(labels[i]) : QString::number(i + 1)) + "  " + QString::number(share * 100, 'f', 1) + "%");
        }
        return image;
    }
    double low = 0.0;
    double high = 0.0;
    for (const cluster::Json& s: series)
        for (const cluster::Json& v: s["values"]) {
            low = std::min(low, number(v));
            high = std::max(high, number(v));
        }
    if (high <= low) high = low + 1.0;
    const QRectF area(50, series.size() > 1 ? 30 : 16, 600, series.size() > 1 ? 206 : 220);
    p.setPen(QColor(q_(st.muted)));
    p.drawLine(area.bottomLeft(), area.bottomRight());
    p.drawLine(area.bottomLeft(), area.topLeft());
    p.drawText(QPointF(4, area.top() + 8), QString::number(high, 'g', 4));
    p.drawText(QPointF(4, area.bottom()), QString::number(low, 'g', 4));
    const std::function<double(double)> y = [&](const double v) {return area.bottom() - (v - low) / (high - low) * area.height();};
    const double slot = area.width() / static_cast<double>(std::max<std::size_t>(1, count));
    for (std::size_t k = 0; k < series.size(); ++k) {
        const cluster::Json& values = series[k]["values"];
        p.setPen(QPen(colors[k % colors.size()], 2));
        p.setBrush(colors[k % colors.size()]);
        if (kind == "line") {
            QPainterPath path;
            for (std::size_t i = 0; i < values.size(); ++i) {
                const QPointF at(area.left() + slot * (static_cast<double>(i) + 0.5), y(number(values[i])));
                if (i == 0) path.moveTo(at);
                else path.lineTo(at);
            }
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        } else {
            const double width = slot * 0.8 / static_cast<double>(series.size());
            for (std::size_t i = 0; i < values.size(); ++i) {
                const double x = area.left() + slot * static_cast<double>(i) + slot * 0.1 + width * static_cast<double>(k);
                p.drawRect(QRectF(x, y(std::max(0.0, number(values[i]))), width - 2, y(std::min(0.0, number(values[i]))) - y(std::max(0.0, number(values[i])))));
            }
        }
        if (series.size() > 1) {
            p.fillRect(QRectF(area.left() + static_cast<double>(k) * 110, 6, 10, 10), colors[k % colors.size()]);
            p.setPen(QColor(q_(st.text)));
            p.drawText(QPointF(area.left() + 15 + static_cast<double>(k) * 110, 15), q_(series[k].value("name", std::string())));
        }
    }
    p.setPen(QColor(q_(st.text)));
    for (std::size_t i = 0; i < count && i < labels.size(); ++i)
        p.drawText(QRectF(area.left() + slot * static_cast<double>(i), area.bottom() + 4, slot, 18), Qt::AlignHCenter, label(labels[i]));
    return image;
}

QImage cluster::gui_ui::timeline_(const cluster::Json& d, const cluster::Style& st)
{
    // a Gantt: a bar per task on the span of all of them, its name on its left, its dates on its right; a few hundred at most (26 pixels each, kept with the view)
    const cluster::Json& tasks = d["tasks"];
    const std::size_t shown = std::min(tasks.size(), TIMELINE_TASKS);
    QImage image(680, 30 + static_cast<int>(shown) * 26 + (shown < tasks.size() ? 20 : 0), QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(q_(st.surface)));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const std::vector<QColor> colors = {QColor(q_(st.accent)), QColor(q_(st.ok)), QColor(q_(st.warn)), QColor(q_(st.error))};
    double low = 1e18;
    double high = -1e18;
    for (const cluster::Json& task: tasks) {
        low = std::min(low, task.value("from", 0.0));
        high = std::max(high, task.value("to", 0.0));
    }
    const double span = std::max(1e-9, high - low);
    const QRectF area(150, 10, 420, static_cast<double>(shown) * 26);
    QFont font = p.font();
    font.setPointSize(8);
    p.setFont(font);
    if (shown < tasks.size()) {
        p.setPen(QColor(q_(st.muted)));
        p.drawText(QPointF(4, area.bottom() + 24), "… " + QString::number(tasks.size() - shown) + " more tasks");
    }
    for (std::size_t k = 0; k < shown; ++k) {
        const double y = area.top() + static_cast<double>(k) * 26;
        const double a = area.left() + (tasks[k].value("from", 0.0) - low) / span * area.width();
        const double b = area.left() + (tasks[k].value("to", 0.0) - low) / span * area.width();
        p.setPen(QColor(q_(st.text)));
        p.drawText(QRectF(4, y, 140, 20), Qt::AlignVCenter | Qt::AlignRight, q_(tasks[k].value("name", std::string())));
        p.setPen(Qt::NoPen);
        p.setBrush(colors[k % colors.size()]);
        p.drawRoundedRect(QRectF(a, y + 3, std::max(4.0, b - a), 14), 3, 3);
        p.setPen(QColor(q_(st.muted)));
        const std::function<QString(const cluster::Json&)> date = [](const cluster::Json& v) {return v.is_string() ? q_(v.get<std::string>()) : q_(v.dump(-1, ' ', false, cluster::JSON_LENIENT));};
        p.drawText(QRectF(area.right() + 6, y, 110, 20), Qt::AlignVCenter, date(tasks[k]["start"]) + " → " + date(tasks[k]["end"]));
    }
    return image;
}

QImage cluster::gui_ui::heatmap_(const cluster::Json& d, const cluster::Style& st)
{
    // a cell per value, from the surface to the accent; its labels. PICTURE_MAX pixels each way at most, whatever the JSON says (1800 empty rows under 1800 empty cells: 17 KB
    // for a picture of a gigabyte): the cells get smaller, 2 pixels at least, then what does not fit is cut (told under it)
    const cluster::Json& rows = d["rows"];
    std::size_t columns = 0;
    double high = 0.0;
    for (const cluster::Json& row: rows) {
        columns = std::max(columns, row.size());
        for (const cluster::Json& v: row)
            if (v.is_number()) high = std::max(high, v.get<double>());
    }
    const int roomX = PICTURE_MAX - 60;
    const int roomY = PICTURE_MAX - 50;
    const int wide = static_cast<int>(std::clamp<std::size_t>(columns, 1, PICTURE_MAX));
    const int tall = static_cast<int>(std::clamp<std::size_t>(rows.size(), 1, PICTURE_MAX));
    const int size = std::max(2, std::min({std::clamp(600 / wide, 8, 28), roomX / wide, roomY / tall}));
    const std::size_t shownColumns = std::min(columns, static_cast<std::size_t>(roomX / size));
    const std::size_t shownRows = std::min(rows.size(), static_cast<std::size_t>(roomY / size));
    const bool cut = shownColumns < columns || shownRows < rows.size();
    QImage image(50 + static_cast<int>(shownColumns) * size + 10, 24 + static_cast<int>(shownRows) * size + 10 + (cut ? 16 : 0), QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(q_(st.surface)));
    QPainter p(&image);
    QFont font = p.font();
    font.setPointSize(7);
    p.setFont(font);
    const QColor low(q_(st.border));
    const QColor top(q_(st.accent));
    const cluster::Json ylabels = cluster::json_field(d, "ylabels", cluster::Json::array());
    const cluster::Json xlabels = cluster::json_field(d, "xlabels", cluster::Json::array());
    const int gap = size > 4 ? 2 : 0; // the smallest cells touch each other
    const bool labeled = size >= 8;   // a text in a smaller one: a smudge
    for (std::size_t r = 0; r < shownRows; ++r) {
        p.setPen(QColor(q_(st.muted)));
        if (labeled && r < ylabels.size() && ylabels[r].is_string()) p.drawText(QRectF(2, 20 + static_cast<double>(r) * size, 44, size), Qt::AlignVCenter | Qt::AlignRight, q_(ylabels[r].get<std::string>()));
        for (std::size_t c = 0; c < rows[r].size() && c < shownColumns; ++c) {
            const cluster::Json& v = rows[r][c];
            const double ratio = v.is_number() && high > 0 ? cluster::between(v.get<double>(), 0.0, high) : 0.0;
            const QColor color = !v.is_number() ? QColor(q_(st.surface)).darker(110) : QColor::fromRgbF(low.redF() + (top.redF() - low.redF()) * static_cast<float>(ratio),
                low.greenF() + (top.greenF() - low.greenF()) * static_cast<float>(ratio), low.blueF() + (top.blueF() - low.blueF()) * static_cast<float>(ratio));
            p.fillRect(QRectF(50 + static_cast<double>(c) * size, 20 + static_cast<double>(r) * size, size - gap, size - gap), color);
        }
    }
    p.setPen(QColor(q_(st.muted)));
    for (std::size_t c = 0; labeled && c < xlabels.size() && c < shownColumns; ++c)
        if (xlabels[c].is_string()) p.drawText(QPointF(50 + static_cast<double>(c) * size, 14), q_(xlabels[c].get<std::string>()));
    if (cut) p.drawText(QPointF(4, image.height() - 6), "… cut: " + QString::number(shownColumns) + " x " + QString::number(shownRows) + " of " + QString::number(columns) + " x " + QString::number(rows.size()));
    return image;
}

void cluster::gui_ui::SessionView::displayForm(Window* window, const std::string& displayId)
{
    // its fields (text, number, a choice, yes / no, a date), its values sent to the global session
    const std::optional<cluster::Json> found = window->manager.displayOf(this->id, displayId);
    if (!found) return;
    const cluster::Json& d = *found;
    QDialog dialog(this);
    dialog.setWindowTitle(q_(d.value("title", std::string("Form"))));
    QFormLayout* form = new QFormLayout(&dialog);
    std::vector<std::pair<std::string, std::function<cluster::Json()>>> reads;
    for (const cluster::Json& field: d["fields"]) {
        const std::string type = field.value("type", std::string("text"));
        const QString value = field.contains("value") ? q_(field["value"].is_string() ? field["value"].get<std::string>() : field["value"].dump(-1, ' ', false, cluster::JSON_LENIENT)) : QString();
        QWidget* widget = nullptr;
        std::function<cluster::Json()> read;
        if (type == "choice") {
            QComboBox* box = new QComboBox(&dialog);
            for (const cluster::Json& option: cluster::json_field(field, "options", cluster::Json::array()))
                box->addItem(q_(option.is_string() ? option.get<std::string>() : option.dump(-1, ' ', false, cluster::JSON_LENIENT)));
            box->setCurrentText(value);
            read = [box]() {return cluster::Json(box->currentText().toStdString());};
            widget = box;
        } else if (type == "bool") {
            QCheckBox* box = new QCheckBox(&dialog);
            box->setChecked(value == "true");
            read = [box]() {return cluster::Json(box->isChecked());};
            widget = box;
        } else {
            QLineEdit* line = new QLineEdit(value, &dialog);
            if (type == "date") line->setPlaceholderText("YYYY-MM-DD");
            read = [line]() {return cluster::Json(line->text().toStdString());};
            widget = line;
        }
        form->addRow(q_(field.value("label", field.value("name", std::string()))), widget);
        reads.emplace_back(field.value("name", std::string()), read);
    }
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(q_(d.value("submit", std::string("Send"))));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    cluster::Json values = cluster::Json::object();
    for (const auto &[name, read]: reads)
        values[name] = read();
    try {
        window->message(window->manager.displayAct(this->id, displayId, {{"values", values}}), false);
    } catch (const std::exception& e) {
        window->message(e.what(), true);
    }
}

QString cluster::gui_ui::SessionView::displayHtml(const cluster::Json& d, const std::string& key, const cluster::Style& st, const bool expanded)
{
    // a rich display: markdown by Qt, a table, a chart drawn, a picture as it is (image, diagram, SVG), a callout, a progress
    const std::string type = d.value("type", std::string());
    QString html = "<div style=\"margin-top:10px; margin-left:12px\">";
    if (!d.value("title", std::string()).empty()) html += "<p>" + span_(st.accent, "▣ <b>" + esc_(d.value("title", std::string())) + "</b>") + "</p>";
    const std::function<QString(const cluster::Json&)> cell = [](const cluster::Json& v) {return esc_(v.is_string() ? v.get<std::string>() : v.dump(-1, ' ', false, cluster::JSON_LENIENT));};
    if (type == "markdown") {
        QTextDocument doc;
        doc.setMarkdown(q_(d.value("text", std::string())));
        const QString full = doc.toHtml();
        const qsizetype from = full.indexOf("<body");
        html += from < 0 ? full : full.mid(full.indexOf('>', from) + 1).replace("</body></html>", "");
    } else if (type == "code") {
        html += "<pre style=\"color:" + q_(st.muted) + "\">" + esc_(d.value("code", std::string())) + "</pre>";
    } else if (type == "callout") {
        const std::string level = d.value("level", std::string("info"));
        const std::string color = level == "success" ? st.ok : level == "warning" ? st.warn : level == "error" ? st.error : st.accent;
        const std::string icon = level == "success" ? "✔ " : level == "warning" ? "⚠ " : level == "error" ? "✗ " : "ℹ ";
        html += "<table width=\"100%\" cellpadding=\"8\" style=\"border-left: 3px solid " + q_(color) + "\"><tr><td>" + span_(color, esc_(icon + d.value("text", std::string()))) + "</td></tr></table>";
    } else if (type == "progress") {
        const double max = std::max(1e-9, d.value("max", 100.0));
        const int percent = static_cast<int>(std::clamp(d.value("value", 0.0) / max, 0.0, 1.0) * 100 + 0.5);
        html += "<table width=\"420\" cellspacing=\"0\" cellpadding=\"0\"><tr><td width=\"" + QString::number(std::max(1, percent)) + "%\" bgcolor=\"" + q_(st.accent)
            + "\">&nbsp;</td><td bgcolor=\"" + q_(st.border) + "\">&nbsp;</td></tr></table>" + span_(st.muted, QString::number(percent) + "%  " + esc_(d.value("label", std::string())));
    } else if (type == "table") {
        html += "<table border=\"1\" cellspacing=\"0\" cellpadding=\"5\" style=\"border-color:" + q_(st.border) + "\">";
        if (d.contains("columns") && d["columns"].is_array()) {
            html += "<tr>";
            for (const cluster::Json& c: d["columns"])
                html += "<th style=\"color:" + q_(st.accent) + "\">" + cell(c) + "</th>";
            html += "</tr>";
        }
        for (const cluster::Json& r: d["rows"]) {
            html += "<tr>";
            if (r.is_array())
                for (const cluster::Json& c: r)
                    html += "<td>" + cell(c) + "</td>";
            else html += "<td>" + cell(r) + "</td>";
            html += "</tr>";
        }
        html += "</table>";
    } else if (type == "diff") {
        html += "<pre>";
        for (const QString& line: q_(d.value("diff", std::string())).split('\n')) {
            const std::string color = line.startsWith("+++") || line.startsWith("---") ? st.muted : line.startsWith('+') ? st.ok : line.startsWith('-') ? st.error
                : line.startsWith("@@") ? st.accent : st.text;
            html += "<span style=\"color:" + q_(color) + "\">" + line.toHtmlEscaped() + "</span>\n";
        }
        html += "</pre>";
    } else if (type == "json" || type == "tree") {
        const std::vector<std::pair<std::string, char>> lines = type == "json" ? cluster::display_json_lines(d["data"], expanded ? 12 : 4, expanded ? 2000 : 120)
            : cluster::display_tree_lines(d["root"]);
        html += "<pre>";
        for (const auto &[line, kind]: lines) {
            const std::string color = kind == 's' || (kind == 'n' && type == "tree") ? st.ok : kind == 'n' ? st.warn : kind == 'k' || kind == 'd' ? st.accent
                : kind == 'm' ? st.warn : st.text;
            html += "<span style=\"color:" + q_(color) + "\">" + esc_(line) + "</span>\n";
        }
        html += "</pre>";
    } else if (type == "terminal") {
        // its own colors on a dark ground
        html += "<table width=\"100%\" cellpadding=\"6\" bgcolor=\"#1e1e1e\"><tr><td><pre style=\"color:#e5e5e5\">";
        if (!d.value("command", std::string()).empty()) html += "<span style=\"color:#3b8eea\">$ " + esc_(d.value("command", std::string())) + "</span>\n";
        for (const std::vector<cluster::Cell>& line: cluster::ansi_cells(d.value("output", std::string()))) {
            for (const cluster::Cell& c: line) {
                QString style;
                if (c.hasFg) style += "color:#" + QString::number(c.fg, 16).rightJustified(6, '0') + ";";
                if (c.hasBg) style += "background:#" + QString::number(c.bg, 16).rightJustified(6, '0') + ";";
                html += style.isEmpty() ? esc_(c.text) : "<span style=\"" + style + "\">" + esc_(c.text) + "</span>";
            }
            html += "\n";
        }
        html += "</pre></td></tr></table>";
    } else if (type == "checklist") {
        const std::string display = d.value("id", std::string());
        for (std::size_t i = 0; i < d["items"].size(); ++i) {
            const bool done = d["items"][i].value("done", false);
            html += "<a href=\"cluster-act:" + q_(display) + "/" + QString::number(i) + "\" style=\"text-decoration:none\">" + span_(done ? st.ok : st.text, done ? "☑" : "☐")
                + "</a> " + span_(done ? st.muted : st.text, esc_(d["items"][i].value("text", std::string()))) + "<br>";
        }
    } else if (type == "steps") {
        for (const cluster::Json& step: d["steps"]) {
            const std::string state = step.value("state", std::string("todo"));
            const std::string color = state == "done" ? st.ok : state == "current" ? st.accent : state == "error" ? st.error : state == "cancelled" || state == "stopped" ? st.warn : st.muted;
            const QString text = esc_((state == "done" ? "✔ " : state == "current" ? "● " : state == "error" ? "✗ " : state == "cancelled" ? "⊘ " : state == "stopped" ? "⏸ " : "○ ")
                + step.value("text", std::string()));
            html += span_(color, state == "current" ? "<b>" + text + "</b>" : text) + "<br>";
        }
    } else if (type == "kanban") {
        html += "<table cellspacing=\"6\"><tr>";
        for (const cluster::Json& column: d["columns"]) {
            html += "<td valign=\"top\" bgcolor=\"" + q_(st.surface) + "\" width=\"160\"><b>" + span_(st.accent, esc_(column.value("name", std::string()))) + "</b> "
                + span_(st.muted, QString::number(column["cards"].size()));
            for (const cluster::Json& card: column["cards"])
                html += "<table width=\"100%\" cellpadding=\"4\" style=\"border:1px solid " + q_(st.border) + "\"><tr><td>" + cell(card) + "</td></tr></table>";
            html += "</td>";
        }
        html += "</tr></table>";
    } else if (type == "actions") {
        const std::string display = d.value("id", std::string());
        for (std::size_t i = 0; i < d["buttons"].size(); ++i)
            html += "<a href=\"cluster-act:" + q_(display) + "/" + QString::number(i) + "\" style=\"text-decoration:none\"><span style=\"background:" + q_(st.accent)
                + "; color:" + q_(st.bg) + "\">&nbsp;" + (d["buttons"][i].contains("clicked") ? QString("✓ ") : QString()) + esc_(d["buttons"][i].value("label", std::string()))
                + "&nbsp;</span></a>&nbsp;&nbsp;";
    } else if (type == "form") {
        const cluster::Json values = cluster::json_field(d, "values", cluster::Json::object());
        html += "<table cellpadding=\"3\">";
        for (const cluster::Json& field: d["fields"]) {
            const std::string name = field.value("name", std::string());
            html += "<tr><td>" + span_(st.muted, esc_(field.value("label", name))) + "</td><td>" + (values.contains(name) ? cell(values[name]) : field.contains("value")
                ? cell(field["value"]) : QString("—")) + "</td></tr>";
        }
        html += "</table>" + (d.value("submitted", false) ? span_(st.ok, "✓ sent")
            : "<a href=\"cluster-form:" + q_(d.value("id", std::string())) + "\">" + span_(st.accent, "<b>Fill the form…</b>") + "</a>");
    } else if (type == "details") {
        html += "<b>" + esc_((expanded ? "▾ " : "▸ ") + d.value("summary", std::string())) + "</b>";
        if (expanded) html += "<pre>" + esc_(d.value("text", std::string())) + "</pre>";
        else html += " " + span_(st.muted, "(Ctrl+O)");
    } else if (type == "compare") {
        html += "<table width=\"100%\" cellpadding=\"5\" border=\"1\" cellspacing=\"0\" style=\"border-color:" + q_(st.border) + "\"><tr><th>" + esc_(d["left"].value("title", std::string("A")))
            + "</th><th>" + esc_(d["right"].value("title", std::string("B"))) + "</th></tr><tr><td valign=\"top\"><pre>" + esc_(d["left"].value("text", std::string()))
            + "</pre></td><td valign=\"top\"><pre>" + esc_(d["right"].value("text", std::string())) + "</pre></td></tr></table>";
    } else if (type == "metrics") {
        html += "<table cellspacing=\"6\"><tr>";
        for (const cluster::Json& m: d["items"]) {
            const std::string delta = m.contains("delta") ? (m["delta"].is_string() ? m["delta"].get<std::string>() : m["delta"].dump(-1, ' ', false, cluster::JSON_LENIENT)) : "";
            html += "<td bgcolor=\"" + q_(st.surface) + "\" width=\"140\">" + span_(st.muted, esc_(m.value("label", std::string()))) + "<br><span style=\"font-size:18pt\"><b>"
                + cell(m.value("value", cluster::Json(""))) + esc_(m.value("unit", std::string())) + "</b></span><br>"
                + (delta.empty() ? QString() : span_(delta.starts_with("-") ? st.error : st.ok, esc_((delta.starts_with("-") ? "▼ " : "▲ ") + delta)))
                + (m.contains("trend") ? " " + span_(st.accent, esc_(cluster::display_spark(m["trend"], 16))) : QString()) + "</td>";
        }
        html += "</tr></table>";
    } else if (type == "audio") {
        // ▶ play, its name and its length (read from its headers)
        const double length = d.contains("seconds") && d["seconds"].is_number() ? d["seconds"].get<double>() : cluster::audio_seconds(cluster::display_bytes(d));
        const int whole = static_cast<int>(std::lround(std::max(0.0, length)));
        const std::string clock = length > 0 ? std::to_string(whole / 60) + ":" + (whole % 60 < 10 ? "0" : "") + std::to_string(whole % 60) : std::string();
        html += "<a href=\"cluster-play:" + q_(d.value("id", std::string())) + "\">" + span_(st.accent, "▶ <b>play</b>") + "</a> " + span_(st.muted, esc_(d.value("alt", d.value("text", std::string()))))
            + (clock.empty() ? QString() : " " + span_(st.muted, esc_("· " + clock)));
    } else if (type == "math") {
        html += "<span style=\"font-size:13pt\"><i>" + esc_(d.value("unicode", std::string())) + "</i></span>";
    } else if (type == "file") {
        // a card per file: its preview, its name, size and type, Open / Folder / Save as
        const cluster::Json files = cluster::json_field(d, "files", cluster::Json::array());
        const QString display = q_(d.value("id", std::string()));
        html += "<table cellspacing=\"6\">";
        std::optional<cluster::Json> whole; // the previews left in the log: read once, when one is to be drawn
        for (std::size_t i = 0; i < files.size(); ++i) {
            const cluster::Json& f = files[i];
            const std::uintmax_t size = f.value("size", static_cast<std::uintmax_t>(0));
            QString picture;
            if (f.contains("preview") || f.contains("preview_left")) {
                const QString name = q_("file:" + key + ":" + std::to_string(i));
                if (!this->pictures.contains(name)) {
                    if (!whole) {
                        whole = d;
                        (void)cluster::embedded_fill(*whole);
                    }
                    QImage image = QImage::fromData(QByteArray::fromBase64(QByteArray::fromStdString((*whole)["files"][i].value("preview", std::string()))));
                    if (!image.isNull()) this->pictures[name] = image.scaled(120, 120, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                }
                if (this->pictures.contains(name)) picture = "<img src=\"" + name + "\">";
            }
            const QString target = display + "/" + QString::number(i);
            html += "<tr><td valign=\"top\" bgcolor=\"" + q_(st.surface) + "\">" + (picture.isEmpty() ? span_(st.accent, "<span style=\"font-size:22pt\">▤</span>") : picture)
                + "</td><td valign=\"top\" nowrap bgcolor=\"" + q_(st.surface) + "\"><b>" + esc_(f.value("name", std::string())) + "</b><br>" + span_(st.muted,
                esc_((size >= 1048576 ? std::to_string(size / 1048576) + " MB" : std::to_string(std::max<std::uintmax_t>(1, size / 1024)) + " KB") + " · "
                + f.value("mime", std::string()))) + "<br><a href=\"cluster-open:" + target + "\">Open</a> · <a href=\"cluster-reveal:" + target + "\">Folder</a> · "
                "<a href=\"cluster-save:" + target + "\">Save as…</a>"
                + (this->drawnBy && this->drawnBy->config().languageWindow && this->drawnBy->translator().report(f.value("path", std::string())) // a report: its translation
                    ? " · <a href=\"cluster-translated:" + target + "\">" + esc_(cluster::translated_tag(this->drawnBy->config().languageTarget, "")) + "</a>" : QString())
                + "</td></tr>";
        }
        html += "</table>";
    } else {
        // a chart drawn here; an image / a diagram / an SVG read as they are; given to the transcript as display:<entry>
        const QString name = q_("display:" + key);
        if (!this->pictures.contains(name)) {
            QImage image = type == "chart" ? chart_(d, st) : type == "timeline" ? timeline_(d, st) : type == "heatmap" ? heatmap_(d, st)
                : QImage::fromData(QByteArray::fromStdString(cluster::display_bytes(d)));
            if (image.width() > 680) image = image.scaledToWidth(680, Qt::SmoothTransformation);
            this->pictures[name] = image;
        }
        const QImage& image = this->pictures[name];
        if (image.isNull()) html += span_(st.muted, esc_("[" + type + " not readable] " + d.value("alt", std::string())));
        else html += "<img src=\"" + name + "\" width=\"" + QString::number(image.width()) + "\" height=\"" + QString::number(image.height()) + "\">";
        const std::string caption = d.value("alt", d.value("caption", std::string()));
        if (!caption.empty()) html += "<br>" + span_(st.muted, "<i>" + esc_(caption) + "</i>");
    }
    return html + "</div>";
}
