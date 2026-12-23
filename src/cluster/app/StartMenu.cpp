/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 22/10/2026 by @author Tsukini

File Name:
##  @file StartMenu.cpp

File Description:
##  The menu of the start of a terminal
\**************************************************************/

#include "cluster/control/Control.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/terminal.hpp>
#include <ftxui/dom/elements.hpp>
#include <filesystem>
#include <functional>
#include <sys/stat.h>
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <cctype>
#include <vector>
#include <map>
#include <set>

//----------------------------------------------------------------//
/* TOOLS */

namespace {
    struct MenuEntry {
        cluster::StartChoice choice;
        std::string key;            // the letter that picks it
        std::string title;
        std::string detail;
    };

    struct Seen {
        bool alive = false;
        std::size_t sessions = 0;
        std::size_t working = 0;
    };

    struct Instance {
        std::string name;
        Seen seen;
        std::size_t kept = 0;       // stopped: its sessions kept
        std::int64_t last = 0;      // its last use: the conversation of its global session written, else its state saved
        std::size_t trashed = 0;    // stopped: its sessions in its trash
        bool damaged = false;       // stopped: its state cannot be read (what it holds: not known)
        std::string folder{};       // the project folder most of its sessions work in ("": none)
        bool autonomous = false;    // its autonomous mode is on
    };

    // a core on its socket: its sessions (asked on that socket, this process back on its own afterwards)
    Seen look_(const std::filesystem::path& socket)
    {
        Seen seen;
        const char* before = std::getenv("XCLUSTER_SOCKET");
        const std::string saved = before != nullptr ? before : "";
        (void)::setenv("XCLUSTER_SOCKET", socket.c_str(), 1);
        try {
            seen.alive = cluster::Control::alive();
            if (seen.alive) {
                const cluster::Json answer = cluster::Control::request({{"cmd", "list"}});
                if (answer.value("ok", false) && answer.contains("data") && answer["data"].is_array())
                    for (const cluster::Json& s: answer["data"]) {
                        ++seen.sessions;
                        seen.working += s.value("state", std::string()) == "working" ? 1 : 0;
                    }
            }
        } catch (const utils::exception::IException&) {}
        if (before != nullptr) ::setenv("XCLUSTER_SOCKET", saved.c_str(), 1);
        else ::unsetenv("XCLUSTER_SOCKET");
        return seen;
    }

    std::string count_(const Seen& seen)
    {
        return std::to_string(seen.sessions) + " session" + (seen.sessions == 1 ? "" : "s") + (seen.working > 0 ? " · " + std::to_string(seen.working) + " working" : "");
    }

    // the sessions of the previous run (the state kept by the last one): the ones that come back
    std::size_t previous_(const std::filesystem::path& data)
    {
        const std::optional<cluster::Json> state = cluster::read_json(data / "state.json");
        std::size_t count = 0;
        if (!state || !state->is_object() || !state->contains("sessions") || !(*state)["sessions"].is_array()) return 0;
        for (const cluster::Json& spec: (*state)["sessions"]) {
            const bool global = spec.is_object() && spec.contains("global") && spec["global"].is_boolean() && spec["global"].get<bool>();
            const bool used = spec.is_object() && spec.contains("claude_id") && spec["claude_id"].is_string() && !spec["claude_id"].get<std::string>().empty();
            count += !global || used ? 1 : 0; // a shape not known: a session all the same
        }
        return count;
    }

    // what its stopped instance can still give back besides its sessions: its trash (the days it promises), a state that cannot be read, a log written
    void look_inside_(Instance& instance, const std::filesystem::path& data)
    {
        std::error_code error;
        if (std::filesystem::exists(data / "state.json", error)) {
            const std::optional<cluster::Json> state = cluster::read_json(data / "state.json");
            const bool lists = state && state->is_object() && (!state->contains("sessions") || (*state)["sessions"].is_array()) && (!state->contains("trash") || (*state)["trash"].is_array());
            instance.damaged = !lists;
            if (lists && state->contains("trash")) instance.trashed = (*state)["trash"].size();
        }
    }

