/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Web.cpp

File Description:
##  Window front-end: the web access (requests, devices, links)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

void cluster::gui_ui::Window::webAsk(void)
{
    // a device of the web access asks to connect: who it is, allow / allow and trust / deny / later
    const std::optional<cluster::WebStatus> web = cluster::web_status(this->manager);
    if (!web || this->webAsking) return;
    for (const cluster::WebDevice& d: web->devices) {
        if (d.state != "waiting" || this->webAsked.contains(d.id)) continue;
        this->webAsked.insert(d.id);
        this->webAsking = true;
        QMessageBox box(this);
        box.setWindowTitle("Web access");
        box.setIcon(QMessageBox::Question);
        box.setText("<b>" + esc_(d.name) + "</b> asks to connect to the web access");
        box.setInformativeText("address " + q_(d.address) + "<br>browser " + esc_(cluster::one_line(d.agent, 160)) + "<br>its code was right; trusted: no code, "
            "no approval next time (the web devices, to remove it)");
        QPushButton* allow = box.addButton("Allow", QMessageBox::AcceptRole);
        QPushButton* trust = box.addButton("Allow and trust", QMessageBox::AcceptRole);
        QPushButton* deny = box.addButton("Deny", QMessageBox::RejectRole);
        box.addButton("Later", QMessageBox::DestructiveRole);
        box.setDefaultButton(allow);
        box.exec();
        const QAbstractButton* clicked = box.clickedButton();
        const std::string answer = clicked == allow ? "allow" : clicked == trust ? "trust" : clicked == deny ? "deny" : "";
        try {
            if (!answer.empty()) cluster::web_act(this->manager, "approve", {}, d.id, answer);
        } catch (const utils::exception::IException& e) {
            this->message(e.info(), true);
        }
        this->webAsking = false;
        return;
    }
}

