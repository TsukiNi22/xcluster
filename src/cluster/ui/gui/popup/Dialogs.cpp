/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Dialogs.cpp

File Description:
##  Window front-end: the small dialogs (messages, confirmations, choices, progress)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Window::showFailure(void)
{
    // the oldest one, one at a time; answered elsewhere: closed here
    const std::vector<cluster::Failure> failed = this->manager.failures();
    if (this->failureBox != nullptr) {
        if (std::none_of(failed.begin(), failed.end(), [this](const cluster::Failure& f) {return f.id == this->failureShown;})) {
            QMessageBox* box = this->failureBox;
            this->failureBox = nullptr;
            box->disconnect(this);
            box->close();
        }
        return;
    }
    if (failed.empty() || (this->progressBox != nullptr && this->progressBox->isVisible())) return; // after the progress box
    const cluster::Failure f = failed.front();
    const cluster::Style& st = this->theme();
    QMessageBox* box = new QMessageBox(QMessageBox::Critical, q_(f.action + " failed"), "<b>" + esc_(f.action) + "</b> failed"
        + (failed.size() > 1 ? span_(st.muted, " (+" + QString::number(failed.size() - 1) + " more)") : QString()) + "<br><br>" + span_(st.muted, "source") + "&nbsp; "
        + esc_(f.source) + "<br>" + span_(st.muted, "error") + "&nbsp;&nbsp; " + span_(st.error, esc_(f.error)), QMessageBox::NoButton, this);
    box->setTextFormat(Qt::RichText);
    QPushButton* ok = box->addButton(QMessageBox::Ok);
    QPushButton* retry = f.retry ? box->addButton("Retry", QMessageBox::AcceptRole) : nullptr;
    QPushButton* other = f.other.empty() ? nullptr : box->addButton(q_(f.other), QMessageBox::ActionRole); // a third choice (a free port...)
    box->setDefaultButton(ok);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    QObject::connect(box, &QMessageBox::finished, this, [this, box, retry, other, id = f.id]() {
        const bool again = retry != nullptr && box->clickedButton() == retry;
        this->failureBox = nullptr;
        this->manager.failureAnswer(id, other != nullptr && box->clickedButton() == other ? std::string("other") : std::string(again ? "retry" : "ok"));
        this->refresh(true);
    });
    this->failureBox = box;
    this->failureShown = f.id;
    box->open();
}

void cluster::gui_ui::Window::showProgress(void)
{
    // its title, a spinner, what it does now, its last lines greyed; one running: redrawn (its box at 0.4 s)
    if (this->manager.progressActive()) this->animating = true;
    const std::optional<cluster::Progress> p = this->manager.progress();
    if (!p) {
        if (this->progressBox != nullptr) this->progressBox->hide();
        return;
    }
    const cluster::Style& st = this->theme();
    if (this->progressBox == nullptr) {
        this->progressBox = new QFrame(this);
        this->progressBox->setObjectName("progressBox");
        this->progressBox->setStyleSheet("QFrame#progressBox{background:" + q_(st.surface) + ";border:1px solid " + q_(st.border) + ";border-radius:12px;}");
        QVBoxLayout* layout = new QVBoxLayout(this->progressBox);
        this->progressLabel = new QLabel(this->progressBox);
        this->progressLabel->setTextFormat(Qt::RichText);
        this->progressLabel->setWordWrap(true);
        layout->addWidget(this->progressLabel);
    }
    static const char* spinner[] = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
    const std::int64_t now = cluster::now_ms();
    const std::string mark = p->done ? (p->ok ? "✓" : "✗") : spinner[(now / 90) % 10];
    QString html = "<b>" + span_(p->done ? (p->ok ? st.ok : st.error) : st.accent, q_(mark)) + "&nbsp; " + esc_(p->title) + "</b> &nbsp;"
        + span_(st.muted, QString::number(((p->done ? p->ended : now) - p->started) / 1000) + "s") + "<br>";
    if (!p->now.empty()) html += span_(p->done ? (p->ok ? st.ok : st.error) : st.text, esc_(p->now)) + "<br>";
    if (!p->done && p->percent >= 0) { // a bar of its text: nothing to lay out again 8 times a second
        html += span_(st.accent, QString(p->percent / 4, QChar(0x2588))) + span_(st.border, QString(25 - p->percent / 4, QChar(0x2591))) + " "
            + span_(st.muted, QString::number(p->percent) + "%") + "<br>";
    }
    for (const std::string& line: p->log)
        html += "<span style=\"color:" + q_(st.muted) + ";font-family:monospace;font-size:9pt\">" + esc_(cluster::one_line(line, 110)) + "</span><br>";
    this->progressLabel->setText(html);
    this->progressBox->setFixedWidth(std::min(640, this->width() - 40));
    this->progressBox->adjustSize();
    this->progressBox->move((this->width() - this->progressBox->width()) / 2, std::max(60, (this->height() - this->progressBox->height()) / 2)); // in the middle of the window
    this->progressBox->show();
    this->progressBox->raise();
    this->animating = this->animating || !p->done;
}

