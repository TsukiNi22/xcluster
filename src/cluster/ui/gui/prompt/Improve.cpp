/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Improve.cpp

File Description:
##  Window front-end: the improve popup, the helper chat and the pictures described
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"
#include "cluster/base/Field.hpp"

void cluster::gui_ui::Window::openProgram(const std::string& command)
{
    // a program that needs a terminal (vim, less, ssh...): a terminal emulator of the computer runs it in the folder of the session
    const std::optional<cluster::Snapshot> snap = this->manager.snapshot(this->active);
    const std::string folder = snap ? cluster::expand_home(snap->spec.cwd).string() : std::filesystem::current_path().string();
    const std::string terminal = cluster::open_terminal_command(folder, command);
    this->message(terminal.empty() ? "no terminal emulator found to run " + cluster::one_line(command, 40) + " (install one, or use the terminal interface)"
        : cluster::one_line(command, 40) + " opened in " + terminal, terminal.empty());
}

const std::string& cluster::gui_ui::tone_colour_(const cluster::Style& st, const std::string& tone) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return tone == "ok" ? st.ok : tone == "warn" ? st.warn : tone == "error" ? st.error : tone == "muted" ? st.muted : st.accent;
}

// a text of the vision view in the colour of the theme its data names
_cold static std::string vision_span_(const cluster::Style& st, const cluster::Json& item, const std::string& text)
{
    const std::string& colour = cluster::gui_ui::tone_colour_(st, item.value("tone", std::string()));
    return "<span style=\"color:" + colour + "\">" + cluster::gui_ui::q_(text).toHtmlEscaped().toStdString() + "</span>";
}

// what a click (or Tab then Enter) opens: a session, the card of a project
_cold static std::string vision_link_(const std::string& target, const std::string& html)
{
    return "<a href=\"cluster-" + target + "\" style=\"text-decoration:none\">" + html + "</a>";
}

_cold static std::string vision_card_(const cluster::Style& st, const cluster::Json& p, const std::size_t index, const bool compact)
{
    const std::function<std::string(const std::string&)> esc = [](const std::string& text) {return cluster::gui_ui::q_(text).toHtmlEscaped().toStdString();};
    const std::string muted = "<span style=\"color:" + st.muted + "\">";
    const std::string gist = p.value("gist", std::string());
    const std::string said = gist.empty() ? p.value("summary", std::string()) : gist;
    const long total = p.value("total", 0L);
    const std::string name = "<span style=\"color:" + st.text + "\"><b>" + esc(p.value("name", std::string())) + "</b></span>";
    std::string html = vision_span_(st, p, p.value("mark", std::string())) + " " + vision_link_("project:" + std::to_string(index), name) + " "
        + vision_span_(st, p, p.value("word", std::string()));
    if (total > 0) html += "&nbsp; " + std::to_string(p.value("done", 0L)) + "/" + std::to_string(total) + " · " + std::to_string(p.value("percent", 0)) + "%";

    std::string sessions;
    for (const cluster::Json& s: cluster::json_field(p, "sessions", cluster::Json::array()))
        sessions += (sessions.empty() ? "" : " · ") + vision_link_("session:" + s.value("id", std::string()), vision_span_(st, s,
            compact ? s.value("name", std::string()) : s.value("mark", std::string()) + " " + s.value("name", std::string()) + " " + s.value("word", std::string())));
    if (compact) return "<p>" + html + " &nbsp;" + sessions + (said.empty() ? std::string() : " &nbsp;" + esc(cluster::one_line(said, 120))) + "</p>";

    const std::string request = p.value("request", std::string());
    if (!request.empty()) html += "<br><span style=\"color:" + st.warn + "\">? " + esc(request) + "</span>";
    if (!p.value("current", std::string()).empty()) html += "<br>" + muted + "now</span> " + esc(p.value("current", std::string()));
    if (!p.value("next", std::string()).empty()) html += "<br>" + muted + "next " + esc(p.value("next", std::string())) + "</span>";
    if (!said.empty()) html += "<br>" + esc(said);
    if (gist.empty() && p.value("gist_pending", false)) html += "<br><i>(summary coming…)</i>";
    html += "<br>" + sessions + "<br>" + muted + esc(p.value("path", std::string())) + "</span>";
    const std::string image = p.value("image", std::string());
    if (!image.empty()) html += "<br><img src=\"file://" + esc(image) + "\" width=\"96\">";
    return html;
}

