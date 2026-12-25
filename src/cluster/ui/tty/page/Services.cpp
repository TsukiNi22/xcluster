/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Services.cpp

File Description:
##  Terminal front-end: the services of the settings, the scan of the computer
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

std::optional<cluster::MachineProgress> cluster::tty_ui::TtyUi::scanShown_(void) const
{
    // the box of the scan: while it runs, then 4 s (unless closed)
    const std::optional<std::pair<cluster::MachineProgress, std::int64_t>> scan = this->_manager.machineProgress();
    if (!scan || scan->first.id == this->_scanHidden) return std::nullopt;
    const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (scan->second != 0 && now - scan->second > 4000) return std::nullopt;
    return scan->first;
}

ftxui::Element cluster::tty_ui::TtyUi::scanBox_(const cluster::MachineProgress& p) const
{
    // the steps checked, the bar, the last lines done, the one running, the next one
    const Theme& t = this->_theme;
    // the steps on rows of 4, each one in a cell of its own (never glued to the one before)
    ftxui::Elements rows;
    ftxui::Elements row;
    for (const auto &[name, state]: p.steps) {
        const std::string mark = state == 2 ? "✓ " : state == 1 ? "◌ " : "· ";
        row.push_back(ftxui::text(" " + mark + name) | ftxui::color(state == 2 ? t.ok : state == 1 ? t.accent : t.muted) | (state == 1 ? ftxui::bold : ftxui::nothing)
            | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 21));
        if (row.size() == 4) {
            rows.push_back(ftxui::hbox(std::move(row)));
            row.clear();
        }
    }
    if (!row.empty()) rows.push_back(ftxui::hbox(std::move(row)));
    ftxui::Elements lines = {
        ftxui::hbox({ftxui::text(p.done ? " This computer mapped" : " Mapping this computer") | ftxui::bold | ftxui::color(p.done ? t.ok : t.text), ftxui::filler(),
            ftxui::text(std::to_string(static_cast<int>(p.fraction * 100)) + "% ") | ftxui::color(t.accent)}),
        ftxui::hbox({ftxui::text(" "), ftxui::gauge(static_cast<float>(p.fraction)) | ftxui::color(p.done ? t.ok : t.accent) | ftxui::flex, ftxui::text(" ")}),
        ftxui::text(""), ftxui::vbox(std::move(rows)), ftxui::text("")};
    for (const std::string& line: p.log)
        lines.push_back(ftxui::text(" ✓ " + cluster::one_line(line, 80)) | ftxui::color(t.ok));
    if (!p.now.empty()) lines.push_back(ftxui::text(" ◌ " + cluster::one_line(p.now, 80)) | ftxui::color(t.text));
    if (!p.next.empty()) lines.push_back(ftxui::text(" · next: " + p.next) | ftxui::color(t.muted) | ftxui::dim);
    lines.push_back(ftxui::text(""));
    lines.push_back(ftxui::text(p.done ? " Esc: close" : " Esc: hide (the scan goes on)") | ftxui::color(t.muted) | ftxui::dim);
    return ftxui::vbox(std::move(lines)) | ftxui::borderRounded | ftxui::color(t.border) | ftxui::bgcolor(t.surface)
        | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 88) | ftxui::clear_under | ftxui::center;
}

ftxui::Element cluster::tty_ui::TtyUi::failureBox_(const std::vector<cluster::Failure>& failed)
{
    // what the user did, where it failed, its error; OK (Enter, the default) / Retry (r) / its third choice (u), clickable
    const Theme& t = this->_theme;
    const cluster::Failure& f = failed.front();
    const std::string id = f.id;
    ftxui::Elements lines = {
        ftxui::hbox({ftxui::text(" ✗ ") | ftxui::bold | ftxui::color(t.error), ftxui::paragraph(f.action + " failed") | ftxui::bold | ftxui::color(t.text) | ftxui::flex,
            failed.size() > 1 ? ftxui::text(" +" + std::to_string(failed.size() - 1) + " more ") | ftxui::color(t.muted) : ftxui::text("")}),
        ftxui::text(""),
        ftxui::hbox({ftxui::text("   source  ") | ftxui::color(t.muted), ftxui::paragraph(f.source) | ftxui::color(t.text) | ftxui::flex}),
        ftxui::hbox({ftxui::text("   error   ") | ftxui::color(t.muted), ftxui::paragraph(f.error) | ftxui::color(t.error) | ftxui::flex}),
        ftxui::text("")};
    ftxui::Elements buttons = {ftxui::text("   "), this->tap_(ftxui::text(" [Enter] OK ") | ftxui::bold | ftxui::color(t.bg) | ftxui::bgcolor(t.accent), 9,
        [this, id]() {this->_manager.failureAnswer(id, false);})};
    if (f.retry) {
        buttons.push_back(ftxui::text("   "));
        buttons.push_back(this->tap_(ftxui::text(" [r] Retry ") | ftxui::bold | ftxui::color(t.warn), 9, [this, id]() {this->_manager.failureAnswer(id, true);}));
    }
    if (!f.other.empty()) { // a third choice (a free port...): u
        const std::string label = " [u] " + f.other + " ";
        buttons.push_back(ftxui::text("   "));
        buttons.push_back(this->tap_(ftxui::text(label) | ftxui::bold | ftxui::color(t.accent), static_cast<int>(label.size()),
            [this, id]() {this->_manager.failureAnswer(id, std::string("other"));}));
    }
    lines.push_back(ftxui::hbox(std::move(buttons)));
    return ftxui::vbox(std::move(lines)) | ftxui::borderRounded | ftxui::color(t.error) | ftxui::bgcolor(t.surface) | ftxui::clear_under
        | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 88) | ftxui::center;
}

