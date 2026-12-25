/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Plugins.cpp

File Description:
##  Terminal front-end: the plugins and skills browser
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

bool cluster::tty_ui::TtyUi::plugEvent_(const ftxui::Event& event)
{
    if (now_ms_() - this->_plugRead > 1000) this->plugLoad_(); // the core again (a sync, an install done)
    if (this->_plugAdd) { // a source typed: Tab completes, Enter adds, Esc back
        if (event == ftxui::Event::Escape) {
            this->_plugAdd = false;
            this->_plugHints.clear();
        } else if (event == ftxui::Event::Return) {
            this->_plugAdd = false;
            this->_plugHints.clear();
            this->plugAddSource_(this->_plugInput.text());
        } else if (event == ftxui::Event::Tab) {
            this->plugComplete_();
        } else {
            (void)this->_plugInput.key(event);
            this->_plugHints.clear();
        }
        return true;
    }
    const cluster::Json opened = this->plugOpened_();
    const cluster::Json sources = this->plugSources_();
    const cluster::Json items = opened.is_null() ? cluster::Json::array() : cluster::json_field(opened, "items", cluster::Json::array());
    const std::size_t count = opened.is_null() ? sources.size() : items.size();
    this->_plugSel = count == 0 ? 0 : std::min(this->_plugSel, count - 1);
    const cluster::Json source = !opened.is_null() ? opened : count > 0 ? sources[this->_plugSel] : cluster::Json(nullptr);
    const cluster::Json item = !opened.is_null() && count > 0 ? items[this->_plugSel] : cluster::Json(nullptr);
    const std::string slug = source.is_null() ? std::string() : source.value("slug", std::string());
    const std::filesystem::path root = !item.is_null() ? std::filesystem::path(item.value("path", source.value("dir", std::string())))
        : source.is_null() ? std::filesystem::path() : std::filesystem::path(source.value("dir", std::string()));
    const std::string confirm = this->_plugConfirm;
    this->_plugConfirm.clear();
    if (event == ftxui::Event::Escape || event == ftxui::Event::Character('q')) {
        if (this->_plugTree) {
            this->_plugTree = false;
        } else if (this->_plugFromSettings) { // opened from the settings: back there (their page, their line, the changes not saved)
            this->_plugFromSettings = false;
            this->settingsBack_();
        } else if (!opened.is_null()) { // back to the sources, on the one opened
            this->_plugSource.clear();
            this->_plugMarked.clear();
            this->_plugSel = this->_plugSrcSel;
            this->_plugFile.clear();
        } else {
            this->_mode = Mode::Normal;
        }
        return true;
    }
    if (this->_plugTree) { // the tree: ↑↓, Enter / → opens a folder or previews a file, ← closes / back to the list
        const std::vector<std::tuple<int, std::filesystem::path, bool>> nodes = this->plugNodes_(root);
        if (nodes.empty()) {
            this->_plugTree = false;
            return true;
        }
        this->_plugNode = std::min(this->_plugNode, nodes.size() - 1);
        const auto &[depth, path, dir] = nodes[this->_plugNode];
        if (event == ftxui::Event::ArrowUp) this->_plugNode = this->_plugNode > 0 ? this->_plugNode - 1 : 0;
        else if (event == ftxui::Event::ArrowDown) this->_plugNode = std::min(this->_plugNode + 1, nodes.size() - 1);
        else if (event == ftxui::Event::PageDown) this->_plugScroll += 10;
        else if (event == ftxui::Event::PageUp) this->_plugScroll = std::max(0, this->_plugScroll - 10);
        else if (event == ftxui::Event::Return || event == ftxui::Event::ArrowRight) {
            if (dir) {
                if (this->_plugOpen.contains(path.string())) this->_plugOpen.erase(path.string());
                else this->_plugOpen.insert(path.string());
            } else {
                this->_plugFile = path.string();
                this->_plugScroll = 0;
            }
        } else if (event == ftxui::Event::ArrowLeft) {
            if (dir && this->_plugOpen.contains(path.string())) this->_plugOpen.erase(path.string());
            else this->_plugTree = false;
        }
        return true;
    }
    // both levels: move, sync, the settings of the source
    if (event == ftxui::Event::ArrowUp || event == ftxui::Event::ArrowDown || event == ftxui::Event::PageUp || event == ftxui::Event::PageDown
        || event == ftxui::Event::Home || event == ftxui::Event::End) {
        const long step = event == ftxui::Event::ArrowUp ? -1 : event == ftxui::Event::ArrowDown ? 1 : event == ftxui::Event::PageUp ? -10 : event == ftxui::Event::PageDown ? 10
            : event == ftxui::Event::Home ? -100000 : 100000;
        this->_plugSel = count == 0 ? 0 : static_cast<std::size_t>(std::clamp<long>(static_cast<long>(this->_plugSel) + step, 0, static_cast<long>(count) - 1));
        this->_plugFile.clear();
        return true;
    }
    if (event == ftxui::Event::Character('u') && !slug.empty()) {
        this->_manager.pluginsRefresh(slug);
        this->status_("syncing " + slug + "… (pulled, listed again, the ticks applied)");
    } else if (event == ftxui::Event::Character('U')) {
        this->_manager.pluginsRefresh("");
        this->status_("syncing every source…");
    } else if (event == ftxui::Event::Character('s') && !slug.empty()) {
        const bool on = !source.value("auto", true);
        this->plugSet_({{"items", cluster::Json::array({{{"table", "auto"}, {"key", slug}, {"value", on}}})}}, slug + ": auto sync " + (on ? "on" : "off (by hand only: u)"));
    } else if (event == ftxui::Event::Character('p') && !slug.empty()) {
        const bool pause = !source.value("paused", false);
        this->plugSet_({{"items", cluster::Json::array({{{"table", "paused"}, {"key", slug}, {"value", pause}}})}},
            slug + (pause ? ": turned off (everything of it off, kept installed)" : ": turned on again"));
    } else if (event == ftxui::Event::Character('a') || (opened.is_null() && event.is_character() && (event.character() == "/" || event.character() == "~"
        || event.character() == "'" || event.character() == "\""))) {
        // a source typed, or a file / folder dropped on the terminal (its path pasted)
        this->_plugAdd = true;
        this->_plugInput.clear();
        if (event != ftxui::Event::Character('a')) this->_plugInput.insert(event.character());
    } else if (opened.is_null()) { // the sources
        if ((event == ftxui::Event::Return || event == ftxui::Event::ArrowRight) && !slug.empty()) {
            this->_plugSource = slug;
            this->_plugSrcSel = this->_plugSel;
            this->_plugSel = 0;
            this->_plugMarked.clear();
        } else if (event == ftxui::Event::Character('i') && !slug.empty()) {
            this->plugSet_({{"items", cluster::Json::array({{{"table", "select"}, {"key", slug + ":*"}, {"value", true}}})}}, "installing everything of " + slug + " (the new ones too)…");
        } else if (event == ftxui::Event::Character('r') && !slug.empty()) {
            if (confirm != "r" + slug) {
                this->_plugConfirm = "r" + slug;
                this->status_("r again: remove every plugin / skill of " + slug + " installed by " + cluster::display_name(), true);
            } else {
                cluster::Json changes = cluster::Json::array({{{"table", "select"}, {"key", slug + ":*"}, {"value", false}}});
                for (const cluster::Json& i: cluster::json_field(source, "items", cluster::Json::array()))
                    changes.push_back({{"table", "select"}, {"key", i.value("id", std::string())}, {"value", false}});
                this->plugSet_({{"items", changes}}, "removing everything of " + slug + "…");
            }
        } else if (event == ftxui::Event::Character('d') && !slug.empty()) {
            if (confirm != "d" + slug) {
                this->_plugConfirm = "d" + slug;
                this->status_("d again: drop the source " + slug + " (what it installed stays until removed: r first)", true);
            } else {
                std::vector<std::string> repos = this->_manager.config().pluginRepos;
                repos.erase(std::remove(repos.begin(), repos.end(), source.value("url", std::string())), repos.end());
                this->plugSet_({{"repos", repos}}, "source dropped: " + slug);
            }
        }
    } else { // the items of the source opened: a checklist
        std::vector<cluster::Json> targets;
        for (const cluster::Json& i: items)
            if (this->_plugMarked.contains(i.value("id", std::string()))) targets.push_back(i);
        if (targets.empty() && !item.is_null()) targets.push_back(item);
        if (event == ftxui::Event::ArrowLeft) {
            (void)this->plugEvent_(ftxui::Event::Escape);
        } else if (event == ftxui::Event::Character(' ') && !item.is_null()) {
            const std::string id = item.value("id", std::string());
            if (this->_plugMarked.contains(id)) this->_plugMarked.erase(id);
            else this->_plugMarked.insert(id);
            this->_plugSel = std::min(this->_plugSel + 1, count - 1); // the next one: several ticked in a row
        } else if (event == ftxui::Event::Character('A') || event == ftxui::Event::Character('*')) {
            if (this->_plugMarked.size() == items.size()) {
                this->_plugMarked.clear();
            } else {
                for (const cluster::Json& i: items)
                    this->_plugMarked.insert(i.value("id", std::string()));
            }
        } else if (event == ftxui::Event::Character('i') && !targets.empty()) {
            this->plugItems_(source, targets, "install");
            this->_plugMarked.clear();
        } else if (event == ftxui::Event::Character('r') && !targets.empty()) {
            this->plugItems_(source, targets, "remove");
            this->_plugMarked.clear();
        } else if (event == ftxui::Event::Character('e') && !targets.empty()) {
            const bool anyOff = std::any_of(targets.begin(), targets.end(), [](const cluster::Json& i) {return i.value("installed", false) && !i.value("enabled", true);});
            this->plugItems_(source, targets, anyOff ? "on" : "off");
            this->_plugMarked.clear();
        } else if ((event == ftxui::Event::Return || event == ftxui::Event::ArrowRight || event == ftxui::Event::Tab || event == ftxui::Event::Character('f'))
            && !item.is_null()) {
            this->_plugTree = true;
            this->_plugNode = 0;
            for (const char* first: {"SKILL.md", "README.md", ".claude-plugin/plugin.json"}) // its SKILL.md / README previewed at once
                if (std::filesystem::exists(root / first)) {
                    this->_plugFile = (root / first).string();
                    break;
                }
        }
    }
    return true;
}