void cluster::gui_ui::Window::info(const std::string& text, const std::function<void(const QUrl&, QDialog&)>& onLink)
{
    // an information in a popup (/info, /usage, /jobs, /tokens...): its titles, tables (bordered, the numbers to the right), notes and keys
    // styled; as big as its text within the screen, scrolled past it
    QDialog dialog(this);
    dialog.setWindowTitle(q_(cluster::display_name()));
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QTextBrowser* view = new QTextBrowser(&dialog);
    view->setFrameShape(QFrame::NoFrame);
    view->setOpenExternalLinks(!onLink);
    view->setOpenLinks(!onLink); // the links of the caller's text are its own
    if (onLink) QObject::connect(view, &QTextBrowser::anchorClicked, &dialog, [&onLink, &dialog](const QUrl& url) {onLink(url, dialog);});
    view->setHtml(text.starts_with("<!--html-->") ? q_(text) : info_html_(text, this->theme())); // made here as HTML (the vision view)
    layout->addWidget(view);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    if (text.starts_with("# Context")) { // /context: this session <-> every session of this instance (the global one, its sub-sessions)
        const std::string session = this->active;
        QPushButton* other = buttons->addButton(text.starts_with("# Context · every session") ? "This session" : "Every session", QDialogButtonBox::ActionRole);
        QObject::connect(other, &QPushButton::clicked, &dialog, [this, view, other, session]() {
            const bool all = other->text() == "Every session";
            try {
                const std::optional<cluster::ActionResult> result = cluster::run_slash(this->manager, session, all ? "/context all" : "/context");
                if (!result || result->message.empty()) return;
                view->setHtml(info_html_(result->message, this->theme()));
                other->setText(all ? "This session" : "Every session");
            } catch (const utils::exception::IException& e) {
                view->setHtml(info_html_(std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info()), this->theme()));
            }
        });
    }
    layout->addWidget(buttons);
    const QRect room = this->screen() != nullptr ? this->screen()->availableGeometry() : QRect(0, 0, 1280, 800);
    QTextDocument probe; // its size measured apart (the view lays its own out at its width): the width it uses within the screen, its height there
    probe.setDefaultFont(view->font());
    probe.setHtml(view->toHtml());
    probe.setTextWidth(room.width() * 8 / 10 - 60);
    const int wide = std::max(360, static_cast<int>(probe.idealWidth()) + 60);
    probe.setTextWidth(wide - 60);
    dialog.resize(wide, std::clamp(static_cast<int>(probe.size().height()) + 90, 140, room.height() * 8 / 10));
    // Debug: XCLUSTER_SCREENSHOT also saves this popup (<file>-info.png), then closes it
    if (const char* screenshot = std::getenv("XCLUSTER_SCREENSHOT"); screenshot && *screenshot) {
        const QString path = QString(screenshot).replace(".png", "-info.png");
        QTimer::singleShot(1200, &dialog, [&dialog, path]() {
            dialog.grab().save(path);
            dialog.accept();
        });
    }
    dialog.exec();
}

void cluster::gui_ui::Window::message(const std::string& given, const bool error)
{
    const std::string text = cluster::display_named(given); // the name of xcluster on this computer
    if (text.find('\n') != std::string::npos) {
        QMessageBox box(error ? QMessageBox::Warning : QMessageBox::Information, q_(cluster::display_name()), q_(text), QMessageBox::Ok, this);
        box.exec();
        return;
    }
    this->status->setText(span_(error ? this->theme().error : this->theme().muted, esc_(text)));
    this->statusTime = cluster::now();
}