void cluster::gui_ui::Window::vision(const cluster::ActionResult& result)
{
    // the vision view (A.a): the counts, the common timeline drawn (its svg as a file: the view shows it as an image), then the projects by
    // group in the order of what matters - a card per project on two columns, one line for the idle and done ones; the text form without the data
    const cluster::Json& data = result.data;
    if (!data.is_object() || !data.contains("svg")) {
        this->info("# Vision\n```text\n" + result.message + "```");
        return;
    }
    const std::filesystem::path file = cluster::runtime_dir() / "vision.svg";
    {
        std::ofstream out(file);
        out << data["svg"].get<std::string>();
    }
    const std::function<std::string(const std::string&)> esc = [](const std::string& text) {return q_(text).toHtmlEscaped().toStdString();};
    const cluster::Style& st = this->theme();
    const cluster::Json projects = cluster::json_field(data, "projects", cluster::Json::array());
    std::string html = "<!--html--><h3>Vision</h3><p><b>" + std::to_string(projects.size()) + " project(s) · "
        + std::to_string(cluster::json_field(data, "counts", cluster::Json::object()).value("sessions", 0L)) + " session(s)</b>";
    for (const cluster::Json& c: cluster::json_field(data, "counted", cluster::Json::array()))
        html += " &nbsp; " + vision_span_(st, c, c.value("mark", std::string()) + " " + std::to_string(c.value("count", 0L)) + " " + c.value("word", std::string()));
    const long done = cluster::json_field(data, "counts", cluster::Json::object()).value("stepsDone", 0L);
    const long total = cluster::json_field(data, "counts", cluster::Json::object()).value("stepsTotal", 0L);
    if (total > 0) html += "<br>overall " + std::to_string(done) + "/" + std::to_string(total) + " steps · " + std::to_string(done * 100 / total) + "%";
    html += "</p><img src=\"file://" + esc(file.string()) + "\">";

    for (const cluster::Json& group: cluster::json_field(data, "groups", cluster::Json::array())) {
        const std::string id = group.value("id", std::string());
        const bool compact = id == "idle" || id == "done";
        std::vector<std::string> cards;
        for (std::size_t i = 0; i < projects.size(); ++i)
            if (projects[i].value("group", std::string()) == id) cards.push_back(vision_card_(st, projects[i], i, compact));
        if (cards.empty()) continue;
        html += "<h4>" + vision_span_(st, group, group.value("mark", std::string()) + " " + group.value("title", std::string()) + " (" + std::to_string(cards.size()) + ")") + "</h4>";
        if (!compact) html += "<table width=\"100%\" cellspacing=\"8\" cellpadding=\"8\">";
        for (std::size_t i = 0; i < cards.size(); ++i) {
            if (compact) html += cards[i];
            else html += std::string(i % 2 == 0 ? "<tr>" : "") + "<td width=\"50%\" valign=\"top\" bgcolor=\"" + st.surface + "\">" + cards[i] + "</td>"
                + (i % 2 == 1 || i + 1 == cards.size() ? "</tr>" : "");
        }
        if (!compact) html += "</table>";
    }

    // a session clicked: shown in the window; a project: its whole card, its sessions clickable too
    bool chosen = false;
    const std::function<void(const QUrl&, QDialog&)> session = [this, &chosen](const QUrl& url, QDialog& dialog) {
        if (url.scheme() != "cluster-session") return;
        this->active = url.path().toStdString();
        chosen = true;
        dialog.accept();
        this->refresh(true);
    };
    this->info(html, [this, &st, &projects, &chosen, &session](const QUrl& url, QDialog& dialog) {
        if (url.scheme() != "cluster-project") return session(url, dialog);
        const std::size_t i = url.path().toULongLong();
        if (i >= projects.size()) return;
        this->info("<!--html-->" + vision_card_(st, projects[i], i, false), session);
        if (chosen) dialog.accept();
    });
}

