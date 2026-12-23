/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Gui.cpp

File Description:
##  Window front-end (Qt): its entries (the window, the choice before it, the supervisor)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/gui/GuiUi.hpp"

/* entry */
_cold int cluster::gui_choice(const std::string& title, const std::string& text, const std::vector<std::string>& choices, const int preselected)
{
    // a question before the window (its own application, gone after)
    int argc = 1;
    char name[] = "xcluster";
    char* argv[] = {name, nullptr};
    QApplication::setApplicationName("xcluster");
    QGuiApplication::setDesktopFileName("xcluster");
    QApplication application(argc, argv);
    QMessageBox box(QMessageBox::Warning, cluster::gui_ui::q_(title), cluster::gui_ui::q_(text));
    std::vector<QAbstractButton*> buttons;
    for (const std::string& choice: choices)
        buttons.push_back(box.addButton(cluster::gui_ui::q_(choice), buttons.empty() ? QMessageBox::AcceptRole : QMessageBox::RejectRole));
    if (!buttons.empty()) {
        // Enter: the preselected one (else the last: quit); Escape: the last
        const std::size_t at = preselected >= 0 && preselected < static_cast<int>(buttons.size()) ? static_cast<std::size_t>(preselected) : buttons.size() - 1;
        box.setDefaultButton(static_cast<QPushButton*>(buttons[at]));
        box.setEscapeButton(buttons.back());
    }
    (void)box.exec();
    for (std::size_t i = 0; i < buttons.size(); ++i)
        if (box.clickedButton() == buttons[i]) return static_cast<int>(i);
    return -1;
}