ftxui::Elements cluster::tty_ui::TtyUi::plugPreview_(const std::string& file, const int height, const int width)
{
    // a file of a plugin / skill: its lines coloured by its language; Markdown drawn (headings, bullets, its code blocks)
    ftxui::Elements out;
    std::ifstream in(file);
    if (!in) return {ftxui::text(" (unreadable)") | ftxui::color(this->_theme.muted)};
    static const std::map<std::string, std::string> languages = {{".py", "python"}, {".sh", "bash"}, {".bash", "bash"}, {".zsh", "bash"}, {".js", "js"},
        {".ts", "ts"}, {".json", "json"}, {".yaml", "yaml"}, {".yml", "yaml"}, {".toml", "toml"}, {".cpp", "cpp"}, {".hpp", "cpp"}, {".c", "c"}, {".h", "c"},
        {".rs", "rust"}, {".go", "go"}, {".lua", "lua"}, {".md", "md"}, {".txt", "text"}, {".html", "html"}, {".css", "css"}, {".cmake", "cmake"}};
    const std::string ext = std::filesystem::path(file).extension().string();
    const std::string lang = languages.contains(ext) ? languages.at(ext) : std::string(std::filesystem::path(file).filename() == "CMakeLists.txt" ? "cmake" : "text");
    const bool markdown = lang == "md";
    std::string line;
    int n = 0;
    bool fence = false;
    bool front = false;
    std::string fenceLang;
    bool comment = false;
    const std::function<ftxui::Element(const std::vector<cluster::Cell>&)> cells = [](const std::vector<cluster::Cell>& list) {
        ftxui::Elements runs;
        for (const cluster::Cell& c: list)
            runs.push_back(ftxui::text(c.text) | ftxui::color(ftxui::Color::RGB((c.fg >> 16) & 255, (c.fg >> 8) & 255, c.fg & 255)));
        return ftxui::hbox(std::move(runs));
    };
    while (std::getline(in, line) && static_cast<int>(out.size()) < height) {
        for (std::size_t tab = line.find('\t'); tab != std::string::npos; tab = line.find('\t'))
            line.replace(tab, 1, "    ");
        ++n;
        if (n <= this->_plugScroll) {
            if (markdown && cluster::trim(line).starts_with("```")) fence = !fence;
            continue;
        }
        const std::string shown = cut_(line, static_cast<std::size_t>(std::max(10, width - 6)));
        const ftxui::Element number = ftxui::text(std::string(4 - std::min<std::size_t>(4, std::to_string(n).size()), ' ') + std::to_string(n) + " ")
            | ftxui::color(this->_theme.border);
        ftxui::Element body;
        if (!markdown) {
            body = cells(highlight_(shown, lang, this->_code, comment));
        } else if (n == 1 && cluster::trim(line) == "---") {
            front = true;
            body = ftxui::text(shown) | ftxui::color(this->_theme.muted);
        } else if (front) {
            if (cluster::trim(line) == "---") front = false;
            const std::size_t colon = shown.find(':');
            body = colon == std::string::npos ? ftxui::text(shown) | ftxui::color(this->_theme.muted)
                : ftxui::hbox({ftxui::text(shown.substr(0, colon + 1)) | ftxui::color(this->_theme.accent), ftxui::text(shown.substr(colon + 1)) | ftxui::color(this->_theme.muted)});
        } else if (cluster::trim(line).starts_with("```")) {
            fence = !fence;
            fenceLang = fence ? cluster::trim(cluster::trim(line).substr(3)) : std::string();
            body = ftxui::text(fence ? "╭─ " + (fenceLang.empty() ? std::string("code") : fenceLang) : "╰─") | ftxui::color(this->_theme.border);
        } else if (fence) {
            body = ftxui::hbox({ftxui::text("│ ") | ftxui::color(this->_theme.border), cells(highlight_(shown, fenceLang, this->_code, comment))});
        } else if (line.starts_with("#")) {
            const std::size_t at = shown.find_first_not_of('#');
            body = ftxui::text(at == std::string::npos ? std::string() : cluster::trim(shown.substr(at))) | ftxui::bold | ftxui::color(this->_theme.accent);
        } else if (cluster::trim(line).starts_with("- ") || cluster::trim(line).starts_with("* ")) {
            const std::size_t at = line.find_first_not_of(' ');
            body = ftxui::hbox({ftxui::text(std::string(at, ' ') + "• ") | ftxui::color(this->_theme.accent), ftxui::text(cluster::one_line(line.substr(at + 2),
                static_cast<std::size_t>(std::max(10, width - 8)))) | ftxui::color(this->_theme.text)});
        } else {
            body = ftxui::text(shown) | ftxui::color(this->_theme.text);
        }
        out.push_back(ftxui::hbox({number, body}));
    }
    return out;
}