    _nodiscard bool has_log_(const std::filesystem::path& data)
    {
        std::error_code error;
        for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(data / "logs", error))
            if (entry.file_size(error) > 0 && !error) return true;
        return false;
    }

    // what is written of a stopped instance: what it keeps, why it is still listed
    std::string kept_text_(const Instance& instance)
    {
        if (instance.damaged) return "its state cannot be read: kept, nothing deleted";
        if (instance.kept > 0 || instance.trashed == 0) return std::to_string(instance.kept) + " session" + (instance.kept == 1 ? "" : "s") + " kept";
        return std::to_string(instance.trashed) + " in its trash";
    }

    // when a data folder was last used: the transcript of its global session, else its saved state (unix seconds, 0: unknown)
    std::int64_t last_used_(const std::filesystem::path& data)
    {
        for (const char* name: {"logs/g.jsonl", "state.json"}) {
            struct stat info{};
            if (::stat((data / name).c_str(), &info) == 0) return static_cast<std::int64_t>(info.st_mtim.tv_sec);
        }
        return 0;
    }

    std::string ago_(const std::int64_t time)
    {
        return time > 0 ? "last used " + cluster::human_age(time) + " ago" : "never used";
    }

    // the data of the main one, from an independent instance too (<data>/instances/<name>)
    std::filesystem::path main_data_(void)
    {
        const bool inner = std::getenv("XCLUSTER_INSTANCE") != nullptr;
        return inner ? cluster::data_dir().parent_path().parent_path() : cluster::data_dir();
    }

    std::filesystem::path instances_(void)
    {
        return main_data_() / "instances";
    }

    // what tells one from another: the folder most of its sessions work in (the scratch ones of xcluster left out), its autonomous mode
    void read_about_(Instance& instance, const std::filesystem::path& data)
    {
        const std::optional<cluster::Json> state = cluster::read_json(data / "state.json");
        const std::string own = main_data_().string();
        std::map<std::string, std::size_t> folders;
        std::size_t most = 0;
        if (state && state->is_object() && state->contains("sessions") && (*state)["sessions"].is_array())
            for (const cluster::Json& spec: (*state)["sessions"]) {
                if (!spec.is_object() || !spec.contains("cwd") || !spec["cwd"].is_string()) continue;
                const std::string cwd = spec["cwd"].get<std::string>();
                if (cwd.empty() || cwd.starts_with(own)) continue;
                if (const std::size_t count = ++folders[cwd]; count > most) {
                    most = count;
                    instance.folder = cwd;
                }
            }
        const std::optional<cluster::Json> mode = cluster::read_json(data / "autonome.json");
        instance.autonomous = mode && mode->is_object() && mode->contains("on") && (*mode)["on"].is_boolean() && (*mode)["on"].get<bool>();
    }

    std::string describe_(const Instance& instance)
    {
        return (instance.folder.empty() ? std::string() : cluster::short_path(instance.folder) + " · ")
            + (instance.seen.alive ? "running · " + count_(instance.seen) : "stopped · " + kept_text_(instance))
            + " · autonomous " + (instance.autonomous ? "on" : "off") + " · " + ago_(instance.last);
    }

    // the independent instances worth listing: running, or stopped with something kept; prune: the empty ones (started and left at once) are removed, never
    // one whose state does not parse (what it holds is not known) nor one with a trash or a log (the trash promises its days)
    std::vector<Instance> scan_(const bool prune, std::set<std::string>& taken)
    {
        std::vector<Instance> instances;
        std::error_code error;
        for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(instances_(), error)) {
            if (!entry.is_directory(error) || entry.path().filename().string().starts_with(".")) continue; // .supervisor: its web access, not an instance
            Instance instance{entry.path().filename().string(), look_(entry.path() / "sock"), 0, last_used_(entry.path())};
            taken.insert(instance.name);
            if (!instance.seen.alive) {
                instance.kept = previous_(entry.path());
                look_inside_(instance, entry.path());
            }
            if (!instance.seen.alive && instance.kept == 0 && instance.trashed == 0 && !instance.damaged && !has_log_(entry.path())) {
                if (prune) std::filesystem::remove_all(entry.path(), error);
                continue;
            }
            read_about_(instance, entry.path());
            instances.push_back(instance);
        }
        std::sort(instances.begin(), instances.end(), [](const Instance& a, const Instance& b) {return a.name < b.name;});
        return instances;
    }

    // the main one as an entry of the chooser: what Enter does with it, what it is doing
    MenuEntry main_entry_(const Seen& running, const std::size_t previous, const std::string& restore)
    {
        Instance instance{"main", running, previous, last_used_(cluster::data_dir())};
        read_about_(instance, cluster::data_dir());
        const bool back = !running.alive && previous > 0 && restore != "never";
        const cluster::StartChoice::Kind kind = running.alive ? cluster::StartChoice::Kind::Open : back ? cluster::StartChoice::Kind::Restore : cluster::StartChoice::Kind::New;
        return {{kind, ""}, "m", cluster::display_name() + " (main) · " + (running.alive ? "connect" : back ? "restore the previous run" : "start"), describe_(instance)};
    }

    bool valid_name_(const std::string& name)
    {
        return !name.empty() && name.size() <= 32 && std::all_of(name.begin(), name.end(), [](const unsigned char c) {return std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.';})
            && name != "." && name != "..";
    }

}

//----------------------------------------------------------------//
/* FUNCTION */

_cold void cluster::start_instance(const std::string& name)
{
    // its own data folder and socket (the config stays the one of this install); no web access, no port taken from the main one
    const std::filesystem::path dir = instances_() / name;
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    (void)::setenv("XCLUSTER_DATA_DIR", dir.c_str(), 1);
    (void)::setenv("XCLUSTER_SOCKET", (dir / "sock").c_str(), 1);
    (void)::setenv("XCLUSTER_INSTANCE", name.c_str(), 1);
}

_cold bool cluster::has_instances(void)
{
    std::set<std::string> taken;
    return !scan_(false, taken).empty();
}

_cold std::string cluster::last_instance(void)
{
    std::ifstream file(main_data_() / "last-instance");
    std::string name;
    std::getline(file, name);
    std::error_code error;
    // one deleted since: the main one
    return valid_name_(name) && name != "main" && std::filesystem::is_directory(instances_() / name, error) ? name : std::string("main");
}

_cold void cluster::record_instance(void)
{
    const char* name = std::getenv("XCLUSTER_INSTANCE");
    std::error_code error;
    std::filesystem::create_directories(main_data_(), error);
    std::ofstream(main_data_() / "last-instance") << (name == nullptr ? "main" : name) << '\n';
}

_cold std::vector<std::pair<std::string, std::string>> cluster::other_instances(void)
{
    const char* mine = std::getenv("XCLUSTER_INSTANCE");
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto &[name, data]: cluster::instance_folders()) {
        if (name == (mine == nullptr ? "main" : mine)) continue;
        Instance instance{name, {}, 0, last_used_(data)};
        // asked on its own socket: no environment changed, the threads of this process running
        const std::filesystem::path socket = name != "main" ? data / "sock" : cluster::runtime_dir() / "control.sock";
        try {
            const cluster::Json answer = cluster::Control::requestAt(socket, {{"cmd", "list"}});
            instance.seen.alive = answer.value("ok", false);
            for (const cluster::Json& s: answer.value("data", cluster::Json::array())) {
                ++instance.seen.sessions;
                instance.seen.working += s.value("state", std::string()) == "working" ? 1 : 0;
            }
        } catch (const std::exception&) {}
        if (!instance.seen.alive) {
            instance.kept = previous_(data);
            look_inside_(instance, data);
            if (name != "main" && instance.kept == 0 && instance.trashed == 0 && !instance.damaged && !has_log_(data)) continue;
        }
        read_about_(instance, data);
        out.emplace_back(name, describe_(instance));
    }
    return out;
}

