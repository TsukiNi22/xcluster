/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Settings.cpp

File Description:
##  Terminal front-end: the settings page
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

void cluster::tty_ui::TtyUi::profileNext_(const bool save)
{
    // the answer kept (config.toml [user]), the next question; after the last one: the scan. The terminal page writes nothing of it (the editor of the
    // user is one of its answers, its notes are read by the global session): the computer is mapped from the computer only
    if (save && !this->_webTty) {
        try {
            (void)cluster::settings_set(this->_manager.config(), "user", this->_questions[this->_question].key, cluster::trim(this->_answer));
        } catch (const utils::exception::IException& e) {
            this->status_(e.info(), true);
        }
    }
    if (++this->_question < this->_questions.size()) {
        this->_answer = this->_questions[this->_question].value;
        return;
    }
    (void)this->_manager.config().reload();
    this->_manager.scanMachine();
    this->status_("mapping this computer…");
    this->_mode = this->_machineReturn == Mode::Machine || this->_machineReturn == Mode::Profile ? Mode::Normal : this->_machineReturn;
}

void cluster::tty_ui::TtyUi::settingsBack_(void)
{
    // back to the settings left for a popup or another screen: their page, their line (found again by its key: the lines may have
    // changed, an account logged in), the changes not saved kept
    const cluster::SettingsPage& left = this->_pages[static_cast<std::size_t>(std::clamp(this->_page, 0, std::max(0, static_cast<int>(this->_pages.size()) - 1)))];
    const bool had = this->_item >= 0 && this->_item < static_cast<int>(left.settings.size());
    const std::string section = had ? left.settings[static_cast<std::size_t>(this->_item)].section : std::string();
    const std::string key = had ? left.settings[static_cast<std::size_t>(this->_item)].key : std::string();
    this->_pages = cluster::settings_pages(this->_manager.config()); // their counts, their accounts read again
    this->_page = std::clamp(this->_page, 0, std::max(0, static_cast<int>(this->_pages.size()) - 1));
    const std::vector<cluster::Setting>& lines = this->_pages[static_cast<std::size_t>(this->_page)].settings;
    const auto found = std::find_if(lines.begin(), lines.end(), [&section, &key](const cluster::Setting& s) {return s.section == section && s.key == key;});
    this->_item = found != lines.end() ? static_cast<int>(found - lines.begin()) : std::clamp(this->_item - 1, 0, std::max(0, static_cast<int>(lines.size()) - 1)); // gone: the one above
    if (this->_finding) { // its hits point into the pages read again
        this->_hits = cluster::settings_search(this->_pages, this->_find);
        this->_findHit = std::clamp(this->_findHit, 0, std::max(0, static_cast<int>(this->_hits.size()) - 1));
    }
    this->_mode = Mode::Settings;
}

bool cluster::tty_ui::TtyUi::overSettings_(void) const
{
    // a popup opened from the settings: drawn over them
    switch (this->_mode) {
        case Mode::Message:
            return this->_messageReturn == Mode::Settings;
        case Mode::Prompt:
            return this->_promptReturn == Mode::Settings;
        case Mode::Machine:
        case Mode::Profile:
            return this->_machineReturn == Mode::Settings;
        default:
            return false;
    }
}

/* settings page */
void cluster::tty_ui::TtyUi::openSettingsAt_(const std::string& where)
{
    // a setting found (the palette, a search): its page, on it
    this->openSettings_();
    for (std::size_t p = 0; p < this->_pages.size(); ++p)
        for (std::size_t i = 0; i < this->_pages[p].settings.size(); ++i)
            if (this->_pages[p].settings[i].section + "." + this->_pages[p].settings[i].key == where) {
                this->_page = static_cast<int>(p);
                this->_item = static_cast<int>(i);
            }
}

void cluster::tty_ui::TtyUi::handOver_(const std::string& command)
{
    // a program that needs a terminal (vim, less, top, ssh...): the interface leaves the screen, the program has the terminal until it ends, then it is back
    if (const std::string why = this->programRefused_(); !why.empty()) {
        this->status_(why, true);
        return;
    }
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active);
    const std::string cwd = snap ? cluster::expand_home(snap->spec.cwd).string() : std::filesystem::current_path().string();
    const char* env = std::getenv("SHELL");
    int code = -1;
    this->_screen.WithRestoredIO([&]() {
        utils::encapsulation::Process process;
        try {
            (void)process.spawn("env", {"-C", cwd, env != nullptr ? env : "/bin/sh", "-c", command});
            const utils::encapsulation::Status status = process.wait();
            code = status.exited ? status.code : -1;
        } catch (const utils::exception::IException& e) {
            std::cerr << e.info() << std::endl;
        }
    })();
    this->status_("exit " + std::to_string(code) + " · " + cluster::one_line(command, 50), code != 0);
}