_cold int cluster::supervisor_gui(std::string& open)
{
    // every xcluster of this computer in a tree (F2: their sessions under them) and the agents running outside it, read again
    // every 1.5 s, in the colours of xcluster; the actions in a thread, their result under the list; a device asking to come in:
    // its popup; F1 the keys, F9 the web access (settings, devices), P the performance; quit: its web access closed with it
    int argc = 1;
    char name[] = "xcluster";
    char* argv[] = {name, nullptr};
    QApplication::setApplicationName("xcluster");
    QGuiApplication::setDesktopFileName("xcluster");
    QApplication application(argc, argv);
    cluster::Config config;
    config.load(); // the style chosen (a bare Config: the defaults)
    const cluster::Style st = config.currentStyle();
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(cluster::gui_ui::q_(st.bg)));
    palette.setColor(QPalette::Base, QColor(cluster::gui_ui::q_(st.surface)));
    palette.setColor(QPalette::AlternateBase, QColor(cluster::gui_ui::q_(st.bg)));
    palette.setColor(QPalette::Text, QColor(cluster::gui_ui::q_(st.text)));
    palette.setColor(QPalette::WindowText, QColor(cluster::gui_ui::q_(st.text)));
    palette.setColor(QPalette::Button, QColor(cluster::gui_ui::q_(st.surface)));
    palette.setColor(QPalette::ButtonText, QColor(cluster::gui_ui::q_(st.text)));
    palette.setColor(QPalette::Highlight, QColor(cluster::gui_ui::q_(cluster::gui_ui::mix_(st.surface, st.accent, 0.30))));
    palette.setColor(QPalette::HighlightedText, QColor(cluster::gui_ui::q_(st.text)));
    palette.setColor(QPalette::PlaceholderText, QColor(cluster::gui_ui::q_(st.muted)));
    QApplication::setPalette(palette);
    application.setStyleSheet(cluster::gui_ui::q_(
        "QWidget{background:" + st.bg + ";color:" + st.text + ";}"
        "QTreeWidget{background:" + st.surface + ";border:1px solid " + st.border + ";border-radius:10px;padding:4px;}"
        "QTreeWidget::item{padding:3px 2px;}"
        "QTreeWidget::item:selected{background:" + cluster::gui_ui::mix_(st.surface, st.accent, 0.28) + ";color:" + st.text + ";}"
        "QTreeWidget::item:hover{background:" + cluster::gui_ui::mix_(st.surface, st.accent, 0.12) + ";}"
        "QHeaderView::section{background:" + st.bg + ";color:" + st.muted + ";border:none;border-bottom:1px solid " + st.border + ";padding:4px 6px;}"
        "QPushButton{background:" + st.surface + ";border:1px solid " + st.border + ";border-radius:8px;padding:6px 12px;}"
        "QPushButton:hover{border-color:" + st.accent + ";color:" + st.accent + ";}"
        "QPushButton#risky:hover{border-color:" + st.warn + ";color:" + st.warn + ";}"
        "QLineEdit,QComboBox,QSpinBox{background:" + st.surface + ";border:1px solid " + st.border + ";border-radius:8px;padding:4px 8px;}"
        "QScrollBar:vertical{width:8px;background:transparent;}QScrollBar::handle:vertical{background:" + st.border + ";border-radius:4px;min-height:24px;}"
        "QScrollBar::add-line,QScrollBar::sub-line{height:0;}"));
    QWidget window;
    window.setWindowTitle(cluster::gui_ui::q_(cluster::display_name() + " supervisor"));
    window.resize(1180, 680);
    QVBoxLayout* layout = new QVBoxLayout(&window);
    QLabel* head = new QLabel(&window);
    head->setTextFormat(Qt::RichText);
    layout->addWidget(head);
    QTreeWidget* tree = new QTreeWidget(&window);
    tree->setHeaderLabels({cluster::gui_ui::q_(cluster::display_name()), "kind", "version", "state", "update"});
    tree->setColumnWidth(0, 250);
    tree->setColumnWidth(1, 110);
    tree->setColumnWidth(2, 80);
    tree->setColumnWidth(3, 560);
    tree->setRootIsDecorated(true);
    layout->addWidget(tree, 1);
    QLabel* note = new QLabel(&window);
    note->setWordWrap(true);
    note->setStyleSheet(cluster::gui_ui::q_("color:" + st.accent + ";"));
    layout->addWidget(note);
    QHBoxLayout* row = new QHBoxLayout();
    layout->addLayout(row);
    bool details = false;
    std::vector<cluster::SupAgent> outside;
    std::set<std::string> asked;
    const std::function<std::string(void)> chosen = [tree]() {
        QTreeWidgetItem* item = tree->currentItem();
        while (item != nullptr && item->parent() != nullptr)
            item = item->parent();
        return item == nullptr ? std::string() : item->data(0, Qt::UserRole).toString().toStdString();
    };
    const std::function<QString(const std::string&)> tint = [&st](const std::string& state) {
        return cluster::gui_ui::q_(state == "working" ? st.ok : state == "question" || state == "waiting" ? st.warn : state == "error" ? st.error : state == "background" ? std::string("#a46ad8") : st.muted);
    };
    const std::function<void(void)> draw = [&]() {
        const std::vector<cluster::SupInstance> all = cluster::supervisor_scan();
        outside = cluster::supervisor_agents();
        const std::string installed = cluster::supervisor_installed();
        const cluster::Json web = cluster::supervisor_web_state();
        const std::string keep = chosen();
        head->setText(cluster::gui_ui::q_("<b><span style=\"color:" + st.accent + "\">^_^ " + cluster::display_name() + " supervisor</span></b> <span style=\"color:" + st.muted + "\">" + std::string(CLUSTER_VERSION)
            + (installed != CLUSTER_VERSION ? " (installed " + installed + ")" : "") + " · " + std::to_string(all.size()) + " " + cluster::display_name() + " · " + (details ? "details" : "normal")
            + " (F2) · F1 help</span>  " + (web.value("on", false) ? "<span style=\"color:" + st.ok + "\">web " + cluster::gui_ui::esc_(web.value("url", std::string())).toStdString() + "  code "
            + web.value("pin", std::string()) + "</span>" : "<span style=\"color:" + st.muted + "\">web off</span>")));
        // the list rebuilt: the row chosen (a session, an agent under its group) and the place scrolled to kept, never back to the top
        QTreeWidgetItem* was = tree->currentItem();
        const int wasTop = was == nullptr ? -1 : tree->indexOfTopLevelItem(was->parent() == nullptr ? was : was->parent());
        const int wasChild = was == nullptr || was->parent() == nullptr ? -1 : was->parent()->indexOfChild(was);
        const int scrolledY = tree->verticalScrollBar()->value();
        const int scrolledX = tree->horizontalScrollBar()->value();
        tree->clear();
        for (const cluster::SupInstance& it: all) {
            const std::string face = !it.alive ? "z_z" : it.upgrading ? "^_^" : it.waiting > 0 ? "•_• !" : it.errors > 0 ? "o_o" : it.working > 0 ? ">_<" : it.background > 0 ? ">_< ~" : "-_-";
            const std::string state = !it.alive ? "stopped · " + std::to_string(it.kept) + " session(s) kept" : std::to_string(it.sessions.size()) + " sessions · "
                + std::to_string(it.working) + " working · " + std::to_string(it.idle) + " idle · " + std::to_string(it.waiting) + " waiting for you · "
                + std::to_string(it.background) + " background" + (it.queued > 0 ? " · " + std::to_string(it.queued) + " queued" : "") + (it.web ? " · web on" : "");
            const std::string update = it.upgrading ? "⟳ updating" : it.alive && cluster::version_compare(it.version, installed) < 0 ? "⬆ " + installed : "";
            QTreeWidgetItem* item = new QTreeWidgetItem(tree, {cluster::gui_ui::q_(face + "   " + (it.main ? "◆ " : "◇ ") + it.name), cluster::gui_ui::q_(it.main ? "main" : "independent"), cluster::gui_ui::q_(it.alive ? it.version : "-"),
                cluster::gui_ui::q_(state), cluster::gui_ui::q_(update)});
            item->setData(0, Qt::UserRole, cluster::gui_ui::q_(it.name));
            item->setForeground(0, QColor(cluster::gui_ui::q_(it.main ? st.accent : cluster::gui_ui::mix_(st.accent, st.ok, 0.6))));
            item->setForeground(3, QColor(tint(!it.alive ? "idle" : it.waiting > 0 ? "question" : it.errors > 0 ? "error" : it.working > 0 ? "working" : it.background > 0 ? "background" : "idle")));
            QFont bold = item->font(0);
            bold.setBold(true);
            item->setFont(0, bold);
            if (it.name == keep) tree->setCurrentItem(item);
            if (!details) continue;
            for (const cluster::Json& s: it.sessions) {
                const bool asking = s.value("asking", 0) > 0;
                const std::string sessionState = asking ? "question" : s.value("background", false) ? "background" : s.value("state", std::string());
                std::string line = asking ? std::string("waits for you") : s.value("background", false) ? std::string("idle, its background runs") : s.value("state", std::string());
                if (s.value("queued", 0) > 0) line += " · " + std::to_string(s.value("queued", 0)) + " queued";
                if (s.value("agents", 0) > 0) line += " · " + std::to_string(s.value("agents", 0)) + " agent(s)";
                if (s.value("shells", 0) > 0) line += " · " + std::to_string(s.value("shells", 0)) + " shell(s)";
                if (s.value("keep_warm", false)) line += " · ♨";
                QTreeWidgetItem* child = new QTreeWidgetItem(item, {cluster::gui_ui::q_((s.value("name", std::string()) == "global" ? "◆ " : "") + s.value("name", std::string())), QString(),
                    cluster::gui_ui::q_(s.value("model", std::string())), cluster::gui_ui::q_(line), QString()});
                child->setForeground(3, QColor(tint(sessionState)));
            }
            item->setExpanded(true);
        }
        QTreeWidgetItem* group = new QTreeWidgetItem(tree, {cluster::gui_ui::q_("Other agents on this computer"), QString(), QString(), cluster::gui_ui::q_(outside.empty() ? std::string("none running")
            : std::to_string(outside.size()) + " running · double click: open one in " + cluster::display_name()), QString()});
        group->setForeground(0, QColor(cluster::gui_ui::q_(st.muted)));
        for (std::size_t i = 0; i < outside.size(); ++i) {
            const cluster::SupAgent& a = outside[i];
            QTreeWidgetItem* child = new QTreeWidgetItem(group, {cluster::gui_ui::q_("●  " + a.agent), cluster::gui_ui::q_(cluster::short_path(a.cwd)), cluster::gui_ui::q_("pid " + std::to_string(a.pid)),
                cluster::gui_ui::q_((a.state == "question" ? std::string("waits for you") : a.state == "background" ? std::string("its background runs") : a.state) + " · " + cluster::one_line(a.title, 70)), QString()});
            child->setData(0, Qt::UserRole + 1, static_cast<int>(i) + 1);
            child->setForeground(0, QColor(tint(a.state)));
            child->setForeground(3, QColor(tint(a.state)));
        }
        group->setExpanded(true);
        if (wasTop >= 0 && wasTop < tree->topLevelItemCount()) {
            QTreeWidgetItem* top = tree->topLevelItem(wasTop);
            if (wasChild >= 0 && wasChild < top->childCount()) tree->setCurrentItem(top->child(wasChild));
            else if (tree->currentItem() == nullptr) tree->setCurrentItem(top);
        }
        tree->verticalScrollBar()->setValue(scrolledY);
        tree->horizontalScrollBar()->setValue(scrolledX);
        // a device asking to use the supervisor: its popup, once
        for (const cluster::Json& d: web.value("devices", cluster::Json::array())) {
            const std::string id = d.value("id", std::string());
            if (d.value("state", std::string()) != "waiting" || asked.contains(id)) continue;
            asked.insert(id);
            QMessageBox box(&window);
            box.setWindowTitle("A device asks to use the supervisor");
            box.setText(cluster::gui_ui::q_(d.value("name", std::string("a device")) + " · " + d.value("address", std::string()) + "\n" + cluster::one_line(d.value("agent", std::string()), 160)));
            QPushButton* allow = box.addButton("Allow", QMessageBox::AcceptRole);
            QPushButton* trust = box.addButton("Allow and trust", QMessageBox::AcceptRole);
            box.addButton("Deny", QMessageBox::RejectRole);
            (void)box.exec();
            note->setText(cluster::gui_ui::q_(cluster::supervisor_web_device("approve", id, box.clickedButton() == allow ? "allow" : box.clickedButton() == trust ? "trust" : "deny")));
        }
        if (cluster::version_compare(installed, CLUSTER_VERSION) > 0) { // its own update: run again on the new binary
            (void)::setenv("XCLUSTER_SUPERVISOR", "1", 1);
            cluster::upgrade_request(false);
            application.quit();
        }
    };
    const std::function<void(const std::string&, const std::string&)> act = [&](const std::string& target, const std::string& action) {
        if (target.empty()) return;
        note->setText("…");
        cluster::guarded([&window, note, target, action]() {
            std::string done;
            try {
                done = cluster::supervisor_act(target, action);
            } catch (const std::exception& e) {
                done = e.what();
            }
            QMetaObject::invokeMethod(&window, [note, done]() {note->setText(cluster::gui_ui::q_(done));}, Qt::QueuedConnection);
        }).detach();
    };
    const std::function<bool(const QString&, const QString&)> sure = [&window](const QString& title, const QString& text) {
        return QMessageBox::question(&window, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    };
    const std::function<QPushButton*(const QString&, const std::function<void(void)>&)> button = [&](const QString& label, const std::function<void(void)>& run) {
        QPushButton* b = new QPushButton(label, &window);
        QObject::connect(b, &QPushButton::clicked, &window, run);
        row->addWidget(b);
        return b;
    };
    const std::function<void(void)> openChosen = [&]() {
        if (const QTreeWidgetItem* item = tree->currentItem(); item != nullptr && item->data(0, Qt::UserRole + 1).toInt() > 0) { // an outside agent
            const cluster::SupAgent a = outside[static_cast<std::size_t>(item->data(0, Qt::UserRole + 1).toInt() - 1)];
            // its choices, Cancel the default (Enter / Esc never do an action by mistake)
            QMessageBox box(QMessageBox::Question, cluster::gui_ui::q_(a.agent + " outside " + cluster::display_name()), cluster::gui_ui::q_(a.agent + " · " + cluster::short_path(a.cwd) + "\n" + a.title
                + (a.needs.empty() ? std::string() : "\n\nneeds: " + a.needs)), QMessageBox::NoButton, &window);
            QPushButton* cancel = box.addButton("Cancel", QMessageBox::RejectRole);
            QPushButton* agents = a.agent.starts_with("claude") ? box.addButton(a.state == "question" ? "Reply: Claude Code's agents view" : "Claude Code's agents view",
                QMessageBox::ActionRole) : nullptr;
            QPushButton* copy = a.id.empty() ? nullptr : box.addButton(cluster::gui_ui::q_("Open in " + cluster::display_name() + " (a copy)"), QMessageBox::ActionRole);
            QPushButton* terminal = a.cwd.empty() ? nullptr : box.addButton("A terminal in its folder", QMessageBox::ActionRole);
            QPushButton* folder = a.cwd.empty() ? nullptr : box.addButton("Copy its folder", QMessageBox::ActionRole);
            box.setDefaultButton(cancel);
            box.setEscapeButton(cancel);
            (void)box.exec();
            const QAbstractButton* clicked = box.clickedButton();
            const std::string where = a.cwd.empty() ? cluster::expand_home("~").string() : a.cwd;
            try {
                if (clicked == nullptr || clicked == cancel) return;
                if (clicked == copy) return note->setText(cluster::gui_ui::q_(cluster::supervisor_agent_open(a)));
                if (clicked == folder) {
                    QGuiApplication::clipboard()->setText(cluster::gui_ui::q_(a.cwd));
                    return note->setText(cluster::gui_ui::q_(a.cwd + " copied"));
                }
                if (clicked != agents && clicked != terminal) return;
                const std::string opened = clicked == agents ? cluster::open_terminal_command(where, "claude agents") : cluster::open_terminal(where);
                note->setText(cluster::gui_ui::q_(opened.empty() ? "no terminal emulator found (Interface > Terminal emulator)" : "opened in " + opened));
            } catch (const std::exception& e) {
                note->setText(cluster::gui_ui::q_(e.what()));
            }
            return;
        }
        const std::string target = chosen();
        if (target.empty() || !sure("Open it?", cluster::gui_ui::q_("Open " + target + "? The supervisor closes, its interface opens."))) return;
        open = target;
        application.quit();
    };
    button("Open", openChosen);
    button("Update", [&]() {act(chosen(), "update");});
    button("Update all", [&]() {act("*", "update");});
    button("Force", [&]() {
        if (sure("Force the switch?", cluster::gui_ui::q_("Force the switch of " + chosen() + ": its turns and its background stopped now, then continued by the new version?"))) act(chosen(), "force");
    })->setObjectName("risky");
    button("Force all", [&]() {
        if (sure("Force the switch?", cluster::gui_ui::q_("Force the switch of every " + cluster::display_name() + " that is behind?"))) act("*", "force");
    })->setObjectName("risky");
    button("Stop", [&]() {
        if (sure("Stop it?", cluster::gui_ui::q_("Stop " + chosen() + "? Its terminals / windows closed, its sessions kept."))) act(chosen(), "stop");
    })->setObjectName("risky");
    button("Start", [&]() {act(chosen(), "start");});
    button("Web on / off", [&]() {
        note->setText("…");
        cluster::guarded([&window, note]() {
            const std::string done = cluster::supervisor_web_toggle();
            QMetaObject::invokeMethod(&window, [note, done]() {note->setText(cluster::gui_ui::q_(done));}, Qt::QueuedConnection);
        }).detach();
    });
    const std::function<void(void)> webDialog = [&]() {
        // F9: the settings of its web access (shared by every xcluster, but its port) and its devices
        QDialog dialog(&window);
        dialog.setWindowTitle("Web access of the supervisor");
        dialog.resize(760, 560);
        QVBoxLayout* inside = new QVBoxLayout(&dialog);
        QFormLayout* form = new QFormLayout();
        inside->addLayout(form);
        std::vector<std::pair<cluster::Setting, std::function<std::string(void)>>> fields;
        cluster::Config now;
        now.load();
        for (const cluster::SettingsPage& page: cluster::settings_pages(now))
            for (const cluster::Setting& s: page.settings) {
                if (s.section != "web" || s.kind == cluster::SettingKind::Action || s.key == "port" || s.key == "tty_port" || s.key == "enabled") continue;
                const std::string value = s.value(now);
                QWidget* field = nullptr;
                std::function<std::string(void)> read;
                if (s.kind == cluster::SettingKind::Bool) {
                    QCheckBox* box = new QCheckBox(&dialog);
                    box->setChecked(value == "true");
                    read = [box]() {return std::string(box->isChecked() ? "true" : "false");};
                    field = box;
                } else if (s.kind == cluster::SettingKind::Choice) {
                    QComboBox* box = new QComboBox(&dialog);
                    for (const std::string& c: s.choices)
                        box->addItem(cluster::gui_ui::q_(c));
                    box->setCurrentText(cluster::gui_ui::q_(value));
                    read = [box]() {return box->currentText().toStdString();};
                    field = box;
                } else {
                    QLineEdit* line = new QLineEdit(cluster::gui_ui::q_(value), &dialog);
                    read = [line]() {return line->text().toStdString();};
                    field = line;
                }
                field->setToolTip(cluster::gui_ui::q_(s.description));
                form->addRow(cluster::gui_ui::q_(s.label), field);
                fields.emplace_back(s, read);
            }
        // beyond the LAN: its address, else why not; the router / tailscale asked again
        {
            const cluster::Json web = cluster::supervisor_web_state();
            QLabel* outside = new QLabel(&dialog);
            outside->setWordWrap(true);
            outside->setText(cluster::gui_ui::q_(now.web.remote == "off" || now.web.remote.empty() ? std::string("outside: off (Beyond the LAN)") : "outside (" + now.web.remote + "): "
                + (web.value("remote_ok", false) ? web.value("remote_url", std::string()) : "✗ " + web.value("remote", std::string("not reached")))));
            outside->setStyleSheet(cluster::gui_ui::q_("color:" + (web.value("remote_ok", false) ? st.ok : st.warn) + ";"));
            inside->addWidget(outside);
            QHBoxLayout* remote = new QHBoxLayout();
            inside->addLayout(remote);
            for (const auto &[label, action]: std::vector<std::pair<QString, std::string>>{{"Ask the router / tailscale again", "reopen"}, {"Tailscale up", "tailscale_up"},
                {"Allow tailscale certificates", "tailscale_operator"}}) {
                QPushButton* b = new QPushButton(label, &dialog);
                QObject::connect(b, &QPushButton::clicked, &dialog, [note, action]() {note->setText(cluster::gui_ui::q_(cluster::supervisor_web_service(action)));});
                remote->addWidget(b);
            }
        }
        QLabel* shared = new QLabel(cluster::gui_ui::q_(cluster::display_named("shared by every xcluster of this computer (but its port); the access closed and opened again uses them")), &dialog);
        shared->setStyleSheet(cluster::gui_ui::q_("color:" + st.muted + ";"));
        inside->addWidget(shared);
        QTreeWidget* devices = new QTreeWidget(&dialog);
        devices->setHeaderLabels({"device", "address", "state"});
        devices->setRootIsDecorated(false);
        const cluster::Json web = cluster::supervisor_web_state();
        for (const char* list: {"devices", "trusted", "banned"})
            for (const cluster::Json& d: web.value(list, cluster::Json::array())) {
                QTreeWidgetItem* item = new QTreeWidgetItem(devices, {cluster::gui_ui::q_(d.value("name", std::string("device"))), cluster::gui_ui::q_(d.value("address", std::string())),
                    cluster::gui_ui::q_(std::string(list) == "devices" ? d.value("state", std::string()) : std::string(list) == "trusted" ? std::string("trusted") : std::string("banned"))});
                item->setData(0, Qt::UserRole, cluster::gui_ui::q_(d.value("id", std::string())));
            }
        inside->addWidget(devices, 1);
        QHBoxLayout* acts = new QHBoxLayout();
        inside->addLayout(acts);
        for (const auto &[label, what, answer]: std::vector<std::tuple<QString, std::string, std::string>>{{"Allow", "approve", "allow"}, {"Allow and trust", "approve", "trust"},
            {"Deny", "approve", "deny"}, {"Kick", "kick", ""}, {"Untrust", "untrust", ""}, {"Ban", "ban", ""}, {"Unban", "unban", ""}}) {
            QPushButton* b = new QPushButton(label, &dialog);
            QObject::connect(b, &QPushButton::clicked, &dialog, [devices, note, what, answer]() {
                if (devices->currentItem() == nullptr) return;
                note->setText(cluster::gui_ui::q_(cluster::supervisor_web_device(what, devices->currentItem()->data(0, Qt::UserRole).toString().toStdString(), answer)));
            });
            acts->addWidget(b);
        }
        QDialogButtonBox* box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close, &dialog);
        inside->addWidget(box);
        QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        QObject::connect(box, &QDialogButtonBox::accepted, &dialog, [&]() {
            cluster::Config writing;
            writing.load();
            std::string done;
            for (const auto &[s, read]: fields) {
                const std::string value = read();
                if (value == s.value(writing)) continue;
                const std::string error = cluster::setting_check(s, value);
                if (!error.empty()) {
                    QMessageBox::warning(&dialog, cluster::gui_ui::q_(s.label), cluster::gui_ui::q_(error));
                    return;
                }
                if (const std::string danger = cluster::setting_danger(s, value); !danger.empty() && !sure(cluster::gui_ui::q_(s.label), cluster::gui_ui::q_(danger))) continue;
                (void)cluster::settings_set(writing, "web", s.key, value);
                done += (done.empty() ? "" : ", ") + s.label;
            }
            note->setText(cluster::gui_ui::q_(done.empty() ? std::string("nothing changed") : "saved: " + done + " (the access closed and opened again uses them)"));
            dialog.accept();
        });
        (void)dialog.exec();
    };
    button("Web settings (F9)", webDialog);
    button("Copy the code", [&]() { // the code of its web access, ready to paste in the page
        std::string digits;
        for (const char c: cluster::supervisor_web_state().value("pin", std::string()))
            if (c >= '0' && c <= '9') digits += c;
        if (digits.empty()) return note->setText("no code: the web access is closed (Web on / off opens it)");
        QGuiApplication::clipboard()->setText(cluster::gui_ui::q_(digits));
        note->setText(cluster::gui_ui::q_("code " + digits.substr(0, 3) + " " + digits.substr(3) + " copied"));
    });
    const std::function<void(void)> perfDialog = [&]() {
        // P: the performance of the computer, read again every 1.5 s while it is open
        QDialog dialog(&window);
        dialog.setWindowTitle("Performance of this computer");
        dialog.resize(640, 520);
        QVBoxLayout* inside = new QVBoxLayout(&dialog);
        QLabel* text = new QLabel(&dialog);
        text->setTextFormat(Qt::RichText);
        text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        inside->addWidget(text, 1);
        std::shared_ptr<cluster::SupPerf> meter = std::make_shared<cluster::SupPerf>();
        const std::function<std::string(const std::string&, double, const std::string&)> bar = [&st](const std::string& label, double ratio, const std::string& value) {
            ratio = std::clamp(ratio, 0.0, 1.0);
            const std::string color = ratio > 0.9 ? st.error : ratio > 0.7 ? st.warn : st.ok;
            return "<tr><td style=\"padding-right:12px\">" + label + "</td><td><table cellspacing=0 cellpadding=0 width=260><tr><td width=" + std::to_string(static_cast<int>(ratio * 260))
                + " style=\"background:" + color + "\">&nbsp;</td><td style=\"background:" + st.border + "\">&nbsp;</td></tr></table></td><td style=\"padding-left:12px\">" + value + "</td></tr>";
        };
        const std::function<void(void)> fill = [&]() {
            cluster::supervisor_perf(*meter, cluster::supervisor_scan());
            const cluster::SupPerf& p = *meter;
            const std::function<std::string(double)> gb = [](const double mb) {
                std::ostringstream s;
                s.setf(std::ios::fixed);
                s.precision(1);
                s << mb / 1024.0;
                return s.str();
            };
            std::string html = "<b>" + cluster::gui_ui::esc_(p.cpu).toStdString() + "</b><br><span style=\"color:" + st.muted + "\">" + std::to_string(p.physical) + " cores · " + std::to_string(p.threads)
                + " threads" + (p.mhz > 0 ? " · " + std::to_string(p.mhz) + " MHz" : "") + (p.tempC > 0 ? " · " + std::to_string(static_cast<int>(p.tempC)) + " °C" : "") + "</span><table>";
            html += bar("CPU", p.cpuPercent / 100.0, std::to_string(static_cast<int>(p.cpuPercent)) + " %");
            html += bar("RAM", p.memTotalMb > 0 ? 1.0 - static_cast<double>(p.memAvailMb) / static_cast<double>(p.memTotalMb) : 0,
                gb(static_cast<double>(p.memTotalMb - p.memAvailMb)) + " / " + gb(static_cast<double>(p.memTotalMb)) + " GB");
            if (p.swapTotalMb > 0) html += bar("swap", static_cast<double>(p.swapUsedMb) / static_cast<double>(p.swapTotalMb), gb(static_cast<double>(p.swapUsedMb)) + " / " + gb(static_cast<double>(p.swapTotalMb)) + " GB");
            for (const cluster::SupGpu& g: p.gpus) {
                html += "<tr><td colspan=3><b>" + cluster::gui_ui::esc_(g.name).toStdString() + "</b></td></tr>";
                if (g.vramTotalMb > 0) html += bar("VRAM", g.vramUsedMb >= 0 ? static_cast<double>(g.vramUsedMb) / static_cast<double>(g.vramTotalMb) : 0,
                    (g.vramUsedMb >= 0 ? gb(static_cast<double>(g.vramUsedMb)) : std::string("?")) + " / " + gb(static_cast<double>(g.vramTotalMb)) + " GB");
                if (g.busy >= 0) html += bar("GPU", g.busy / 100.0, std::to_string(static_cast<int>(g.busy)) + " %");
            }
            if (p.diskTotalGb > 0) html += bar("disk", 1.0 - static_cast<double>(p.diskFreeGb) / static_cast<double>(p.diskTotalGb), std::to_string(p.diskTotalGb - p.diskFreeGb) + " / "
                + std::to_string(p.diskTotalGb) + " GB");
            html += "</table><br><span style=\"color:" + st.muted + "\">load " + std::to_string(p.load1).substr(0, 4) + " / " + std::to_string(p.load5).substr(0, 4) + " / "
                + std::to_string(p.load15).substr(0, 4) + " · " + p.power + " · up " + p.uptime + "</span>";
            for (const auto &[core, mb]: p.cores)
                html += "<br><span style=\"color:" + st.muted + "\">" + cluster::gui_ui::esc_(core).toStdString() + ": " + std::to_string(mb) + " MB</span>";
            text->setText(cluster::gui_ui::q_(html));
        };
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, &dialog, fill);
        (void)fill();
        timer.start(1500);
        (void)dialog.exec();
    };
    button("Performance (P)", perfDialog);
    button("Details (F2)", [&]() {
        details = !details;
        draw();
    });
    const std::function<void(void)> help = [&]() {
        QMessageBox::information(&window, "Keys", cluster::gui_ui::q_(cluster::display_named("Enter / double click: open (asked first)\nF2: normal / details (the sessions)\nF9: the web access of the supervisor (settings, devices)\n"
            "P: the performance of the computer\nF1: this help\n\nfaces: >_< working · •_• ! waits for you · >_< ~ background · o_o error · -_- idle · z_z stopped\n"
            "◆ the main xcluster · ◇ an independent instance · ● the agents running outside xcluster (their state in colour)\n\n"
            "Stop and Force are asked again; quitting closes the web access of the supervisor.")));
    };
    for (const auto &[key, run]: std::vector<std::pair<QKeySequence, std::function<void(void)>>>{{QKeySequence(Qt::Key_F1), help}, {QKeySequence(Qt::Key_F9), webDialog},
        {QKeySequence(Qt::Key_P), perfDialog}, {QKeySequence(Qt::Key_Return), openChosen}, {QKeySequence(Qt::Key_F2), [&]() {details = !details; draw();}}}) {
        QShortcut* shortcut = new QShortcut(key, &window);
        QObject::connect(shortcut, &QShortcut::activated, &window, run);
    }
    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, &window, [&]() {openChosen();});
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &window, draw);
    timer.start(1500);
    draw();
    window.show();
    if (const char* shot = std::getenv("XCLUSTER_SCREENSHOT"); shot != nullptr && *shot) // Debug: the window saved, then closed
        QTimer::singleShot(2500, &window, [&window, &application, shot]() {
            (void)window.grab().save(QString::fromUtf8(shot));
            application.quit();
        });
    (void)application.exec();
    (void)cluster::supervisor_web_close_mine(); // quit: its web access never left open
    return 0;
}