void cluster::tty_ui::TtyUi::plugLoad_(void)
{
    try {
        const cluster::Json got = this->_manager.pluginsJson();
        if (got.is_object()) this->_plug = cluster::json_clean(got); // nothing told: the last ones kept
    } catch (const utils::exception::IException&) {} // the core away: the last ones kept
    this->_plugRead = now_ms_();
}

cluster::Json cluster::tty_ui::TtyUi::plugOpened_(void) const
{
    // the source opened (its items listed), else null
    for (const cluster::Json& s: this->plugSources_())
        if (!this->_plugSource.empty() && s.value("slug", std::string()) == this->_plugSource) return s;
    return nullptr;
}

void cluster::tty_ui::TtyUi::openPlugins_(void)
{
    this->plugLoad_();
    this->_plugFromSettings = false;
    this->_plugSource.clear();
    this->_plugMarked.clear();
    this->_plugConfirm.clear();
    this->_plugSel = 0;
    this->_plugTree = false;
    this->_plugAdd = false;
    this->_plugFile.clear();
    this->_mode = Mode::Plugins;
}

void cluster::tty_ui::TtyUi::plugSet_(const cluster::Json& changes, const std::string& done)
{
    // several ticks / settings written at once by the core (applied by it: installed, removed, turned on / off)
    try {
        this->_manager.pluginsSet(changes);
        this->status_(done);
    } catch (const utils::exception::IException& e) {
        this->status_(e.info(), true);
    }
    this->plugLoad_();
}