_cold cluster::StartChoice cluster::start_menu(const std::string& version, const std::string& restore, const bool chooser)
{
    const Seen running = look_(cluster::socket_path());
    const std::size_t previous = running.alive ? 0 : previous_(cluster::data_dir());
    const std::int64_t lastMain = last_used_(cluster::data_dir());
    std::set<std::string> taken;
    std::error_code error;
    std::vector<Instance> instances = scan_(true, taken);
    std::string suggestion = "indep-1";
    for (int i = 1; taken.contains(suggestion); suggestion = "indep-" + std::to_string(++i)) {}

    enum class View {Main, List, Name, Delete};
    View view = View::Main;
    View back = View::List;         // where the name and the delete views return to: the list, or the chooser
    int focus = 0;                  // the line under the cursor of the view
    int first = 0;                  // the first line shown of a long list
    std::string typed;              // the name being typed
    std::string problem;            // what is wrong with it
    std::string target;             // the independent instance asked to delete
    cluster::StartChoice picked{cluster::StartChoice::Kind::Quit, ""};
    ftxui::ScreenInteractive screen = ftxui::ScreenInteractive::Fullscreen();

    // the lines of the view in use: the main menu, or the independent instances then the new one
    const std::function<std::vector<MenuEntry>(void)> lines = [&]() {
        std::vector<MenuEntry> list;
        const MenuEntry fresh{{cluster::StartChoice::Kind::Independent, ""}, "n", "+ New independent instance…", "you name it; its own sessions and global session, nothing shared (no web access)"};
        const MenuEntry supervise{{cluster::StartChoice::Kind::Supervisor, ""}, "s", "Supervisor", "every " + cluster::display_name() + " of this computer at a glance: sessions, version, update"};
        const MenuEntry quit{{cluster::StartChoice::Kind::Quit, ""}, "q", "Quit", "nothing started"};
        if (view == View::List) {
            for (const Instance& instance: instances)
                list.push_back({{cluster::StartChoice::Kind::Independent, instance.name}, "", instance.name, describe_(instance)});
            list.push_back(fresh);
            return list;
        }
        if (chooser && !instances.empty()) { // the main one first (preselected), then the independent ones, a new one
            list.push_back(main_entry_(running, previous, restore));
            for (std::size_t i = 0; i < instances.size(); ++i)
                list.push_back({{cluster::StartChoice::Kind::Independent, instances[i].name}, i < 9 ? std::to_string(i + 1) : "", instances[i].name, "independent · " + describe_(instances[i])});
            list.push_back(fresh);
            if (!running.alive && previous > 0)
                list.push_back({{cluster::StartChoice::Kind::New, ""}, "f", cluster::display_name() + " (main), started fresh", "nothing restored: the previous sessions go to the trash"});
            list.push_back(supervise);
            list.push_back(quit);
            return list;
        }
        if (running.alive) list.push_back({{cluster::StartChoice::Kind::Open, ""}, "o", "Connect to the running " + cluster::display_name(), count_(running)});
        if (!running.alive && previous > 0)
            list.push_back({{cluster::StartChoice::Kind::Restore, ""}, "r", "Restore the previous run",
                std::to_string(previous) + " session" + (previous == 1 ? "" : "s") + " come back, the global conversation goes on · " + ago_(lastMain)});
        if (!running.alive)
            list.push_back({{cluster::StartChoice::Kind::New, ""}, "n", "Start new", previous > 0 ? "nothing restored: the previous sessions go to the trash" : "nothing to restore: an empty start"});
        list.push_back({{cluster::StartChoice::Kind::Open, "list"}, "i", std::string("Independent instances") + (instances.empty() ? "" : " (" + std::to_string(instances.size()) + ")"),
            instances.empty() ? "start one of its own: its own sessions and global session, nothing shared (no web access)" : "open one of yours, or start a new one"});
        list.push_back(supervise);
        list.push_back(quit);
        return list;
    };
    const std::function<bool(const std::string&)> valid = [](const std::string& name) {return valid_name_(name);};
    const std::function<std::string(const std::string&)> why = [&valid](const std::string& name) {
        // what is wrong with a name being typed (empty: nothing), checked again at every key (a deleted character included)
        if (name.empty() || valid(name)) return std::string();
        std::string bad;
        for (const unsigned char c: name)
            if (std::isalnum(c) == 0 && c != '-' && c != '_' && c != '.' && bad.find(static_cast<char>(c)) == std::string::npos) bad += static_cast<char>(c);
        std::string shown;
        for (const char c: bad)
            shown += (shown.empty() ? "" : ", ") + (c == ' ' ? std::string("space") : "'" + std::string(1, c) + "'");
        return (shown.empty() ? std::string() : shown + " not allowed: ") + "letters, digits, - _ . only";
    };
    const std::function<int(void)> room = []() {return std::max(2, (ftxui::Terminal::Size().dimy - 10) / 2);};   // the entries (two lines each) that fit

    ftxui::Component component = ftxui::Renderer([&]() {
        ftxui::Elements rows = {ftxui::text(" " + cluster::display_name() + " " + version + (view == View::Main ? "" : view == View::List ? " · independent instances" : view == View::Delete ? " · delete an independent instance" : " · new independent instance")) | ftxui::bold,
            ftxui::text("")};
        if (view == View::Delete) {
            const auto found = std::find_if(instances.begin(), instances.end(), [&](const Instance& i) {return i.name == target;});
            rows.push_back(ftxui::text("   Delete the independent instance \"" + target + "\"?") | ftxui::bold);
            rows.push_back(ftxui::text(found != instances.end() ? "   its " + (found->seen.alive ? std::to_string(found->seen.sessions) + " sessions" : kept_text_(*found))
                + ", its global conversation and its data go for good (the Claude Code conversations stay)" : "   it is gone already") | ftxui::dim);
            rows.push_back(ftxui::text(problem.empty() ? "" : "   " + problem) | ftxui::color(ftxui::Color::Red));
            rows.push_back(ftxui::text(""));
            rows.push_back(ftxui::text(" y / Enter delete · Esc / n keep it") | ftxui::dim);
            return ftxui::vbox(std::move(rows)) | ftxui::borderRounded | ftxui::size(ftxui::WIDTH, ftxui::GREATER_THAN, 70) | ftxui::center;
        }
        if (view == View::Name) {
            rows.push_back(ftxui::hbox({ftxui::text("   Name: "), ftxui::text(typed) | ftxui::bold, ftxui::text(typed.empty() ? suggestion : "") | ftxui::dim,
                ftxui::text("▏") | ftxui::blink}));
            rows.push_back(ftxui::text(problem.empty() ? "   letters, digits, - _ . (32 at most); an existing name opens that instance" : "   " + problem)
                | (problem.empty() ? ftxui::dim : ftxui::color(ftxui::Color::Red)));
            rows.push_back(ftxui::text(""));
            rows.push_back(ftxui::text(" Enter create (empty: " + suggestion + ") · Esc back") | ftxui::dim);
            return ftxui::vbox(std::move(rows)) | ftxui::borderRounded | ftxui::size(ftxui::WIDTH, ftxui::GREATER_THAN, 70) | ftxui::center;
        }
        const std::vector<MenuEntry> entries = lines();
        const int count = static_cast<int>(entries.size());
        const int visible = std::min(count, room());
        focus = std::clamp(focus, 0, count - 1);
        if (focus < first) first = focus;
        if (focus >= first + visible) first = focus - visible + 1;
        first = std::clamp(first, 0, std::max(0, count - visible));
        if (first > 0) rows.push_back(ftxui::text("   ↑ " + std::to_string(first) + " more") | ftxui::dim);
        for (int i = first; i < first + visible; ++i) {
            const bool on = i == focus;
            const MenuEntry& entry = entries[static_cast<std::size_t>(i)];
            const bool quit = entry.choice.kind == cluster::StartChoice::Kind::Quit;
            const std::string key = entry.key.empty() ? "" : "[" + entry.key + "] ";
            ftxui::Element title = ftxui::text((on ? " ❯ " : "   ") + key + entry.title + (on ? " ❮ " : "   "));
            title = on ? title | ftxui::bold | ftxui::color(ftxui::Color::Black) | ftxui::bgcolor(quit ? ftxui::Color::Red : ftxui::Color::Cyan)
                : title | ftxui::color(quit ? ftxui::Color::Red : ftxui::Color::White);
            rows.push_back(title);
            // its description wrapped under it (the menu keeps its width: 2-3 lines at most for a long one)
            rows.push_back(ftxui::hbox({ftxui::text("       "), ftxui::paragraph(entry.detail) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 68)}) | ftxui::dim);
        }
        if (first + visible < count) rows.push_back(ftxui::text("   ↓ " + std::to_string(count - first - visible) + " more") | ftxui::dim);
        rows.push_back(ftxui::text(""));
        rows.push_back(ftxui::text(view != View::Main ? " ↑ ↓ PgUp PgDn choose · Enter open · d delete · n new · Esc back"
            : chooser && !instances.empty() ? " ↑ ↓ choose · Enter · the key · d delete an instance · Esc quit" : " ↑ ↓ choose · Enter · the letter · Esc quit") | ftxui::dim);
        return ftxui::vbox(std::move(rows)) | ftxui::borderRounded | ftxui::size(ftxui::WIDTH, ftxui::GREATER_THAN, 70) | ftxui::center;
    });
    component = ftxui::CatchEvent(component, [&](const ftxui::Event& event) {
        if (event == ftxui::Event::CtrlC) {
            screen.Exit();
            return true;
        }
        if (view == View::Delete) {
            if (event == ftxui::Event::Character('y') || event == ftxui::Event::Return) {
                const auto found = std::find_if(instances.begin(), instances.end(), [&](const Instance& i) {return i.name == target;});
                if (found != instances.end() && found->seen.alive) {
                    problem = "it runs: close its terminals first";
                    return true;
                }
                std::error_code removed;
                std::filesystem::remove_all(instances_() / target, removed);
                instances.erase(std::remove_if(instances.begin(), instances.end(), [&](const Instance& i) {return i.name == target;}), instances.end());
                taken.erase(target);
                suggestion = "indep-1";
                for (int i = 1; taken.contains(suggestion); suggestion = "indep-" + std::to_string(++i)) {}
                problem.clear();
                view = back;
            } else if (event == ftxui::Event::Escape || event == ftxui::Event::Character('n')) {
                problem.clear();
                view = back;
            }
            return true;
        }
        if (view == View::Name) {
            if (event == ftxui::Event::Escape) {
                view = back;
                problem.clear();
            } else if (event == ftxui::Event::Backspace) {
                if (!typed.empty()) typed.pop_back();
                problem = why(typed);
            } else if (event == ftxui::Event::Return) {
                const std::string name = typed.empty() ? suggestion : typed;
                if (!valid(name)) {
                    problem = why(name);
                } else {
                    picked = {cluster::StartChoice::Kind::Independent, name};
                    screen.Exit();
                }
            } else if (event.is_character() && typed.size() < 32) {
                typed += event.character();
                problem = why(typed);
            }
            return true;
        }
        const std::vector<MenuEntry> entries = lines();
        const int count = static_cast<int>(entries.size());
        const std::function<void(int)> pick = [&](const int index) {
            const MenuEntry& entry = entries[static_cast<std::size_t>(index)];
            if (view == View::Main && entry.choice.instance == "list") { // the list of the independent instances
                view = View::List;
                focus = 0;
                first = 0;
            } else if (entry.choice.kind == cluster::StartChoice::Kind::Independent && entry.choice.instance.empty()) { // the new one: its name
                back = view;
                view = View::Name;
                typed.clear();
                problem.clear();
            } else {
                picked = entry.choice;
                screen.Exit();
            }
        };
        if (event == ftxui::Event::ArrowDown || (view == View::Main && event == ftxui::Event::Tab)) focus = (focus + 1) % count;
        else if (event == ftxui::Event::ArrowUp || (view == View::Main && event == ftxui::Event::TabReverse)) focus = (focus + count - 1) % count;
        else if (event == ftxui::Event::PageDown) focus = std::min(count - 1, focus + room());
        else if (event == ftxui::Event::PageUp) focus = std::max(0, focus - room());
        else if (event == ftxui::Event::Home) focus = 0;
        else if (event == ftxui::Event::End) focus = count - 1;
        else if (event == ftxui::Event::Return) pick(focus);
        else if ((event == ftxui::Event::Character('d') || event == ftxui::Event::Delete) && entries[static_cast<std::size_t>(focus)].choice.kind == cluster::StartChoice::Kind::Independent
            && !entries[static_cast<std::size_t>(focus)].choice.instance.empty()) {
            back = view;
            target = entries[static_cast<std::size_t>(focus)].choice.instance; // an instance (not the new one): asked before it goes
            problem.clear();
            view = View::Delete;
        } else if (event == ftxui::Event::Escape) {
            if (view == View::List) {
                view = View::Main;
                focus = 0;
                first = 0;
            } else {
                screen.Exit();
            }
        } else if (event.is_character())
            for (int i = 0; i < count; ++i)
                if (entries[static_cast<std::size_t>(i)].key == event.character()) pick(i);
        return true;
    });
    screen.Loop(component);
    return picked;
}