/* a key or a click in this window: it is the front-end the user is on (the target of the voice) */
class InputWatch: public QObject {
    private:
        cluster::Manager& _manager;

    public:
        InputWatch(cluster::Manager& manager, QObject* parent): QObject(parent), _manager(manager) {}

        bool eventFilter(QObject* watched, QEvent* event) override
        {
            if (event->type() == QEvent::KeyPress || event->type() == QEvent::MouseButtonPress) this->_manager.noteInput();
            return QObject::eventFilter(watched, event);
        }
};

// what a handler of the window throws: in the debug log, the window goes on (through the loop of Qt: std::terminate, its prompt lost)
class GuardedApplication: public QApplication {
    public:
        using QApplication::QApplication;

        bool notify(QObject* receiver, QEvent* event) override
        {
            try {
                return QApplication::notify(receiver, event);
            } catch (const std::exception& e) {
                cluster::debug("render", std::string("a handler of the window failed: ") + e.what());
            }
            return false;
        }
};

_cold int cluster::run_gui(cluster::App& app)
{
    int argc = 1;
    char name[] = "xcluster";
    char* argv[] = {name, nullptr};
    // named before the application exists: registered once with the portal under this id (named after: a second
    // registration refused, "Connection already associated with an application ID")
    QApplication::setApplicationName("xcluster");
    QGuiApplication::setDesktopFileName("xcluster"); // the dock: its .desktop and its icon
    GuardedApplication application(argc, argv);
    cluster::debug("render", "window: Qt " + std::string(qVersion()) + " on " + QGuiApplication::platformName().toStdString() + ", scale "
        + std::to_string(application.devicePixelRatio()).substr(0, 4) + ", " + (app.options.values.contains("ttymode") || app.config.guiMode == "tty" ? "terminal mode" : "gui mode"));
    if (app.options.values.contains("ttymode") || app.config.guiMode == "tty") {
        // the terminal mode: the terminal interface in a pty fills the window (this process stays the core of the sessions)
        QMainWindow shell;
        shell.setWindowTitle(cluster::gui_ui::q_(cluster::display_name() + " · terminal"));
        cluster::gui_ui::TermView* term = new cluster::gui_ui::TermView(&shell);
        shell.setCentralWidget(term);
        shell.resize(1180, 740);
        shell.show();
        term->setFocus();
        if (const char* screenshot = std::getenv("XCLUSTER_SCREENSHOT"); screenshot && *screenshot) {
            const QString path = screenshot;
            QTimer::singleShot(4000, &shell, [&shell, path]() {
                shell.grab().save(path);
                QApplication::quit();
            });
        }
        QTimer* watch = new QTimer(&shell);
        QObject::connect(watch, &QTimer::timeout, &shell, [term, &shell]() {if (!term->alive()) shell.close();}); // the terminal quit: the window too
        watch->start(500);
        return application.exec();
    }
    cluster::gui_ui::Window window(app);
    window.show();
    // tests: a picture of the window after a moment (XCLUSTER_GUI_SHOT=<file.png>)
    if (const char* shot = std::getenv("XCLUSTER_GUI_SHOT"); shot != nullptr && *shot != '\0') {
        const std::string path = shot;
        QTimer::singleShot(4000, &window, [&window, path]() {(void)window.grab().save(cluster::gui_ui::q_(path));});
    }
    // the end of a prompt of the global session is notified only when the window is not the active one
    app.manager->setFocused(QGuiApplication::applicationState() == Qt::ApplicationActive);
    QObject::connect(&application, &QGuiApplication::applicationStateChanged, [&app](const Qt::ApplicationState state) {
        app.manager->setFocused(state == Qt::ApplicationActive);
    });
    application.installEventFilter(new InputWatch(*app.manager, &application));
    if (app.askRestore) {
        const std::vector<cluster::SessionSpec> previous = app.manager->previous();
        std::string list;
        for (const cluster::SessionSpec& spec: previous)
            list += "\n  " + spec.name + "  (" + spec.backend + ", " + cluster::short_path(spec.cwd) + ")";
        QMessageBox box(QMessageBox::Question, cluster::gui_ui::q_(cluster::display_name()), cluster::gui_ui::q_("Restore the previous run?" + list + "\n  global session: its conversation\n\nNo: start new (the sessions to the trash "
            + std::to_string(app.manager->config().trashDays) + " days, a new global conversation).\nQuit: asked again at the next start."),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Close, &window);
        box.button(QMessageBox::Close)->setText("Quit");
        box.setDefaultButton(QMessageBox::Yes);
        box.setEscapeButton(QMessageBox::Yes); // closed: everything kept
        const int answer = box.exec();
        if (answer == QMessageBox::Close || cluster::quit_requested()) return 0; // out without answering: the previous run kept
        app.manager->answerRestore(answer == QMessageBox::Yes);
        window.refresh(true);
    }
    if (app.askMachine != 0 && !std::getenv("XCLUSTER_SCREENSHOT")) window.askMachine(app.askMachine);
    if (cluster::quit_requested()) return 0; // a quit signal during a question at start: out (the window already closed)
    // Debug: XCLUSTER_SCREENSHOT=<file.png> saves the window after 3 s then quits (with QT_QPA_PLATFORM=offscreen)
    const char* screenshot = std::getenv("XCLUSTER_SCREENSHOT");
    if (screenshot && *screenshot) {
        const QString path = screenshot;
        if (std::getenv("XCLUSTER_SCREENSHOT_SETTINGS")) QTimer::singleShot(1000, &window, [&window]() {window.settings();});
        if (std::getenv("XCLUSTER_SCREENSHOT_TASKS")) QTimer::singleShot(600, &window, [&window]() {window.showTasks();});
        if (const char* typed = std::getenv("XCLUSTER_SCREENSHOT_TYPE")) QTimer::singleShot(1500, &window, [&window, typed]() {
            window.input->setText(typed); // debug: text typed in the prompt (completion list shown; XCLUSTER_SCREENSHOT_SEND: sent)
            window.input->refreshCompletion();
            if (std::getenv("XCLUSTER_SCREENSHOT_SEND")) window.send();
        });
        if (const char* keys = std::getenv("XCLUSTER_SCREENSHOT_KEYS")) QTimer::singleShot(1500, &window, [&window, keys]() {
            // debug: keys pressed in the prompt one by one - \x01 Left, \n Shift+Enter, \x02 the text up to \x03 pasted (Ctrl+V of the
            // clipboard of this window, offscreen); XCLUSTER_SCREENSHOT_SEND: sent
            const QString all = QString::fromUtf8(keys);
            const std::function<void(const int, const Qt::KeyboardModifiers, const QString&)> press = [&window](const int key, const Qt::KeyboardModifiers mods, const QString& text) {
                QKeyEvent event(QEvent::KeyPress, key, mods, text);
                QApplication::sendEvent(window.input, &event);
            };
            for (qsizetype i = 0; i < all.size(); ++i) {
                if (all[i] == QChar(1)) {
                    press(Qt::Key_Left, Qt::NoModifier, QString());
                } else if (all[i] == QChar('\n')) {
                    press(Qt::Key_Return, Qt::ShiftModifier, QString());
                } else if (all[i] == QChar(2)) {
                    const qsizetype end = all.indexOf(QChar(3), i);
                    QApplication::clipboard()->setText(all.mid(i + 1, end - i - 1));
                    press(Qt::Key_V, Qt::ControlModifier, QString());
                    i = end < 0 ? all.size() : end;
                } else {
                    const qsizetype size = all[i].isHighSurrogate() ? 2 : 1;
                    press(0, Qt::NoModifier, all.mid(i, size));
                    i += size - 1;
                }
            }
            if (std::getenv("XCLUSTER_SCREENSHOT_SEND")) window.send();
        });
        QTimer* done = new QTimer(&window);
        QObject::connect(done, &QTimer::timeout, &window, [&window, path]() {
            if (QApplication::activeModalWidget() != nullptr) return; // a dialog being shot (the settings): after it
            window.refresh(true);
            window.grab().save(path);
            QApplication::quit();
        });
        QTimer::singleShot(3000, done, [done]() {done->start(300);});
    }
    return QApplication::exec();
}

_cold int cluster::gui_pdf(const std::string& page, const std::string& out)
{
    // a page printed to a PDF (the token statistics), no window: its own application, offscreen
    (void)::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    int argc = 1;
    char name[] = "xcluster";
    char* argv[] = {name, nullptr};
    QGuiApplication application(argc, argv);
    std::ifstream file(page, std::ios::binary);
    if (!file) return 1;
    const std::string html((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    QTextDocument document;
    document.setDefaultFont(QFont("Noto Sans", 9));
    document.setHtml(cluster::gui_ui::q_(html));
    QPdfWriter writer(cluster::gui_ui::q_(out));
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(14, 14, 14, 14), QPageLayout::Millimeter);
    writer.setTitle(cluster::gui_ui::q_("xcluster - token statistics"));
    document.print(&writer);
    return 0;
}