void cluster::tty_ui::TtyUi::plugItems_(const cluster::Json& source, const std::vector<cluster::Json>& targets, const std::string& action)
{
    // install / remove / on / off of the items given; a source installed whole ("all") unticked first, its other items kept
    cluster::Json changes = cluster::Json::array();
    const std::string slug = source.value("slug", std::string());
    std::set<std::string> ids;
    for (const cluster::Json& i: targets)
        ids.insert(i.value("id", std::string()));
    if (action == "remove" && source.value("all", false)) {
        changes.push_back({{"table", "select"}, {"key", slug + ":*"}, {"value", false}});
        for (const cluster::Json& i: cluster::json_field(source, "items", cluster::Json::array()))
            if (!ids.contains(i.value("id", std::string())) && i.value("wanted", false)) changes.push_back({{"table", "select"}, {"key", i.value("id", std::string())}, {"value", true}});
    }
    for (const std::string& id: ids) {
        if (action == "install" || action == "remove") changes.push_back({{"table", "select"}, {"key", id}, {"value", action == "install"}});
        if (action == "remove" || action == "on" || action == "off") changes.push_back({{"table", "off"}, {"key", id}, {"value", action == "off"}});
    }
    this->plugSet_({{"items", changes}}, action + ": " + std::to_string(ids.size()) + " of " + slug + "… (applied by the core, for the sessions started after it)");
}