ftxui::Element cluster::tty_ui::TtyUi::progressBox_(const cluster::Progress& p) const
{
    // its title and a spinner (its time), what it does now, its last lines greyed under it
    const Theme& t = this->_theme;
    static const char* spinner[] = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
    const std::int64_t now = cluster::now_ms();
    const std::int64_t took = ((p.done ? p.ended : now) - p.started) / 1000;
    const std::string mark = p.done ? (p.ok ? "✓" : "✗") : spinner[(now / 90) % 10];
    ftxui::Elements lines = {ftxui::hbox({ftxui::text(" " + mark + " ") | ftxui::bold | ftxui::color(p.done ? (p.ok ? t.ok : t.error) : t.accent),
        ftxui::text(p.title) | ftxui::bold | ftxui::color(t.text), ftxui::filler(), ftxui::text(std::to_string(took) + "s ") | ftxui::color(t.muted)}), ftxui::text("")};
    if (!p.now.empty()) lines.push_back(ftxui::paragraph(" " + (p.done ? "" : std::string("◌ ")) + p.now) | ftxui::color(p.done ? (p.ok ? t.ok : t.error) : t.text));
    if (!p.done && p.percent >= 0)
        lines.push_back(ftxui::hbox({ftxui::text(" "), ftxui::gauge(static_cast<float>(p.percent) / 100.0F) | ftxui::flex | ftxui::color(t.accent),
            ftxui::text(" " + std::to_string(p.percent) + "% ") | ftxui::color(t.muted)}));
    for (const std::string& line: p.log)
        lines.push_back(ftxui::text("   " + cluster::one_line(line, 80)) | ftxui::color(t.muted) | ftxui::dim);
    lines.push_back(ftxui::text(""));
    lines.push_back(ftxui::text(p.done ? " Esc: close" : " Esc: hide (it goes on)") | ftxui::color(t.muted) | ftxui::dim);
    return ftxui::vbox(std::move(lines)) | ftxui::borderRounded | ftxui::color(t.border) | ftxui::bgcolor(t.surface) | ftxui::clear_under
        | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 88) | ftxui::center;
}

std::string cluster::tty_ui::TtyUi::programRefused_(void) const // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    // why the terminal page, its shell off, starts no program of this computer ("": it may): an editor is a shell (:!cmd, :w ~/.bashrc), whatever its name;
    // a viewer, a file manager: a program of the desktop of the computer, on what a device names
    return this->_webTty && !this->_manager.config().web.shell ? "the shell from the page is off (settings of the computer: Web > Shell from the page)" : "";
}

std::string cluster::tty_ui::TtyUi::servicesSetting_(const std::string& key) const
{
    // [services] refresh / delay, their change not saved yet taken
    for (const cluster::SettingsPage& page: this->_pages)
        for (const cluster::Setting& setting: page.settings)
            if (setting.section == "services" && setting.key == key) return this->settingValue_(setting);
    return "";
}

void cluster::tty_ui::TtyUi::servicesRead_(const bool force)
{
    // live: when the core changes (0.3 s at most), else every 0.5 s (its slow parts kept Delay s by the core); interval:
    // every Delay s; manual: R and after each action; read by the worker (the screen never waits)
    if (this->_servicesReading) return;
    const std::string mode = this->servicesSetting_("refresh");
    const std::int64_t delay = static_cast<std::int64_t>(std::max(1, std::atoi(this->servicesSetting_("delay").c_str()))) * 1000;
    const std::int64_t now = cluster::now_ms();
    const std::uint64_t version = this->_manager.version();
    const bool due = force || this->_services.is_null() || this->_servicesAt == 0
        || (mode == "live" && ((version != this->_servicesSeen && now - this->_servicesAt >= 300) || now - this->_servicesAt >= 500))
        || (mode == "interval" && now - this->_servicesAt >= delay);
    if (!due) return;
    this->_servicesReading = true;
    this->_servicesSeen = version;
    this->_worker.push([this]() {
        cluster::Json got;
        try {
            got = cluster::services(this->_manager);
        } catch (const utils::exception::IException& e) {
            got = {{"error", e.info()}};
        }
        this->_screen.Post([this, got]() {
            this->_services = got.is_object() ? cluster::json_clean(got) : cluster::Json::object(); // nothing told: an empty one, drawn
            this->_servicesAt = cluster::now_ms();
            this->_servicesReading = false;
        });
        this->_screen.PostEvent(ftxui::Event::Custom);
    });
}