_cold cluster::StartChoice cluster::start_menu_buttons(const std::string& version, const std::string& restore, const bool chooser,
    const std::function<int(const std::string&, const std::string&, const std::vector<std::string>&, const int)>& choose)
{
    // the choices of the terminal menu for the window (its dialog): connect / restore / start new / an independent instance / quit
    const Seen running = look_(cluster::socket_path());
    const std::size_t previous = running.alive ? 0 : previous_(cluster::data_dir());
    std::set<std::string> taken;
    std::vector<Instance> instances = scan_(false, taken);
    std::vector<std::string> buttons;
    std::vector<cluster::StartChoice> picks;
    std::string text = cluster::display_name() + " " + version + "\n\n";
    std::string suggestion = "indep-1";
    for (int i = 1; taken.contains(suggestion); suggestion = "indep-" + std::to_string(++i)) {}
    const std::function<cluster::StartChoice(const std::string&, const int)> ask = [&](const std::string& title, const int preselected) {
        const int chosen = choose(title, text, buttons, preselected);
        return chosen < 0 || chosen >= static_cast<int>(picks.size()) ? cluster::StartChoice{cluster::StartChoice::Kind::Quit, ""} : picks[static_cast<std::size_t>(chosen)];
    };
    if (chooser && !instances.empty()) { // the main one first and preselected, then the independent ones, a new one
        const MenuEntry main = main_entry_(running, previous, restore);
        buttons.push_back(main.choice.kind == cluster::StartChoice::Kind::Open ? "Main: connect" : main.choice.kind == cluster::StartChoice::Kind::Restore ? "Main: restore" : "Main: start");
        picks.push_back(main.choice);
        text += "Main: " + main.detail + "\n";
        for (const Instance& instance: instances) {
            buttons.push_back(instance.name);
            picks.push_back({cluster::StartChoice::Kind::Independent, instance.name});
            text += instance.name + ": independent · " + describe_(instance) + "\n";
        }
        buttons.push_back("New instance (" + suggestion + ")");
        picks.push_back({cluster::StartChoice::Kind::Independent, suggestion});
        if (!running.alive && previous > 0) {
            buttons.push_back("Main: start fresh");
            picks.push_back({cluster::StartChoice::Kind::New, ""});
        }
        buttons.push_back("Supervisor");
        picks.push_back({cluster::StartChoice::Kind::Supervisor, ""});
        buttons.push_back("Quit");
        picks.push_back({cluster::StartChoice::Kind::Quit, ""});
        return ask(cluster::display_named("xcluster: which instance"), 0);
    }
    if (running.alive) {
        buttons.push_back("Connect");
        picks.push_back({cluster::StartChoice::Kind::Open, ""});
        text += "Connect: the running " + cluster::display_name() + " (" + count_(running) + ")\n";
    } else {
        if (previous > 0) {
            buttons.push_back("Restore");
            picks.push_back({cluster::StartChoice::Kind::Restore, ""});
            text += "Restore: " + std::to_string(previous) + " session" + (previous == 1 ? "" : "s") + " of the previous run come back\n";
        }
        buttons.push_back("Start new");
        picks.push_back({cluster::StartChoice::Kind::New, ""});
        text += std::string("Start new: ") + (previous > 0 ? "nothing restored (the previous sessions go to the trash)" : "an empty start") + "\n";
    }
    buttons.push_back("Independent…");
    picks.push_back({cluster::StartChoice::Kind::Open, "list"});
    text += "Independent: an instance of its own (its own sessions and global session, nothing shared)\n";
    buttons.push_back("Supervisor");
    picks.push_back({cluster::StartChoice::Kind::Supervisor, ""});
    text += "Supervisor: every " + cluster::display_name() + " of this computer at a glance (their sessions, version, update)\n";
    buttons.push_back("Quit");
    picks.push_back({cluster::StartChoice::Kind::Quit, ""});
    const cluster::StartChoice picked = ask(cluster::display_name(), static_cast<int>(buttons.size()) - 1);
    if (picked.instance != "list") return picked;
    // the independent instances: one of them, or a new one (its name: the next free indep-N)
    std::vector<std::string> names;
    std::string list = "Independent instances\n\n";
    for (const Instance& instance: instances) {
        names.push_back(instance.name);
        list += instance.name + ": " + describe_(instance) + "\n";
    }
    names.push_back("New (" + suggestion + ")");
    names.push_back("Back");
    const int which = choose(cluster::display_name() + ": independent instances", list + (instances.empty() ? "none yet\n" : ""), names, static_cast<int>(names.size()) - 1);
    if (which < 0) return {cluster::StartChoice::Kind::Quit, ""};
    if (which == static_cast<int>(names.size()) - 1) return cluster::start_menu_buttons(version, restore, chooser, choose);
    if (which == static_cast<int>(instances.size())) return {cluster::StartChoice::Kind::Independent, suggestion};
    return {cluster::StartChoice::Kind::Independent, instances[static_cast<std::size_t>(which)].name};
}