std::vector<std::tuple<int, std::filesystem::path, bool>> cluster::tty_ui::TtyUi::plugNodes_(const std::filesystem::path& root) const
{
    // the tree of a folder: its opened folders unfolded (folders first, .git skipped), 600 rows at most
    std::vector<std::tuple<int, std::filesystem::path, bool>> nodes;
    std::function<void(const std::filesystem::path&, int)> walk = [&](const std::filesystem::path& dir, const int depth) {
        std::error_code error;
        std::vector<std::filesystem::path> dirs;
        std::vector<std::filesystem::path> files;
        for (const std::filesystem::directory_entry& e: std::filesystem::directory_iterator(dir, error)) {
            if (e.path().filename() == ".git" || e.path().filename() == ".xcluster-unpacked") continue;
            (e.is_directory(error) ? dirs : files).push_back(e.path());
        }
        std::sort(dirs.begin(), dirs.end());
        std::sort(files.begin(), files.end());
        for (const std::filesystem::path& d: dirs) {
            if (nodes.size() >= 600) return;
            nodes.emplace_back(depth, d, true);
            if (this->_plugOpen.contains(d.string())) walk(d, depth + 1);
        }
        for (const std::filesystem::path& f: files) {
            if (nodes.size() >= 600) return;
            nodes.emplace_back(depth, f, false);
        }
    };
    if (std::filesystem::is_directory(root)) walk(root, 0);
    return nodes;
}

void cluster::tty_ui::TtyUi::plugAddSource_(std::string source)
{
    // a link, a folder, a .zip (dropped on the terminal: its path, quoted or file://)
    source = cluster::trim(source);
    if (source.size() >= 2 && (source.front() == '\'' || source.front() == '"') && source.back() == source.front()) source = source.substr(1, source.size() - 2);
    if (source.starts_with("file://")) source = source.substr(7);
    for (std::size_t at = source.find("\\ "); at != std::string::npos; at = source.find("\\ ", at)) source.erase(at, 1);
    if (source.empty()) return;
    std::vector<std::string> repos = this->_manager.config().pluginRepos;
    if (std::find(repos.begin(), repos.end(), source) != repos.end()) {
        this->status_("already a source: " + source);
        return;
    }
    repos.push_back(source);
    this->plugSet_({{"repos", repos}}, "source added: " + source + " (listed in a moment: cloned / unpacked by the core)");
}

void cluster::tty_ui::TtyUi::plugComplete_(void)
{
    // Tab on a path: completed (folders, .zip), the choices shown when several
    std::string typed = this->_plugInput.text();
    if (cluster::plugin_kind(typed) == "git" && !typed.starts_with("/") && !typed.starts_with("~")) return;
    const std::filesystem::path full = cluster::expand_home(typed.empty() ? std::string("~/") : typed);
    const bool inside = typed.ends_with("/");
    const std::filesystem::path dir = inside ? full : full.parent_path();
    const std::string prefix = inside ? std::string() : full.filename().string();
    std::vector<std::string> names;
    std::error_code error;
    for (const std::filesystem::directory_entry& e: std::filesystem::directory_iterator(dir, error)) {
        const std::string name = e.path().filename().string();
        if (!name.starts_with(prefix) || (name.starts_with(".") && !prefix.starts_with("."))) continue;
        if (e.is_directory(error)) names.push_back(name + "/");
        else if (name.ends_with(".zip")) names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    this->_plugHints.assign(names.begin(), names.begin() + static_cast<long>(std::min<std::size_t>(names.size(), 12)));
    if (names.empty()) return;
    std::string common = names.front();
    for (const std::string& n: names)
        while (!n.starts_with(common)) common.pop_back();
    const std::string base = typed.substr(0, inside ? typed.size() : typed.rfind('/') == std::string::npos ? 0 : typed.rfind('/') + 1);
    this->_plugInput.set(base + common);
    if (names.size() == 1) this->_plugHints.clear();
}