void cluster::gui_ui::Window::openHelper(const std::string& question)
{
    // the helper chat (?, Alt+C): one window beside the sessions, not modal; hidden, its conversation kept
    if (this->helperDialog == nullptr) {
        QDialog* dialog = new QDialog(this);
        this->helperDialog = dialog;
        dialog->setWindowTitle("? Helper");
        QVBoxLayout* layout = new QVBoxLayout(dialog);
        QLabel* meta = new QLabel(dialog);
        QTextBrowser* view = new QTextBrowser(dialog);
        view->setOpenExternalLinks(true);
        QLabel* status = new QLabel(dialog); // what it does now: out of the text, never drawn again each second
        QPushButton* stop = new QPushButton("Stop (Esc / Ctrl+C)", dialog);
        stop->setAutoDefault(false);
        stop->setVisible(false);
        const std::function<void(void)> halt = [this]() {
            this->worker.push([this]() {this->manager.helper().stop();});
        };
        QObject::connect(stop, &QPushButton::clicked, dialog, halt);
        FieldEdit* field = new FieldEdit(this, dialog, "", true, "Ask about your sessions, xcluster or an idea (/clear /model /help) · Enter sends · Esc closes");
        field->helping = true;
        this->helperField = field;
        field->setMaximumHeight(96);
        layout->addWidget(meta);
        layout->addWidget(view, 1);
        layout->addWidget(status);
        layout->addWidget(field);
        layout->addWidget(stop);
        field->onStop = halt;
        // Esc while it answers: stopped, the window stays (else: closed, like any dialog)
        struct StopOnEscape: QObject {
            std::function<bool(void)> used;
            using QObject::QObject;
            bool eventFilter(QObject*, QEvent* event) override
            {
                return event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape && this->used();
            }
        };
        StopOnEscape* escape = new StopOnEscape(dialog);
        escape->used = [this, halt]() {
            if (!this->manager.helper().json().value("busy", false)) return false;
            halt();
            return true;
        };
        dialog->installEventFilter(escape);
        field->onEnter = [this, field]() {
            const std::string text = cluster::trim(field->plain());
            if (text.empty()) return;
            field->setPlain("");
            this->askHelper(text);
        };
        const std::shared_ptr<std::string> drawn = std::make_shared<std::string>();
        const std::function<void(void)> draw = [this, dialog, view, meta, status, stop, drawn]() {
            if (!dialog->isVisible()) return;
            const cluster::Json state = this->manager.helper().json();
            std::string text;
            for (const cluster::Json& m: cluster::json_field(state, "messages", cluster::Json::array())) {
                const std::string role = m.value("role", std::string());
                const std::string said = m.value("text", std::string());
                text += role == "user" ? "**you ›** " + said : role == "xcluster" ? "```text\n" + said + "\n```" : "**✻** " + said;
                if (const std::string cost = m.value("cost", std::string()); !cost.empty()) text += "\n\n*" + cost + "*";
                text += "\n\n---\n\n";
            }
            const bool busy = state.value("busy", false);
            std::string doing;
            if (busy) {
                if (const std::string partial = state.value("partial", std::string()); !partial.empty()) text += "**✻** " + partial;
                const std::int64_t tokens = state.value("tokens", std::int64_t{0});
                doing = "✻ " + state.value("phase", std::string("thinking")) + "… "
                    + std::to_string(std::max<std::int64_t>(0, (cluster::now_ms() - state.value("since", std::int64_t{0})) / 1000)) + "s"
                    + (tokens > 0 ? " · " + cluster::human_tokens(tokens) + " tokens" : std::string());
            }
            status->setText(q_(doing));
            status->setVisible(busy);
            stop->setVisible(busy);
            const std::string model = state.value("model", std::string());
            const std::string total = state.value("total", std::string());
            meta->setText(q_("read only" + (model.empty() ? std::string() : " · " + model) + (total.empty() ? std::string() : " · " + total)));
            if (text == *drawn) return;
            *drawn = text;
            // at the bottom: follows; scrolled up: stays on what is read
            QScrollBar* bar = view->verticalScrollBar();
            const int at = bar->value();
            const bool follow = at >= bar->maximum() - 8;
            view->setMarkdown(q_(text.empty() ? "Ask about your sessions, xcluster or an idea: it reads everything, it changes nothing." : text));
            bar->setValue(follow ? bar->maximum() : std::min(at, bar->maximum()));
        };
        QTimer* timer = new QTimer(dialog);
        QObject::connect(timer, &QTimer::timeout, dialog, draw);
        timer->start(300);
        const std::string& keys = this->manager.config().keys.at("helper"); // its key closes it too
        QShortcut* toggle = new QShortcut(QKeySequence(q_(keys.substr(0, keys.find('|')))), dialog);
        QObject::connect(toggle, &QShortcut::activated, dialog, &QDialog::reject);
        const QRect room = this->screen() != nullptr ? this->screen()->availableGeometry() : QRect(0, 0, 1280, 800);
        dialog->resize(std::min(900, room.width() * 7 / 10), std::min(700, room.height() * 8 / 10));
    }
    this->helperDialog->show();
    this->helperDialog->raise();
    this->helperDialog->activateWindow();
    this->helperField->setFocus();
    if (!question.empty()) this->askHelper(question);
}