void cluster::gui_ui::Window::webDevices(void)
{
    // the devices connected / waiting (their ping), trusted, banned: ticked, then kicked, trusted no more, banned or
    // unbanned; kick all and ban asked first
    if (!cluster::web_status(this->manager)) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Web devices");
    dialog.resize(760, 480);
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QLabel* head = new QLabel(&dialog);
    head->setTextFormat(Qt::RichText);
    QListWidget* devices = new QListWidget(&dialog);
    devices->setMouseTracking(true);
    devices->setStyleSheet("QListWidget::item{padding:6px 4px;}QListWidget::item:hover{background:" + q_(this->theme().surface) + ";}");
    layout->addWidget(head);
    layout->addWidget(new QLabel("Tick the devices, then: kick them, trust them no more, ban them (refused, their code too) or unban them.", &dialog));
    layout->addWidget(devices);
    const cluster::Style st = this->theme();
    const std::function<void(void)> fill = [this, devices, head, st]() {
        std::set<QString> ticked;
        for (int i = 0; i < devices->count(); ++i)
            if (devices->item(i)->checkState() == Qt::Checked) ticked.insert(devices->item(i)->data(Qt::UserRole).toString());
        devices->clear();
        const std::optional<cluster::WebStatus> now = cluster::web_status(this->manager);
        if (!now) return;
        head->setText(!now->on ? span_(st.muted, "the web access is closed (the palette: Web access: open)")
            : span_(st.accent, esc_(now->url + " · code " + now->pin), true) + span_(st.muted, esc_(now->ping >= 0 ? "  · mean ping " + std::to_string(now->ping) + " ms" : "")));
        const std::function<void(const std::string&, const std::string&, const cluster::WebDevice&)> add = [devices, &ticked](const std::string& key,
            const std::string& line, const cluster::WebDevice& d) {
            QListWidgetItem* item = new QListWidgetItem(q_(line), devices);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(ticked.contains(q_(key)) ? Qt::Checked : Qt::Unchecked);
            item->setData(Qt::UserRole, q_(key));
            item->setToolTip(q_(d.address + "\n" + d.agent));
        };
        for (const cluster::WebDevice& d: now->devices)
            add("d:" + d.id, (d.state == "connected" ? "● " : "◌ ") + d.name + "   " + d.address + "   " + d.state + (d.trusted ? " · trusted" : "")
                + (d.state != "connected" ? "" : d.ping < 0 ? "   ping …" : "   ping " + std::to_string(d.ping) + " ms"), d);
        for (const cluster::WebDevice& d: now->trusted)
            add("t:" + d.id, "trusted   " + d.name + "   last " + (d.seen > 0 ? cluster::human_age(d.seen / 1000) + " ago" : std::string("never")), d);
        for (const cluster::WebDevice& d: now->banned)
            add("b:" + d.id, "banned   " + d.name + "   " + d.address + "   since " + cluster::human_age(d.since / 1000) + " ago", d);
        if (devices->count() == 0) new QListWidgetItem("nobody connected, no trusted or banned device", devices);
    };
    (void)fill();
    QTimer* live = new QTimer(&dialog); // their ping, the ones coming and going
    QObject::connect(live, &QTimer::timeout, &dialog, fill);
    live->start(2000);
    const std::function<std::map<char, std::vector<std::string>>(void)> ticked = [devices]() {
        std::map<char, std::vector<std::string>> out; // d / t / b: their ids
        for (int i = 0; i < devices->count(); ++i) {
            const QString key = devices->item(i)->data(Qt::UserRole).toString();
            if (key.size() > 2 && devices->item(i)->checkState() == Qt::Checked) out[key.at(0).toLatin1()].push_back(key.mid(2).toStdString());
        }
        return out;
    };
    QHBoxLayout* buttons = new QHBoxLayout();
    QPushButton* kick = new QPushButton("Kick the ticked", &dialog);
    QPushButton* kickAll = new QPushButton("Kick all (a new code)", &dialog);
    QPushButton* untrust = new QPushButton("Trust no more", &dialog);
    QPushButton* ban = new QPushButton("Ban", &dialog);
    QPushButton* unban = new QPushButton("Unban", &dialog);
    QPushButton* close = new QPushButton("Close", &dialog);
    for (QPushButton* b: {kick, kickAll, untrust, ban, unban}) {
        b->setCursor(Qt::PointingHandCursor);
        buttons->addWidget(b);
    }
    buttons->addStretch(1);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    const std::function<void(const std::string&, const std::vector<std::string>&)> act = [this, fill](const std::string& action, const std::vector<std::string>& ids) {
        try {
            cluster::web_act(this->manager, action, ids);
        } catch (const utils::exception::IException& e) {
            this->message(e.info(), true);
        }
        (void)fill();
    };
    QObject::connect(kick, &QPushButton::clicked, [act, ticked]() {
        if (const std::vector<std::string> ids = ticked()['d']; !ids.empty()) act("kick", ids);
    });
    QObject::connect(kickAll, &QPushButton::clicked, [act, &dialog]() {
        if (QMessageBox::question(&dialog, "Web devices", "Kick every device? A new code is made too.") == QMessageBox::Yes) act("kick", {});
    });
    QObject::connect(untrust, &QPushButton::clicked, [act, ticked]() {
        std::map<char, std::vector<std::string>> t = ticked();
        std::vector<std::string> ids = t['t'];
        ids.insert(ids.end(), t['d'].begin(), t['d'].end());
        if (!ids.empty()) act("untrust", ids);
    });
    QObject::connect(ban, &QPushButton::clicked, [act, ticked, &dialog]() {
        std::map<char, std::vector<std::string>> t = ticked();
        std::vector<std::string> ids = t['d'];
        ids.insert(ids.end(), t['t'].begin(), t['t'].end());
        if (ids.empty()) return;
        if (QMessageBox::warning(&dialog, "Ban", q_("Ban " + std::to_string(ids.size()) + " device(s)? Disconnected, trusted no more, refused from now - "
            "their code too - until unbanned here."), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) act("ban", ids);
    });
    QObject::connect(unban, &QPushButton::clicked, [act, ticked]() {
        if (const std::vector<std::string> ids = ticked()['b']; !ids.empty()) act("unban", ids);
    });
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void cluster::gui_ui::Window::webLink(const QString& link)
{
    // the voice bar: the sentence waiting sent now, dropped, corrected; the question waiting shown again
    if (link == "ask-open") {
        this->askBack();
        return;
    }
    if (link == "voice-send") {
        this->run({"voice_confirm", "", "", "", false}, "");
        return;
    }
    if (link == "voice-drop") {
        this->app.voice->cancelLast();
        this->message("voice prompt dropped", false);
        return;
    }
    if (link == "voice-edit") {
        std::string last;
        for (const cluster::Pending& p: this->app.voice->pending())
            if (!p.target.empty()) last = p.text;
        bool ok = false;
        const QString text = QInputDialog::getText(this, "Correct the voice prompt", "What you said (sent after its countdown):", QLineEdit::Normal, q_(last), &ok);
        if (ok && !text.trimmed().isEmpty()) this->run({"voice_edit", "", "", "", false}, text.trimmed().toStdString());
        return;
    }
    // the web line: its code copied (ready to paste in the page), its devices
    const std::optional<cluster::WebStatus> web = cluster::web_status(this->manager);
    if (!web) return;
    if (link == "web-devices") {
        this->webDevices();
        return;
    }
    QString digits;
    for (const QChar c: q_(web->pin))
        if (c.isDigit()) digits += c;
    QGuiApplication::clipboard()->setText(digits);
    this->message("web: code " + web->pin + " copied", false);
}

void cluster::gui_ui::Window::showLink(void)
{
    const cluster::Link link = this->manager.link();
    if (!link.lost) {
        if (this->linkBox != nullptr) {
            this->linkBox->deleteLater();
            this->linkBox = nullptr;
            this->message("the core of " + cluster::display_name() + " is back", false);
        }
        return;
    }
    if (this->linkBox == nullptr) {
        this->linkBox = new QMessageBox(QMessageBox::Warning, q_(cluster::display_name()), "", QMessageBox::NoButton, this);
        QPushButton* retry = this->linkBox->addButton("Retry now", QMessageBox::AcceptRole);
        QPushButton* quit = this->linkBox->addButton("Quit", QMessageBox::RejectRole);
        QObject::disconnect(retry, nullptr, nullptr, nullptr); // its buttons never close it: only the core back does
        QObject::disconnect(quit, nullptr, nullptr, nullptr);
        QObject::connect(retry, &QPushButton::clicked, this, [this]() {this->manager.retryNow();});
        QObject::connect(quit, &QPushButton::clicked, this, [this]() {
            this->close();
            QCoreApplication::quit();
        });
        this->linkBox->setWindowModality(Qt::WindowModal);
        this->linkBox->show();
    }
    const std::int64_t now = cluster::now_ms();
    if (link.upgrading) {
        this->linkBox->setText(q_("<b>Updating " + cluster::display_name() + "…</b><br>the core runs the new version; this window switches to it as soon as it is up"));
        return;
    }
    this->linkBox->setText(q_("<b>Reconnecting to " + cluster::display_name() + "…</b><br>its core is not reached since " + cluster::took(now - link.since) + "<br>try "
        + std::to_string(link.tries) + " · the next one in " + std::to_string((std::max<std::int64_t>(0, link.next - now) + 999) / 1000)
        + " s (the core started again when it is gone: the sessions resumed)"));
}