void cluster::tty_ui::TtyUi::openSettings_(void)
{
    // reopened on the page and the line they were left on (closed, saved or not)
    this->_manager.refreshAccounts();
    this->_pages = cluster::settings_pages(this->_manager.config());
    this->_page = this->_page >= 0 && this->_page < static_cast<int>(this->_pages.size()) ? this->_page : 0;
    const int lines = static_cast<int>(this->_pages[static_cast<std::size_t>(this->_page)].settings.size());
    this->_item = this->_item >= 0 && this->_item < lines ? this->_item : 0;
    this->_finding = false;
    this->_editing = false;
    this->_note.clear();
    this->_changes.clear();
    this->_mode = Mode::Settings;
}

std::string cluster::tty_ui::TtyUi::settingValue_(const cluster::Setting& setting) const
{
    auto it = this->_changes.find({setting.section, setting.key});
    return it != this->_changes.end() ? it->second.second : setting.value(this->_manager.config());
}

bool cluster::tty_ui::TtyUi::setSetting_(const cluster::Setting& setting, const std::string& value)
{
    if (this->webReadOnly_(setting.section, setting.key)) {
        this->_note = WEB_READ_ONLY;
        return false;
    }
    const std::string error = cluster::setting_check(setting, value);
    if (!error.empty()) {
        this->_note = setting.label + ": " + error;
        return false;
    }
    if (value == setting.value(this->_manager.config())) this->_changes.erase({setting.section, setting.key});
    else this->_changes[{setting.section, setting.key}] = {setting, value}; // a dangerous one: asked at the save
    this->_note.clear();
    return true;
}

std::vector<std::pair<std::pair<cluster::Setting, std::string>, cluster::Requirement>> cluster::tty_ui::TtyUi::missing_(void)
{
    // the changes whose value needs something missing: listed in the popup of the save
    std::vector<std::pair<std::pair<cluster::Setting, std::string>, cluster::Requirement>> out;
    for (const auto &[where, change]: this->_changes)
        if (const cluster::Requirement need = cluster::setting_requirement(this->_manager, change.first, change.second); !need.problem.empty())
            out.push_back({change, need});
    return out;
}

void cluster::tty_ui::TtyUi::install_(const std::string& package)
{
    if (this->_webTty) {
        this->_note = "installed from the computer only";
        return;
    }
    // a desktop: the password window and its popup here (the interface stays); else in the terminal (sudo asks its
    // password there), the interface back after
    if ((std::getenv("WAYLAND_DISPLAY") != nullptr || std::getenv("DISPLAY") != nullptr) && cluster::has_command("pkexec")) {
        this->_worker.push([this, package]() {
            const std::string error = cluster::install_package(package, &this->_manager);
            this->post_([this, package, error]() {this->_note = error.empty() ? package + " installed" : error;});
            this->_screen.PostEvent(ftxui::Event::Custom);
        });
        this->_note = "installing " + package + "…";
        return;
    }
    const std::vector<std::string> command = cluster::install_command(package);
    if (command.empty()) {
        this->_note = "no package manager known here: install " + package + " yourself";
        return;
    }
    std::string line = "sudo";
    for (const std::string& part: command)
        line += " " + part;
    int code = 0;
    this->_screen.WithRestoredIO([&]() {
        std::cout << "\n  " << cluster::display_name() << ": installing " << package << " (" << line << ")\n\n" << std::flush;
        code = std::system(line.c_str());
        std::cout << "\n  " << (code == 0 ? "installed" : "not installed") << ": back in " << cluster::display_name() << "…" << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
    })();
    this->_note = code == 0 ? package + " installed" : package + " not installed (exit " + std::to_string(code) + ")";
}

std::vector<std::pair<cluster::Setting, std::string>> cluster::tty_ui::TtyUi::dangerous_(void) const
{
    // the changes to a dangerous value: listed in the popup of the save
    std::vector<std::pair<cluster::Setting, std::string>> out;
    for (const auto &[where, change]: this->_changes)
        if (!cluster::setting_danger(change.first, change.second).empty()) out.push_back(change);
    return out;
}