void cluster::gui_ui::Window::askHelper(const std::string& text)
{
    const std::string session = this->active;
    this->worker.push([this, text, session]() {
        const std::string why = this->manager.helper().say(text, session);
        if (why.empty()) return;
        QMetaObject::invokeMethod(this, [this, why, text]() {
            this->message("helper: " + why, true);
            if (this->helperField != nullptr && this->helperField->plain().empty()) this->helperField->setPlain(cluster::gui_ui::q_(text)); // not lost
        });
    });
}

// the prompt replaced, one step of undo (Ctrl+Z: the former back); its blocks and pictures kept (their atoms)
void cluster::gui_ui::Window::improveSet(const std::string& raw)
{
    QTextCursor cursor(this->input->document());
    cursor.select(QTextCursor::Document);
    cursor.insertText(q_(this->input->completion.shown(raw)));
    this->input->setTextCursor(cursor);
    if (this->input->popup) this->input->popup->setVisible(false);
}

// the button, Alt+I, the palette, /improve: of the text given, else of the field
void cluster::gui_ui::Window::improveStart(const std::string& given)
{
    std::string text = cluster::trim(given);
    if (text == "revert") {
        this->improveRevert();
        return;
    }
    if (text == "show" && !this->improveSent.isEmpty()) {
        this->improveShow();
        return;
    }
    bool translate = false;
    if (text == "en" || text.starts_with("en ")) {
        translate = true;
        text = cluster::trim(text.substr(2));
    }
    if (text.empty()) text = this->input->raw();
    else this->improveSet(text);
    if (cluster::trim(text).empty()) {
        this->message("nothing to improve: the field is empty", true);
        return;
    }
    this->improveOriginal = text;
    this->improveSession = this->active;
    this->improveAsk(text, translate);
}

