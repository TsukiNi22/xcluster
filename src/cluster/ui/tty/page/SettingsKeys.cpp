/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file SettingsKeys.cpp

File Description:
##  Terminal front-end: the keys of the settings page and what its actions do
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

void cluster::tty_ui::TtyUi::settingsAction_(const std::string& key)
{
    // an action of the settings page: the map of this computer (asked first), the system prompt of the global
    // session or of the sub-sessions, the showcase of the Debug page
    if (key.starts_with("plugsrc_")) { // a source of Settings > Plugins: its page in the Plugins browser (or its field to add one)
        this->openPlugins_();
        this->_plugFromSettings = true;
        if (key == "plugsrc_add") this->_plugAdd = true;
        else this->_plugSource = key.substr(8);
        return;
    }
    if (key == "code_mode_profile" || key == "cm_internal") { // Settings > MCP / Code mode: the profile of the code mode (a popup)
        this->run_({"code_mode", "", "", "", false}, "");
        return;
    }
    if (key.starts_with("ov:")) { // Settings > Overview: the setting on its own page
        for (std::size_t p = 0; p < this->_pages.size(); ++p)
            for (std::size_t i = 0; i < this->_pages[p].settings.size(); ++i)
                if (this->_pages[p].section != "overview" && this->_pages[p].settings[i].section + "." + this->_pages[p].settings[i].key == key.substr(3)) {
                    this->_page = static_cast<int>(p);
                    this->_item = static_cast<int>(i);
                    return;
                }
        this->_note = "this setting is in the configuration file only (Ctrl+K: edit the config)";
        return;
    }
    if (key.starts_with("ovs:")) { // a session: its view
        if (!this->_manager.snapshot(key.substr(4))) return;
        this->_active = key.substr(4);
        this->_mode = Mode::Normal;
        return;
    }
    if (key.starts_with("ovn:") || key.starts_with("cm_") || key.starts_with("sk_")) { // a note given, the stats of a server, a profile, a skill: in full
        for (const cluster::SettingsPage& page: this->_pages)
            for (const cluster::Setting& s: page.settings)
                if (s.key == key) {
                    this->_messageScroll = 0;
                    this->messageOpen_("# " + s.label + "\n\n" + (key.starts_with("cm_") || key.starts_with("sk_") ? s.value(this->_manager.config()) + "\n\n" : std::string()) + s.description, false);
                }
        return;
    }
    if (key == "ov_restart") { // the sessions behind started again (the cost told, asked once)
        try {
            const cluster::Json plan = this->_manager.restartBehind(false);
            if (plan.value("sessions", 0) == 0) {
                this->_note = plan.value("message", std::string());
                return;
            }
            if (this->_restartAsked + 5 < cluster::now()) {
                this->_restartAsked = cluster::now();
                this->_note = plan.value("message", std::string()) + " - Enter again to start them";
                return;
            }
            this->_restartAsked = 0;
            this->_note = this->_manager.restartBehind(true).value("message", std::string());
        } catch (const utils::exception::IException& e) {
            this->_note = e.info();
        }
        return;
    }
    if (key.starts_with("account_")) {
        // a provider: its key stored / removed, its login run (the settings left for the prompt, the key asked without echo)
        if (!this->_changes.empty()) {
            this->_note = "save (Ctrl+S) or drop your changes first";
            return;
        }
        const bool remove = key.starts_with("account_rm_");
        const std::string name = key.substr(remove ? 11 : 8);
        const std::optional<cluster::Provider> provider = this->_manager.auth().find(name);
        if (!provider) return;
        if (remove) {
            this->run_({"auth_logout:" + name, "", "", "", false}, "");
        } else if (provider->auth == cluster::AuthKind::Key) {
            this->_pending = {"auth_key:" + name, "Provider " + name + ": store the API key", "API key", "", false};
            this->_popup = cluster::action_popup(this->_manager, this->_pending);
            this->_prompt.clear();
            this->_password = true;
            this->_promptReturn = Mode::Settings; // over the settings, back to them after
            this->_mode = Mode::Prompt;
        } else {
            this->run_({"auth_login:" + name, "", "", "", false}, "");
        }
        return;
    }
    if (key.starts_with("sound_")) { // the soundboard of the Debug page: at once, the settings stay open
        try {
            this->_note = this->_manager.playSound(key.substr(6));
        } catch (const utils::exception::IException& e) {
            this->_note = e.info();
        }
        return;
    }
    if (key.starts_with("showcase_")) {
        if (!this->_changes.empty()) {
            this->_note = "save (Ctrl+S) or drop your changes first: the showcase leaves the settings";
            return;
        }
        const std::string platform = std::getenv("XCLUSTER_WEB_TTY") != nullptr ? "web terminal" : "terminal";
        this->_mode = Mode::Normal; // the settings closed: the showcase seen where it happens
        cluster::guarded([this, what = key.substr(9), platform]() {
            try {
                const std::string done = cluster::showcase(this->_manager, what, platform);
                this->_screen.Post([this, done]() {this->status_(done);});
            } catch (const utils::exception::IException& e) {
                const std::string error = e.info();
                this->_screen.Post([this, error]() {this->status_(error, true);});
            }
            this->_screen.PostEvent(ftxui::Event::Custom);
        }).detach();
        return;
    }
    if (key == "machine_sync") {
        if (this->_webTty) { // its questions write config.toml from this process: no gate of the core on the way
            this->_note = "the computer is mapped from the computer only";
            return;
        }
        this->_machineReturn = this->_mode;
        this->_mode = Mode::Machine;
    } else if (key == "edit_prompt" || key == "edit_sessions_prompt" || key == "edit_vocabulary" || key == "edit_words") {
        if (const std::string why = this->programRefused_(); !why.empty()) {
            this->_note = why;
            return;
        }
        const bool global = key == "edit_prompt";
        const bool vocabulary = key == "edit_vocabulary" || key == "edit_words"; // a list of the voice: no restart
        const cluster::Config& config = this->_manager.config();
        const std::filesystem::path path = cluster::expand_home(global ? config.globalPrompt : key == "edit_words" ? cluster::voice_words_path(config.voice.words).string() : vocabulary ? cluster::vocabulary_path(config.voice.vocabulary).string() : config.sessionsPrompt);
        std::error_code error;
        const std::filesystem::file_time_type before = std::filesystem::last_write_time(path, error);
        std::vector<std::string> command = this->editorCommand_();
        command.push_back(path.string());
        this->_screen.WithRestoredIO([&]() {
            utils::encapsulation::Process process;
            try {
                (void)process.spawn(command[0], std::vector<std::string>(command.begin() + 1, command.end()));
                (void)process.wait();
            } catch (const utils::exception::IException& e) {
                std::cerr << e.info() << std::endl;
            }
        })();
        this->terminalModes_();
        if (std::filesystem::last_write_time(path, error) == before) {
            this->_note = vocabulary ? "vocabulary unchanged" : "system prompt unchanged";
            return;
        }
        if (vocabulary) {
            this->_note = "vocabulary saved: used from the next sentence heard";
            return;
        }
        if (!global) {
            this->_note = "system prompt of the sub-sessions saved: taken by each one at its next start (/clear, /model...)";
            return;
        }
        try {
            this->_manager.restartGlobal();
            this->_note = "system prompt saved: the global session started again (same conversation)";
        } catch (const utils::exception::IException& e) {
            this->_note = std::string("system prompt saved, the global session not restarted: ") + e.info();
        }
    }
}