void cluster::tty_ui::TtyUi::saveSettings_(const bool exit)
{
    if (!this->_dangerOk && (!this->dangerous_().empty() || !this->missing_().empty())) { // asked first: all of them in one popup
        this->_saveExit = exit;
        this->_note = "danger_save";
        return;
    }
    if (!this->_changes.empty()) {
        try {
            cluster::settings_write(this->_manager.config(), this->_changes);
        } catch (const utils::exception::IException& e) {
            this->_note = std::string("not saved: ") + e.info();
            (void)this->_manager.fail("Save the settings", this->_manager.config().path().string(), e.info());
            return;
        }
        // the live choices of layout / style follow the saved ones
        for (const char* key: {"layout", "style", "vim", "group_by_category"})
            if (this->_changes.contains({"ui", key})) this->_manager.setUi(key, this->_changes.at({"ui", key}).second);
        bool restart = false;
        for (const auto &[where, change]: this->_changes)
            restart |= change.first.restart;
        (void)this->_manager.config().reload();
        this->theme_();
        this->status_(std::to_string(this->_changes.size()) + " setting(s) saved" + (restart ? " (some at the next start)" : ""));
        this->_note = std::to_string(this->_changes.size()) + " setting(s) saved" + (restart ? " (some at the next start)" : "");
    } else {
        this->_note = "nothing to save";
    }
    this->_changes.clear();
    if (exit) this->_mode = Mode::Normal;
}

std::map<std::string, std::string> cluster::tty_ui::TtyUi::keysNow_(void) const
{
    // every action and its keys as the settings show them (the changes not saved yet, the field being typed)
    std::map<std::string, std::string> keys = this->_manager.config().keys;
    for (const auto &[where, change]: this->_changes)
        if (where.first == "keys") keys[where.second] = change.second;
    if (this->_editing && this->_page >= 0 && this->_page < static_cast<int>(this->_pages.size())) {
        const cluster::SettingsPage& page = this->_pages[static_cast<std::size_t>(this->_page)];
        if (this->_item >= 0 && this->_item < static_cast<int>(page.settings.size()) && page.settings[static_cast<std::size_t>(this->_item)].section == "keys")
            keys[page.settings[static_cast<std::size_t>(this->_item)].key] = this->_edit;
    }
    return keys;
}

ftxui::Element cluster::tty_ui::TtyUi::keysValue_(const cluster::Setting& setting, const std::string& value, const bool typed, const bool selected) const
{
    // a value between brackets; in the Keys page the alternatives that are no key shown in red, the ones another action has too in the
    // warning colour (the others as usual)
    const Theme& t = this->_theme;
    const ftxui::Decorator normal = selected ? ftxui::color(t.bg) | ftxui::bgcolor(t.accent) : ftxui::color(t.text);
    const std::vector<std::string> bad = cluster::setting_invalid_parts(setting, value);
    std::vector<std::string> twice;
    if (setting.section == "keys")
        for (const auto &[key, others]: cluster::setting_key_clashes(this->keysNow_(), setting.key))
            twice.push_back(key);
    if (bad.empty() && twice.empty()) return ftxui::text((typed ? "[" : " ") + cluster::one_line(value, 60) + (typed ? "]" : " ")) | normal | ftxui::bold;
    ftxui::Elements parts = {ftxui::text("[") | normal | ftxui::bold};
    const std::vector<std::string> items = cluster::split(value, '|');
    for (std::size_t i = 0; i < items.size(); ++i) {
        const bool invalid = std::find(bad.begin(), bad.end(), cluster::trim(items[i])) != bad.end();
        const bool used = std::find(twice.begin(), twice.end(), cluster::trim(items[i])) != twice.end();
        if (i > 0) parts.push_back(ftxui::text("|") | normal | ftxui::bold);
        parts.push_back(ftxui::text(items[i]) | (invalid ? ftxui::color(t.error) | ftxui::bgcolor(t.bg) | ftxui::bold | ftxui::underlined
            : used ? ftxui::color(t.warn) | ftxui::bgcolor(t.bg) | ftxui::bold : normal | ftxui::bold));
    }
    parts.push_back(ftxui::text("]") | normal | ftxui::bold);
    return ftxui::hbox(std::move(parts));
}