void cluster::gui_ui::Window::improveRevert(void)
{
    if (this->improveOriginal.empty() || this->improveSession != this->active) {
        this->message("no rewritten prompt to give back here", true);
        return;
    }
    this->improveSet(this->improveOriginal);
    this->improveOriginal.clear();
    if (this->improveDialog) this->improveDialog->hide();
    this->input->setFocus();
    this->message("your prompt is back", false);
}

// /improve [en] [text] | revert | show typed in the field: handled here, never sent
bool cluster::gui_ui::Window::improveTyped(void)
{
    const std::string typed = cluster::trim(cluster::paste_keep(this->input->raw()));
    if (typed != "/improve" && !typed.starts_with("/improve ")) return false;
    const std::string rest = cluster::trim(typed.substr(8));
    const bool order = rest == "revert" || rest == "show" || rest == "en" || rest.starts_with("en ");
    this->improveSet(order ? std::string() : rest);
    this->historyReset();
    this->improveStart(order ? rest : std::string());
    return true;
}

void cluster::gui_ui::Window::improveAsk(const std::string& text, const bool translate)
{
    const std::string session = this->active;
    this->improveSent = q_(text);
    this->improveId.clear();
    this->improveError.clear();
    this->improveTranslate = translate;
    this->improveWaiting = false;
    this->improveShow();
    this->worker.push([this, text, session, translate]() {
        std::string id;
        std::string why;
        try {
            id = this->manager.improver().start(text, session, translate);
        } catch (const utils::exception::IException& e) {
            why = e.info();
        }
        QMetaObject::invokeMethod(this, [this, id, why, text]() {
            if (q_(text) != this->improveSent) return; // another one asked since
            this->improveId = id;
            this->improveError = why;
        });
    });
}