bool cluster::tty_ui::TtyUi::settingsEvent_(ftxui::Event event)
{
    if (this->_pages.empty()) {
        this->_mode = Mode::Normal;
        return true;
    }
    const cluster::SettingsPage& page = this->_pages[static_cast<std::size_t>(this->_page)];
    const int count = static_cast<int>(page.settings.size());
    if (count > 0) this->_item = std::clamp(this->_item, 0, count - 1);

    // the search: / (or Ctrl+F) opens it, every page searched; Enter goes to the one chosen, Esc closes it
    if (this->_finding) {
        if (event == ftxui::Event::Escape) {
            this->_finding = false;
        } else if (event == ftxui::Event::Return) {
            if (!this->_hits.empty()) {
                const cluster::SettingHit& hit = this->_hits[static_cast<std::size_t>(std::clamp(this->_findHit, 0, static_cast<int>(this->_hits.size()) - 1))];
                this->_page = static_cast<int>(hit.page);
                this->_item = static_cast<int>(hit.item);
            }
            this->_finding = false;
        } else if (event == ftxui::Event::ArrowDown || event == ftxui::Event::ArrowUp) { // round too
            const int hits = static_cast<int>(this->_hits.size());
            this->_findHit = hits == 0 ? 0 : (this->_findHit + (event == ftxui::Event::ArrowDown ? 1 : hits - 1)) % hits;
        } else {
            const std::string before = this->_find;
            if (this->fieldKey_(this->_find, event) && this->_find != before) {
                this->_hits = cluster::settings_search(this->_pages, this->_find);
                this->_findHit = 0;
            }
        }
        return true;
    }
    if (!this->_editing && this->_note.empty() && (event == ftxui::Event::Character('i') || event == ftxui::Event::Character('I')) && !this->_need.package.empty()) {
        this->install_(this->_need.package); // what the setting chosen needs
        return true;
    }
    if (!this->_editing && !this->_finding && this->_note != "confirm" && !this->_webTty && event == ftxui::Event::Character('?')) { // the help of this page: its docs page
        const cluster::DocOpened docs = cluster::docs_open("settings");
        this->status_((docs.opened ? "docs: " : "docs, open it in a browser: ") + docs.url);
        return true;
    }
    if (!this->_editing && this->_note != "confirm" && (event == ftxui::Event::Character('/') || event.input() == std::string(1, '\x06'))) {
        this->_finding = true;
        this->_find.clear(); // a new search each time
        this->_hits.clear();
        this->_findHit = 0;
        return true;
    }
    if (this->_editing) {
        const cluster::Setting& setting = page.settings[static_cast<std::size_t>(this->_item)];
        const std::vector<std::string> suggestions = cluster::setting_suggestions(this->_manager.config(), setting, this->_edit);
        this->_suggest = std::min(this->_suggest, std::max(0, static_cast<int>(suggestions.size()) - 1));
        if (event == ftxui::Event::Return) {
            if (this->_suggestOpen && !suggestions.empty()) { // a suggestion chosen with the arrows: taken, the field goes on
                this->_edit = suggestions[static_cast<std::size_t>(this->_suggest)];
                this->_suggestOpen = false;
                this->_suggest = 0;
                return true;
            }
            this->setSetting_(setting, cluster::trim(this->_edit));
            this->_editing = false;
            this->_suggestOpen = false;
            this->_suggest = 0;
        } else if (event == ftxui::Event::Escape) {
            if (this->_suggestOpen) this->_suggestOpen = false; // the list closes first
            else this->_editing = false;
        } else if (event == ftxui::Event::Tab && !suggestions.empty()) {
            this->_edit = suggestions[static_cast<std::size_t>(this->_suggest)]; // Tab takes the first / the chosen one
            this->_suggestOpen = false;
            this->_suggest = 0;
        } else if (!suggestions.empty() && (event == ftxui::Event::ArrowDown || event == ftxui::Event::ArrowUp)) {
            this->_suggestOpen = true;
            const int total = static_cast<int>(suggestions.size());
            this->_suggest = (this->_suggest + (event == ftxui::Event::ArrowDown ? 1 : total - 1)) % total;
        } else {
            (void)this->fieldKey_(this->_edit, event);
            this->_suggest = 0;
            this->_suggestOpen = false;
        }
        return true;
    }
    // the save with dangerous values: y saves them all, n / Esc back to the page (nothing saved, the changes kept)
    if (this->_note == "danger_save") {
        this->_note.clear();
        if (event == ftxui::Event::Character('i') || event == ftxui::Event::Character('I')) { // what is missing installed, then saved
            for (const auto &[change, need]: this->missing_())
                if (!need.package.empty()) this->install_(need.package);
            const std::string installed = this->_note;
            this->_dangerOk = true;
            this->saveSettings_(this->_saveExit);
            this->_dangerOk = false;
            if (!installed.empty() && this->_mode == Mode::Settings) this->_note = installed + " · " + this->_note;
            else if (!installed.empty()) this->status_(installed);
            return true;
        }
        if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) {
            this->_dangerOk = true;
            this->saveSettings_(this->_saveExit);
            this->_dangerOk = false;
        } else {
            this->_note = "not saved: the changes are kept (Ctrl+S to save them)";
        }
        return true;
    }
    // a service action to confirm (the core, a removal): y runs it, any other key leaves it
    if (this->_note == "svc_confirm") {
        const std::vector<std::string> parts = cluster::split(this->_svcConfirm, '|');
        this->_note.clear();
        if ((event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) && parts.size() == 3) {
            this->_svcConfirm = parts[0] + "|" + parts[1];
            this->svcRun_(parts[0], parts[1], parts[2]);
        } else {
            this->_svcConfirm.clear();
            this->_note = "nothing done";
        }
        return true;
    }
    if (!this->_svcAskName.empty()) { // the text a button asked (a profile's name): Enter sends it, Esc drops it
        if (event == ftxui::Event::Escape) {
            this->_svcAskName.clear();
            this->_note = "nothing done";
        } else if (event == ftxui::Event::Return) {
            const std::string text = cluster::trim(this->_svcAskInput.text());
            const std::string name = this->_svcAskName;
            this->_svcAskName.clear();
            if (text.empty()) this->_note = "nothing done (no text)";
            else this->svcRun_(name, this->_svcAskAction + ":" + text, this->_svcAskLabel);
        } else {
            (void)this->_svcAskInput.key(event);
        }
        return true;
    }
    if (cards_page_(page.section) && (event == ftxui::Event::Character('R') || event == ftxui::Event::Character('r'))) {
        this->servicesRead_(true); // read again now
        return true;
    }
    if (count > 0 && cards_page_(page.section) && page.settings[static_cast<std::size_t>(this->_item)].key.starts_with("svc_")
        && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight || event == ftxui::Event::Return || event == ftxui::Event::Character(' '))) {
        // a service: ←→ its buttons, Enter / Space the one chosen
        const std::string name = page.settings[static_cast<std::size_t>(this->_item)].key.substr(4);
        const std::vector<std::pair<std::string, std::string>> list = this->svcButtons_(name);
        if (list.empty()) return true;
        if (event == ftxui::Event::ArrowLeft) this->_svcButton = std::max(0, this->_svcButton - 1);
        else if (event == ftxui::Event::ArrowRight) this->_svcButton = std::min(static_cast<int>(list.size()) - 1, this->_svcButton + 1);
        else {
            const std::pair<std::string, std::string>& chosen = list[static_cast<std::size_t>(std::clamp(this->_svcButton, 0, static_cast<int>(list.size()) - 1))];
            this->svcRun_(name, chosen.second, chosen.first);
        }
        return true;
    }
    // "Save the changes? (y / n)": y saves, any other key drops them
    if (this->_note == "confirm") {
        if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) {
            this->saveSettings_();
        } else {
            this->_changes.clear();
            this->_note.clear();
            this->_mode = Mode::Normal;
        }
        return true;
    }
    if (event.input() == std::string(1, '\x13')) { // Ctrl+S: save, the page stays
        this->saveSettings_(false);
    } else if (event == ftxui::Event::F10) {         // F10: save and exit
        this->saveSettings_();
    } else if (event == ftxui::Event::Escape) {
        if (!this->_changes.empty()) {
            this->_note = "confirm";
        } else {
            this->_mode = Mode::Normal;
        }
    } else if (event == ftxui::Event::Tab || event == ftxui::Event::PageDown) {
        this->_page = (this->_page + 1) % static_cast<int>(this->_pages.size());
        this->_item = 0;
    } else if (event == ftxui::Event::TabReverse || event == ftxui::Event::PageUp) {
        this->_page = (this->_page + static_cast<int>(this->_pages.size()) - 1) % static_cast<int>(this->_pages.size());
        this->_item = 0;
    } else if (event == ftxui::Event::ArrowDown) { // round: the last one, then the first
        this->_item = count > 0 ? (this->_item + 1) % count : 0;
        this->_svcButton = 0;
    } else if (event == ftxui::Event::ArrowUp) {    // round: the first one, then the last
        this->_item = count > 0 ? (this->_item + count - 1) % count : 0;
        this->_svcButton = 0;
    } else if (count > 0 && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight || event == ftxui::Event::Return
        || event == ftxui::Event::Character(' '))) {
        const cluster::Setting& setting = page.settings[static_cast<std::size_t>(this->_item)];
        if (setting.kind == cluster::SettingKind::Action) {
            if (event == ftxui::Event::Return || event == ftxui::Event::Character(' ')) this->settingsAction_(setting.key);
            return true;
        }
        const bool cycle = setting.kind == cluster::SettingKind::Bool || setting.kind == cluster::SettingKind::Choice;
        const bool number = setting.kind == cluster::SettingKind::Int || setting.kind == cluster::SettingKind::Float;
        if (event == ftxui::Event::Return && !cycle) {
            this->_edit = this->settingValue_(setting);
            this->_editing = true;
        } else if (cycle || (number && event != ftxui::Event::Return && event != ftxui::Event::Character(' '))) {
            this->setSetting_(setting, cluster::setting_next(setting, this->settingValue_(setting), event == ftxui::Event::ArrowLeft ? -1 : 1));
        }
    }
    return true;
}