ftxui::Element cluster::tty_ui::TtyUi::settings_(const ftxui::Dimensions& size)
{
    const Theme& t = this->_theme;
    const std::function<ftxui::Element(const std::string&, const ftxui::Event&)> keyed = [this](const std::string& label, const ftxui::Event& key) {
        return this->tap_(ftxui::text(label), 2, [this, key]() {(void)this->event_(key);});
    };
    ftxui::Elements tabs;
    std::vector<int> tabWidths;
    const std::map<std::string, std::string> keysNow = this->keysNow_();
    const bool keysTwice = std::any_of(keysNow.begin(), keysNow.end(), [&keysNow](const std::pair<const std::string, std::string>& k) {
        return !cluster::setting_key_clashes(keysNow, k.first).empty();
    });
    for (std::size_t i = 0; i < this->_pages.size(); ++i) {
        const bool active = static_cast<int>(i) == this->_page;
        const bool marked = keysTwice && this->_pages[i].section == "keys"; // a key used twice in it: a ! on its tab
        ftxui::Element tab = marked ? ftxui::hbox({ftxui::text("  " + this->_pages[i].title + " "), ftxui::text("!") | ftxui::bold | (active ? ftxui::color(t.bg) : ftxui::color(t.warn)),
            ftxui::text(" ")}) : ftxui::text("  " + this->_pages[i].title + "  ");
        tabWidths.push_back(ftxui::string_width(this->_pages[i].title) + (marked ? 5 : 4));
        const int index = static_cast<int>(i);
        tabs.push_back(this->tap_(active ? tab | ftxui::bold | ftxui::color(t.bg) | ftxui::bgcolor(t.accent) : tab | ftxui::color(t.text), 2, [this, index]() {
            if (this->_editing) (void)this->event_(ftxui::Event::Return);
            this->_page = index;
            this->_item = 0;
        }));
    }
    const cluster::SettingsPage& page = this->_pages[static_cast<std::size_t>(this->_page)];
    if (cards_page_(page.section)) { // its state read (live / every Delay / by hand)
        this->servicesRead_();
        if (this->servicesSetting_("refresh") != "manual") this->_spinning = true;
    }
    ftxui::Elements rows;
    std::string help;
    std::string choiceHelp; // a choice of engine: what it handles, its limits, its link
    bool restart = false;
    const int clip = this->clip_();
    // a narrow terminal: the help narrower, then under the list; the dots before the values shorter - the names never cut
    const bool helpUnder = size.dimx < 72;
    const int helpColumns = helpUnder ? size.dimx : std::clamp(size.dimx - 56, 24, 38);
    const std::size_t pad = static_cast<std::size_t>(std::clamp(size.dimx - (helpUnder ? 0 : helpColumns) - 18, 0, 34));
    for (std::size_t i = 0; i < page.settings.size(); ++i) {
        const cluster::Setting& setting = page.settings[i];
        const bool selected = static_cast<int>(i) == this->_item;
        const bool changed = this->_changes.contains({setting.section, setting.key});
        std::string value = this->settingValue_(setting);
        const bool typing = selected && this->_editing;  // its value edited: a field with its cursor (the page keeps it at Enter / Esc)
        if (typing) value = this->_edit;
        else if (setting.kind == cluster::SettingKind::Bool) value = value == "true" ? "● Enabled" : "○ Disabled";
        else if (setting.kind == cluster::SettingKind::Choice) value = "‹ " + (value.empty() ? std::string("(agent default)") : value) + " ›";
        else if (setting.kind == cluster::SettingKind::Action && cards_page_(page.section)) value = cluster::service_summary(setting.key.substr(4), this->_services); // a sub service: its state
        else if (setting.kind == cluster::SettingKind::Action) value = "▶ " + value;
        else if (value.empty()) value = "(empty)";
        const bool typed = setting.kind != cluster::SettingKind::Bool && setting.kind != cluster::SettingKind::Choice; // between brackets; a switch and a choice have their own marks
        const bool risky = static_cast<bool>(setting.danger);
        const bool dangerNow = risky && !cluster::setting_danger(setting, this->settingValue_(setting)).empty();
        const std::vector<std::pair<std::string, std::vector<std::string>>> clashes = setting.section == "keys"
            ? cluster::setting_key_clashes(keysNow, setting.key) : std::vector<std::pair<std::string, std::vector<std::string>>>();
        const std::string label = setting.label + (risky ? " ⚠ " : " ");
        const std::size_t width = setting.label.size() + (risky ? 3 : 1);
        const std::size_t dots = width < pad ? pad - width : 1;
        const int index = static_cast<int>(i);
        // clicked: selected; its value clicked: changed (a switch, a choice), edited (a text), run (an action)
        const std::function<void(bool)> pick = [this, index](const bool change) {
            if (this->_editing && this->_item != index) (void)this->event_(ftxui::Event::Return);
            this->_item = index;
            if (change && !this->_editing) (void)this->event_(ftxui::Event::Return);
        };
        // what its value needs and is missing: in red on its right
        const cluster::Requirement need = cluster::setting_requirement(this->_manager, setting, this->settingValue_(setting));
        ftxui::Element line = ftxui::hbox({
            this->tap_(ftxui::text(changed ? " * " : "   ") | ftxui::color(t.warn) | ftxui::bold, 2, [pick]() {pick(false);}, clip),
            this->tap_(ftxui::hbox({ftxui::text(setting.label) | (dangerNow ? ftxui::color(t.error) | ftxui::bold : ftxui::color(t.muted)),
                risky ? ftxui::text(" ⚠") | ftxui::color(t.warn) | ftxui::bold : ftxui::text(""),
                clashes.empty() ? ftxui::text("") : ftxui::text(" !") | ftxui::color(t.warn) | ftxui::bold,
                ftxui::text(" " + std::string(clashes.empty() || dots < 3 ? dots : dots - 2, '.') + " ") | ftxui::color(t.muted)}), 2, [pick]() {pick(false);}, clip),
            typing ? ftxui::hbox({ftxui::text("[") | ftxui::bold | ftxui::color(t.accent), this->fieldView_(this->_edit, 58) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, std::clamp(ftxui::string_width(this->_edit) + 2, 4, 58)), // the ] right after the text, one space more
                ftxui::text("]") | ftxui::bold | ftxui::color(t.accent)})
            : this->tap_(this->keysValue_(setting, value, typed, selected), 2, [pick]() {pick(true);}, clip),
            need.problem.empty() ? ftxui::text("") : ftxui::text("  ✗ " + cluster::one_line(need.problem.substr(0, need.problem.find(':')), 34)) | ftxui::color(t.error) | ftxui::bold,
            ftxui::filler(),
        });
        // no effect with the other settings of the moment: greyed, why on its right (still editable)
        const std::string greyed = setting.greyed ? setting.greyed(this->_manager.config()) : std::string();
        if (!greyed.empty()) line = ftxui::hbox({line | ftxui::dim, ftxui::text("  (" + greyed + ")") | ftxui::color(t.muted) | ftxui::dim});
        rows.push_back(selected ? line | ftxui::focus : line);
        if (selected && !clashes.empty()) { // a key another action has too: which one, under it
            std::string told;
            for (const auto &[key, others]: clashes) {
                std::string names;
                for (const std::string& o: others)
                    names += (names.empty() ? "" : ", ") + o;
                told += (told.empty() ? "" : " · ") + key + " is also " + names;
            }
            rows.push_back(ftxui::text("      ! " + cluster::one_line(told, 100) + "  (only one of them works)") | ftxui::color(t.warn) | ftxui::bold);
        }
        if (typing) { // the suggestions of what is typed, under the field (Tab takes the first, ↑↓ choose, Enter takes the chosen one)
            const std::vector<std::string> suggestions = cluster::setting_suggestions(this->_manager.config(), setting, this->_edit);
            for (std::size_t s = 0; s < suggestions.size(); ++s) {
                const bool chosen = this->_suggestOpen && static_cast<int>(s) == this->_suggest;
                rows.push_back(ftxui::text("      ↳ " + cluster::one_line(suggestions[s], 80)) | (chosen ? ftxui::color(t.bg) | ftxui::bgcolor(t.accent) : s == 0 && !this->_suggestOpen ? ftxui::color(t.accent) : ftxui::color(t.muted)));
            }
            if (!suggestions.empty()) rows.push_back(ftxui::text("      Tab take the first · ↑↓ choose · Enter take it") | ftxui::color(t.muted) | ftxui::dim);
            const std::vector<std::string> bad = cluster::setting_invalid_parts(setting, this->_edit);
            if (!bad.empty()) { // the keys that are none, named under the field
                std::string names;
                for (const std::string& b: bad)
                    names += (names.empty() ? "" : ", ") + b;
                rows.push_back(ftxui::text("      ✗ not a key: " + names + "  (Ctrl / Alt / Shift + a letter, F1..F12, Tab, Enter, Escape, PageUp...)") | ftxui::color(t.error) | ftxui::bold);
            }
        }
        if (cards_page_(page.section) && setting.key.starts_with("svc_"))
            for (ftxui::Element& e: this->svcCard_(setting.key.substr(4), selected, index, clip))
                rows.push_back(std::move(e));
        if (selected) {
            this->_need = need;
            help = setting.description;
            if (setting.choiceHelp) choiceHelp = setting.choiceHelp(this->settingValue_(setting));
            restart = setting.restart;
        }
    }
    if (rows.empty()) rows.push_back(ftxui::text("   nothing here") | ftxui::color(t.muted));
    // its help: a paragraph per line, the steps / points indented, a title line (no • nor digit) in bold
    const std::function<ftxui::Elements(const std::string&)> helpLines = [&t](const std::string& text) {
        ftxui::Elements out;
        const std::vector<std::string> lines = cluster::split(text, '\n');
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const std::string line = lines[i];
            const std::string bare = cluster::trim(line);
            const bool point = bare.starts_with("•") || (!bare.empty() && std::isdigit(static_cast<unsigned char>(bare[0])) && bare.find(". ") < 3);
            const bool title = i > 0 && !point && !line.starts_with(" ") && lines.size() > 1 && i + 1 < lines.size() && cluster::trim(lines[i + 1]).starts_with("1.");
            out.push_back(ftxui::paragraph(point ? "  " + bare : line) | (title ? ftxui::bold | ftxui::color(t.accent) : ftxui::color(t.text)));
        }
        return out;
    };
    if (this->_finding) {
        // the search: every page, the closest first, where it matched (its name / its description)
        rows.clear();
        rows.push_back(ftxui::hbox({ftxui::text(" / ") | ftxui::bold | ftxui::color(t.accent), this->fieldView_(this->_find, 50) | ftxui::bold,
            ftxui::filler(), ftxui::text(this->_find.empty() ? "type a name or words of its description " : std::to_string(this->_hits.size()) + " found ")
            | ftxui::color(t.muted)}));
        rows.push_back(ftxui::separatorLight() | ftxui::color(t.border));
        help.clear();
        choiceHelp.clear();
        for (std::size_t h = 0; h < this->_hits.size(); ++h) {
            const cluster::SettingHit& hit = this->_hits[h];
            const cluster::Setting& s = this->_pages[hit.page].settings[hit.item];
            const bool selected = static_cast<int>(h) == this->_findHit;
            const int index = static_cast<int>(h);
            // its name (accent when chosen), its value now, its page; where it matched: a small mark on the right
            std::string now = this->settingValue_(s);
            if (s.kind == cluster::SettingKind::Bool) now = now == "true" ? "on" : "off";
            else if (s.kind == cluster::SettingKind::Action) now = "▶";
            else if (now.empty()) now = "(empty)";
            const bool risky = !cluster::setting_danger(s, this->settingValue_(s)).empty();
            ftxui::Element line = ftxui::hbox({
                ftxui::text(selected ? " ▸ " : "   ") | ftxui::color(t.accent) | ftxui::bold,
                ftxui::text(s.label) | (selected ? ftxui::bold | ftxui::color(t.accent) : ftxui::color(t.text)),
                s.danger ? ftxui::text(" ⚠") | ftxui::color(t.warn) : ftxui::text(""),
                ftxui::text("  " + cluster::one_line(now, 28)) | ftxui::color(risky ? t.error : t.muted),
                ftxui::filler(),
                ftxui::text(this->_pages[hit.page].title) | ftxui::color(t.muted) | ftxui::dim | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 16),
                (hit.name ? ftxui::text("● name") | ftxui::color(t.accent) : ftxui::text("○ description") | ftxui::color(t.muted)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 14),
            });
            rows.push_back(this->tap_(selected ? line | ftxui::bgcolor(t.surface) | ftxui::focus : line, 2, [this, index]() {
                this->_findHit = index;
                (void)this->event_(ftxui::Event::Return);
            }));
            if (selected && !s.description.empty())
                rows.push_back(ftxui::text("     " + cluster::one_line(s.description, 110)) | ftxui::color(t.muted) | ftxui::dim | ftxui::bgcolor(t.surface));
            if (selected) help = s.description;
        }
        if (!this->_find.empty() && this->_hits.empty()) rows.push_back(ftxui::text("   nothing found") | ftxui::color(t.muted));
    }
    std::string note = this->_note == "confirm" || this->_note == "danger_save" || this->_note == "svc_confirm" ? std::string() : this->_note; // those: a popup
    if (cards_page_(page.section) && this->_note.empty()) note = "←→ a button · Enter run it · R read again (" + this->servicesSetting_("refresh") + ")";
    ftxui::Elements choice;
    for (const std::string& line: cluster::split(choiceHelp, '\n'))
        choice.push_back(ftxui::paragraph(line) | (choice.empty() ? ftxui::bold | ftxui::color(t.accent) : ftxui::color(t.text)));
    if (!choice.empty()) choice.insert(choice.begin(), ftxui::separatorLight() | ftxui::color(t.border));
    ftxui::Element helpBox = ftxui::vbox({
        ftxui::text(" Item Specific Help") | ftxui::bold | ftxui::color(t.accent),
        ftxui::separatorLight() | ftxui::color(t.border),
        this->_need.problem.empty() || this->_finding ? ftxui::emptyElement() : ftxui::vbox({ftxui::text(""),
            ftxui::paragraph("✗ " + this->_need.problem) | ftxui::color(t.error) | ftxui::bold,
            this->_need.package.empty() ? ftxui::emptyElement() : keyed(" [i] install " + this->_need.package + " ", ftxui::Event::Character('i')) | ftxui::color(t.accent),
            ftxui::text("")}),
        ftxui::vbox(helpLines(help)),
        ftxui::vbox(std::move(choice)),
        ftxui::text(""),
        restart ? ftxui::paragraph("Applied at the next start of " + cluster::display_name()) | ftxui::color(t.warn) : ftxui::emptyElement(),
        ftxui::filler(),
        ftxui::text(std::to_string(this->_changes.size()) + " change(s) not saved") | ftxui::color(this->_changes.empty() ? t.muted : t.warn),
        ftxui::paragraph(cluster::short_path(this->_manager.config().path().string())) | ftxui::color(t.muted) | ftxui::dim,
    });
    // the help of an engine choice wider, where there is room for it
    const int helpWidth = choiceHelp.empty() ? helpColumns : std::clamp(size.dimx - 56, helpColumns, std::max(helpColumns, 64));
    const ftxui::Element body = helpUnder
        ? ftxui::vbox({ftxui::vbox(std::move(rows)) | ftxui::yframe | this->clipBox_(clip) | ftxui::flex, ftxui::separatorLight() | ftxui::color(t.border),
            helpBox | ftxui::yframe | ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, std::max(4, size.dimy / 3))})
        : ftxui::hbox({ftxui::vbox(std::move(rows)) | ftxui::yframe | this->clipBox_(clip) | ftxui::flex, ftxui::separatorLight() | ftxui::color(t.border),
            helpBox | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, helpWidth)});
    // the save with dangerous values: one popup, each one with its warning
    ftxui::Element popup = ftxui::emptyElement();
    if (this->_note == "danger_save") {
        ftxui::Elements lines;
        const std::vector<std::pair<std::pair<cluster::Setting, std::string>, cluster::Requirement>> missing = this->missing_();
        bool installable = false;
        if (!missing.empty()) {
            lines.push_back(ftxui::text(" ✗ Missing for these settings ") | ftxui::bold | ftxui::color(t.error));
            lines.push_back(ftxui::text(""));
            for (const auto &[change, need]: missing) {
                installable |= !need.package.empty();
                lines.push_back(ftxui::hbox({ftxui::text(" ✗ ") | ftxui::color(t.error) | ftxui::bold, ftxui::text(change.first.label) | ftxui::bold,
                    ftxui::text(" = " + cluster::one_line(change.second, 40) + (need.package.empty() ? "" : "  (install: " + need.package + ")")) | ftxui::color(t.text)}));
                for (const std::string& line: wrap_(need.problem, 80)) // text lines: a paragraph lets the page show through its spaces
                    lines.push_back(ftxui::text("   " + line + " ") | ftxui::color(t.muted));
                lines.push_back(ftxui::text(""));
            }
        }
        if (!this->dangerous_().empty()) {
            lines.push_back(ftxui::text(" ⚠ Dangerous settings ") | ftxui::bold | ftxui::color(t.warn));
            lines.push_back(ftxui::text(""));
        }
        for (const auto &[setting, value]: this->dangerous_()) {
            lines.push_back(ftxui::hbox({ftxui::text(" ⚠ ") | ftxui::color(t.warn) | ftxui::bold, ftxui::text(setting.label) | ftxui::bold | ftxui::color(t.error),
                ftxui::text(" = " + (value.empty() ? std::string("(empty)") : cluster::one_line(value, 50))) | ftxui::color(t.text)}));
            for (const std::string& line: wrap_(cluster::setting_danger(setting, value), 80)) // text lines: a paragraph lets the page show through its spaces
                lines.push_back(ftxui::text("   " + line + " ") | ftxui::color(t.muted));
            lines.push_back(ftxui::text(""));
        }
        lines.push_back(ftxui::hbox({installable ? keyed(" [i] install, then save ", ftxui::Event::Character('i')) | ftxui::color(t.ok) | ftxui::bold : ftxui::text(""),
            installable ? ftxui::text("   ") : ftxui::text(""),
            keyed(missing.empty() ? " [y] save them " : " [y] save anyway ", ftxui::Event::Character('y')) | ftxui::color(t.error) | ftxui::bold, ftxui::text("   "),
            keyed(" [n] / Esc back (nothing saved) ", ftxui::Event::Character('n')) | ftxui::color(t.accent)}));
        popup = ftxui::vbox(std::move(lines)) | ftxui::borderRounded | ftxui::color(t.warn) | ftxui::bgcolor(t.bg) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 90)
            | ftxui::center;
    } else if (this->_note == "confirm") {
        // leaving with changes not saved: each one listed, saved or dropped
        ftxui::Elements lines = {ftxui::text(" Save the " + std::to_string(this->_changes.size()) + " change(s)? ") | ftxui::bold | ftxui::color(t.accent), ftxui::text("")};
        std::size_t shown = 0;
        for (const auto &[key, change]: this->_changes) {
            if (++shown > 12) {
                lines.push_back(ftxui::text("   … " + std::to_string(this->_changes.size() - 12) + " more") | ftxui::color(t.muted));
                break;
            }
            lines.push_back(ftxui::hbox({ftxui::text("   " + change.first.label) | ftxui::bold | ftxui::color(t.text),
                ftxui::text(" = " + (change.second.empty() ? std::string("(empty)") : cluster::one_line(change.second, 46))) | ftxui::color(t.muted)}));
        }
        lines.push_back(ftxui::text(""));
        lines.push_back(ftxui::hbox({keyed(" [y] save ", ftxui::Event::Character('y')) | ftxui::color(t.ok) | ftxui::bold, ftxui::text("   "),
            keyed(" [n] drop them ", ftxui::Event::Character('n')) | ftxui::color(t.error)}));
        popup = ftxui::vbox(std::move(lines)) | ftxui::borderRounded | ftxui::color(t.accent) | ftxui::bgcolor(t.bg) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 80)
            | ftxui::center;
    } else if (this->_note == "svc_confirm") {
        // a risky action of the Services tab (the core, a removal): what it does, y runs it
        const std::vector<std::string> parts = cluster::split(this->_svcConfirm, '|');
        const std::string service = parts.empty() ? std::string() : parts[0];
        const std::string action = parts.size() > 1 ? parts[1] : std::string();
        const std::string label = parts.size() > 2 ? parts[2] : action;
        const std::string what = service == "core" && action == "restart" ? "the core stops and its terminals / windows start it again: the turns running are interrupted, the sessions resumed"
            : service == "core" && action == "stop" ? "the core and every terminal / window of it stop: the turns running are interrupted (the sessions kept for the next start)"
            : service == "service" && action == "remove" ? "the systemd service of the wake phrase removed (Setup writes it again)" : label;
        ftxui::Elements lines = {ftxui::text(" " + label + " (" + service + ")? ") | ftxui::bold | ftxui::color(t.warn), ftxui::text("")};
        for (const std::string& line: wrap_(what, 70)) // text lines (a paragraph lets the page show through its spaces)
            lines.push_back(ftxui::text(" " + line + " ") | ftxui::color(t.text));
        lines.push_back(ftxui::text(""));
        lines.push_back(ftxui::hbox({keyed(" [y] yes ", ftxui::Event::Character('y')) | ftxui::color(t.error) | ftxui::bold, ftxui::text("   "),
            keyed(" [n] / Esc no ", ftxui::Event::Character('n')) | ftxui::color(t.accent), ftxui::filler()}));
        popup = ftxui::vbox(std::move(lines)) | ftxui::borderRounded | ftxui::color(t.warn) | ftxui::bgcolor(t.bg) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 80)
            | ftxui::center;
    }
    // the tabs: on as many rows as the width needs (none cut off on the right when the pages are many); the special pages (Overview,
    // Debug) on a row of their own, after the others
    ftxui::Elements tabRows;
    {
        ftxui::Elements current;
        int used = 0;
        bool special = false;
        for (std::size_t i = 0; i < tabs.size(); ++i) {
            if (!special && cluster::settings_special(this->_pages[i].section)) {
                special = true;
                if (!current.empty()) tabRows.push_back(ftxui::hbox(std::move(current)) | ftxui::bgcolor(t.surface));
                current.clear();
                current.push_back(ftxui::text(" ◆") | ftxui::color(t.muted));
                used = 2;
            }
            if (!current.empty() && used + tabWidths[i] > size.dimx) {
                tabRows.push_back(ftxui::hbox(std::move(current)) | ftxui::bgcolor(t.surface));
                current.clear();
                used = 0;
            }
            used += tabWidths[i];
            current.push_back(std::move(tabs[i]));
        }
        if (!current.empty()) tabRows.push_back(ftxui::hbox(std::move(current)) | ftxui::bgcolor(t.surface));
    }
    const ftxui::Element tabBar = ftxui::vbox(std::move(tabRows));
    return ftxui::dbox({ftxui::vbox({
        ftxui::hbox({ftxui::text(" " + cluster::display_name() + " setup ") | ftxui::bold | ftxui::color(t.bg) | ftxui::bgcolor(t.accent), ftxui::filler(),
            ftxui::text(" config.toml ") | ftxui::color(t.muted)}),
        tabBar,
        ftxui::separatorHeavy() | ftxui::color(t.accent),
        body | ftxui::flex,
        ftxui::separatorHeavy() | ftxui::color(t.accent),
        ftxui::text(" " + note) | ftxui::color(t.warn),
        ftxui::hbox({ftxui::hbox({ftxui::text(" ↑↓ select   ←→ / Enter change   Enter edit text   Tab / Shift+Tab section   "), keyed("/ search", ftxui::Event::Character('/')),
            ftxui::text("   "), keyed("Ctrl+S save", ftxui::Event::Special(std::string(1, '\x13'))),
            ftxui::text("   "), keyed("F10 save & exit", ftxui::Event::F10), ftxui::text("   "), keyed("Esc exit (asks to save) ", ftxui::Event::Escape)})
            | ftxui::color(t.bg) | ftxui::bgcolor(t.muted), ftxui::filler()}) | ftxui::bgcolor(t.muted),
    }), popup}) | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, size.dimy) | ftxui::color(t.text) | ftxui::bgcolor(t.bg);
}