void cluster::tty_ui::TtyUi::svcRun_(const std::string& name, const std::string& action, const std::string& label)
{
    if (this->_webTty && !cluster::web_may(this->_manager.config(), "services")) {
        this->_note = "read only from the web page: the computer allows it (Web > Settings from the page: services)";
        return;
    }
    if (cluster::service_asks(action)) { // a text first (a name): the field under its card
        this->_svcAskName = name;
        this->_svcAskAction = cluster::service_ask_action(action);
        this->_svcAskLabel = label;
        this->_svcAskQuestion = cluster::service_ask_question(action);
        this->_svcAskInput.clear();
        this->_note.clear();
        return;
    }
    // the core, a removal: y / n first; run by the worker (its popup), its result in the note, read again after
    if (cluster::service_risky(name, action) && this->_svcConfirm != name + "|" + action) {
        this->_svcConfirm = name + "|" + action + "|" + label;
        this->_note = "svc_confirm";
        return;
    }
    this->_svcConfirm.clear();
    this->_note = label + "…";
    this->_worker.push([this, name, action]() {
        std::string message;
        bool failed = false;
        try {
            message = cluster::service_act(this->_manager, name, action);
        } catch (const utils::exception::IException& e) {
            message = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
            failed = true;
        }
        this->_screen.Post([this, name, message, failed]() {
            this->_note = (failed ? "✗ " : "") + message;
            this->_servicesAt = 0; // read again
            if (name == "profiles" || name.starts_with("profile:")) { // a profile added, renamed, gone: its rows again
                this->_pages = cluster::settings_pages(this->_manager.config());
                this->_page = std::clamp(this->_page, 0, static_cast<int>(this->_pages.size()) - 1);
                this->_item = std::clamp(this->_item, 0, std::max(0, static_cast<int>(this->_pages[static_cast<std::size_t>(this->_page)].settings.size()) - 1));
            }
        });
        this->_screen.PostEvent(ftxui::Event::Custom);
    });
}

ftxui::Elements cluster::tty_ui::TtyUi::svcCard_(const std::string& name, const bool selected, const int index, const int clip)
{
    // its details, its journal greyed, what the voice hears now; its buttons (the one chosen lit when it is chosen)
    const Theme& t = this->_theme;
    ftxui::Elements out;
    for (const cluster::ServiceLine& l: cluster::service_lines(name, this->_services)) {
        const ftxui::Color color = l.kind == "error" ? t.error : l.kind == "ok" ? t.ok : l.kind == "warn" ? t.warn : l.kind == "heard" ? t.accent : l.kind == "text" ? t.text
            : t.muted;
        out.push_back(ftxui::hbox({ftxui::text("      "), l.kind == "log" ? ftxui::text(cluster::one_line(l.text, 110)) | ftxui::color(color) | ftxui::dim
            : ftxui::paragraph(l.text) | ftxui::color(color) | ftxui::flex}));
    }
    ftxui::Elements buttons = {ftxui::text("      ")};
    const std::vector<std::pair<std::string, std::string>> list = this->svcButtons_(name);
    for (std::size_t b = 0; b < list.size(); ++b) {
        const bool lit = selected && static_cast<int>(b) == this->_svcButton;
        const std::string label = list[b].first;
        const std::string action = list[b].second;
        const int button = static_cast<int>(b);
        buttons.push_back(this->tap_(ftxui::text(" " + label + " ") | (lit ? ftxui::color(t.bg) | ftxui::bgcolor(t.accent) | ftxui::bold : ftxui::color(t.accent)), 2,
            [this, name, action, label, index, button]() {
                this->_item = index;
                this->_svcButton = button;
                this->svcRun_(name, action, label);
            }, clip));
        buttons.push_back(ftxui::text(" "));
    }
    out.push_back(ftxui::hbox(std::move(buttons)));
    if (this->_svcAskName == name) // the text its button asked
        out.push_back(ftxui::hbox({ftxui::text("      " + this->_svcAskQuestion + " › ") | ftxui::color(t.accent) | ftxui::bold,
            this->lineView_(this->_svcAskInput, 50, 1), ftxui::text("  Enter · Esc") | ftxui::color(t.muted)}));
    out.push_back(ftxui::text(""));
    return out;
}