void cluster::gui_ui::Window::confirmDelete(const std::string& id)
{
    // a session deleted for good: its conversation gone, not in the trash; asked first
    const std::optional<cluster::Snapshot> snap = this->manager.snapshot(id);
    if (!snap) return;
    if (QMessageBox::warning(this, "Delete for good", q_("Delete " + snap->spec.name + " for good?\n\nIts conversation is gone, it is not in the trash "
        "(Archive keeps it restorable)."), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    this->runAction("delete_session:" + id, "");
}

void cluster::gui_ui::Window::choose(const cluster::Action& action)
{
    if (action.input.empty()) {
        this->run(action, "");
        return;
    }
    cluster::ActionPopup popup = cluster::action_popup(this->manager, action);
    std::string value = action.fill;
    while (this->askAction(popup, action.input, action.id.starts_with("auth_key:"), value)) { // refused: asked again, the value kept
        popup.error = cluster::action_refusal(action, value);
        if (!popup.error.empty()) continue;
        this->run(action, value);
        return;
    }
}

bool cluster::gui_ui::Window::confirmDangers(const std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>>& changes, QWidget* parent)
{
    // the save with dangerous values: one popup listing them with their warning; yes: saved, no: nothing saved
    for (const auto &[where, change]: changes) // a refused value: told, the page stays with it
        if (const std::string why = cluster::setting_check(change.first, change.second); !why.empty()) {
            QMessageBox::warning(parent, "Not saved", q_(change.first.label + " = " + change.second + "\n\n" + why));
            return false;
        }
    QString listed;
    std::vector<std::string> packages;
    for (const auto &[where, change]: changes)
        if (const cluster::Requirement need = cluster::setting_requirement(this->manager, change.first, change.second); !need.problem.empty()) {
            listed += "<p><b style=\"color:" + q_(this->theme().error) + "\">✗ " + esc_(change.first.label) + "</b> = " + esc_(change.second) + "<br><span style=\"color:"
                + q_(this->theme().muted) + "\">" + esc_(need.problem) + "</span></p>";
            if (!need.package.empty()) packages.push_back(need.package);
        }
    for (const auto &[where, change]: changes)
        if (const std::string warning = cluster::setting_danger(change.first, change.second); !warning.empty())
            listed += "<p><b style=\"color:" + q_(this->theme().error) + "\">⚠ " + esc_(change.first.label) + "</b> = " + esc_(change.second.empty() ? "(empty)" : change.second)
                + "<br><span style=\"color:" + q_(this->theme().muted) + "\">" + esc_(warning) + "</span></p>";
    if (listed.isEmpty()) return true;
    QMessageBox box(QMessageBox::Warning, "Before saving", "<b>Save these settings?</b>" + listed, QMessageBox::Yes | QMessageBox::No, parent);
    box.setTextFormat(Qt::RichText);
    box.button(QMessageBox::Yes)->setText(packages.empty() ? "Save them" : "Save anyway");
    box.button(QMessageBox::No)->setText("Back (nothing saved)");
    QPushButton* install = packages.empty() ? nullptr : box.addButton("Install, then save", QMessageBox::AcceptRole);
    box.setDefaultButton(QMessageBox::No);
    const int answer = box.exec();
    if (install != nullptr && box.clickedButton() == install) {
        for (const std::string& package: packages) {
            const std::string error = cluster::install_package(package, &this->manager); // its password window, its popup
            this->message(error.empty() ? package + " installed" : error, !error.empty());
        }
        return true;
    }
    return answer == QMessageBox::Yes;
}

void cluster::gui_ui::Window::openDocs(const std::string& screen)
{
    // the documentation online, in the browser of the desktop
    const cluster::DocOpened docs = cluster::docs_open(screen);
    this->message((docs.opened ? "docs: " : "docs, open it in a browser: ") + docs.url, false);
}

std::optional<QString> cluster::gui_ui::Window::fieldDialog(QWidget* parent, const QString& title, const QString& label, const QString& text, const std::string& who)
{
    // a line asked in a small dialog (the note of an option), typed in the editor of the prompt; nothing: cancelled
    QDialog box(parent);
    box.setWindowTitle(title);
    box.setMinimumWidth(460);
    QVBoxLayout* lines = new QVBoxLayout(&box);
    lines->addWidget(new QLabel(label, &box));
    FieldEdit* field = new FieldEdit(this, &box, who, false, QString());
    field->setPlain(text);
    field->onEnter = [&box]() {box.accept();};
    lines->addWidget(field);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &box);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &box, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &box, &QDialog::reject);
    lines->addWidget(buttons);
    field->setFocus();
    if (box.exec() != QDialog::Accepted) return std::nullopt;
    return q_(field->plain());
}