void cluster::gui_ui::Window::improveShow(void)
{
    if (this->improveDialog == nullptr) {
        QDialog* dialog = new QDialog(this);
        this->improveDialog = dialog;
        dialog->setWindowTitle("✨ Improve the prompt");
        QVBoxLayout* layout = new QVBoxLayout(dialog);
        QLabel* meta = new QLabel(dialog);
        QPlainTextEdit* yours = new QPlainTextEdit(dialog);
        QPlainTextEdit* after = new QPlainTextEdit(dialog);
        yours->setReadOnly(true);
        after->setReadOnly(true);
        QDialogButtonBox* buttons = new QDialogButtonBox(dialog);
        QPushButton* use = buttons->addButton("Use it", QDialogButtonBox::ActionRole);
        QPushButton* further = buttons->addButton("Use it, improve further", QDialogButtonBox::ActionRole);
        QPushButton* language = buttons->addButton("In English", QDialogButtonBox::ActionRole);
        QPushButton* again = buttons->addButton("Again", QDialogButtonBox::ActionRole);
        QPushButton* revert = buttons->addButton("Revert", QDialogButtonBox::ActionRole);
        QPushButton* keep = buttons->addButton("Keep yours", QDialogButtonBox::RejectRole);
        QGridLayout* sides = new QGridLayout(); // before / after side by side
        sides->addWidget(new QLabel("Yours", dialog), 0, 0);
        sides->addWidget(new QLabel("Rewritten", dialog), 0, 1);
        sides->addWidget(yours, 1, 0);
        sides->addWidget(after, 1, 1);
        layout->addWidget(meta);
        layout->addLayout(sides, 1);
        layout->addWidget(buttons);
        const std::function<cluster::Json(void)> job = [this]() {
            return this->improveId.empty() ? cluster::Json() : this->manager.improver().json(this->improveId);
        };
        const std::function<void(const bool)> take = [this, dialog, job](const bool more) {
            const cluster::Json j = job();
            if (!j.is_object() || j.value("state", std::string()) != "done") return;
            if (this->improveSession != this->active) {
                this->message("this rewrite is of another session's prompt: go back to it", true);
                return;
            }
            const std::string text = j.value("after", std::string());
            this->improveSet(text);
            if (more) {
                this->improveAsk(text, this->improveTranslate); // further, from this version
                return;
            }
            dialog->hide();
            this->input->setFocus();
            this->message("prompt replaced, not sent · Ctrl+Z or /improve revert: yours back", false);
        };
        QObject::connect(use, &QPushButton::clicked, [take]() {take(false);});
        QObject::connect(further, &QPushButton::clicked, [take]() {take(true);});
        QObject::connect(language, &QPushButton::clicked, [this]() {this->improveAsk(this->improveSent.toStdString(), !this->improveTranslate);});
        QObject::connect(again, &QPushButton::clicked, [this]() {this->improveAsk(this->improveSent.toStdString(), this->improveTranslate);});
        QObject::connect(revert, &QPushButton::clicked, [this]() {this->improveRevert();});
        QObject::connect(keep, &QPushButton::clicked, dialog, &QDialog::reject);
        const std::shared_ptr<std::string> drawn = std::make_shared<std::string>();
        const std::function<void(void)> draw = [this, dialog, meta, yours, after, use, further, language, again, revert, job, drawn]() {
            const cluster::Json j = job();
            const std::string state = j.is_object() ? j.value("state", std::string()) : this->improveError.empty() ? "working" : "failed";
            // its doubt asked in a question popup: the window steps aside, and comes back with the rewrite
            if (state == "asking" && dialog->isVisible()) {
                this->improveWaiting = true;
                dialog->hide();
                this->message("a doubt about your prompt: answer the question (the rewrite comes after)", false);
                return;
            }
            if (this->improveWaiting && (state == "done" || state == "failed")) {
                this->improveWaiting = false;
                dialog->show();
            }
            if (!dialog->isVisible()) return;
            const std::string seen = this->improveSent.toStdString() + '\n' + this->improveId + '\n' + state + '\n' + this->improveError;
            revert->setEnabled(!this->improveOriginal.empty() && this->input->raw() != this->improveOriginal);
            if (seen == *drawn) return;
            *drawn = seen;
            const std::function<QString(const std::string&)> shown = [this](const std::string& text) {
                return q_(this->input->completion.shown(cluster::paste_reveal(text)));
            };
            const std::string cost = j.is_object() ? j.value("cost", std::string()) : std::string();
            yours->setPlainText(shown(this->improveSent.toStdString()));
            if (state == "done") after->setPlainText(shown(j.value("after", std::string())));
            else if (state == "failed") after->setPlainText(q_(j.is_object() ? j.value("note", std::string()) : this->improveError));
            else after->setPlainText("✻ rewriting… (nothing is sent)");
            meta->setText(q_(std::string("Nothing is sent from here") + (this->improveTranslate ? " · in English" : "") + (cost.empty() ? std::string() : " · " + cost)));
            language->setText(this->improveTranslate ? "Keep the language" : "In English");
            use->setEnabled(state == "done");
            further->setEnabled(state == "done");
            language->setEnabled(state == "done" || state == "failed");
            again->setEnabled(state == "done" || state == "failed");
            if (state == "done") use->setDefault(true);
        };
        QTimer* timer = new QTimer(dialog);
        QObject::connect(timer, &QTimer::timeout, dialog, draw);
        timer->start(300);
        const std::string& keys = this->manager.config().keys.at("improve"); // its key closes it too
        QShortcut* toggle = new QShortcut(QKeySequence(q_(keys.substr(0, keys.find('|')))), dialog);
        QObject::connect(toggle, &QShortcut::activated, dialog, &QDialog::reject);
        const QRect room = this->screen() != nullptr ? this->screen()->availableGeometry() : QRect(0, 0, 1280, 800);
        dialog->resize(std::min(1100, room.width() * 8 / 10), std::min(640, room.height() * 8 / 10));
    }
    this->improveDialog->show();
    this->improveDialog->raise();
    this->improveDialog->activateWindow();
}
