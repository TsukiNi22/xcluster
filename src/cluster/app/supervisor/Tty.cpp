/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 25/10/2026 by @author Tsukini

File Name:
##  @file Tty.cpp

File Description:
##  The supervisor of the instances: its terminal front-end
\**************************************************************/

#define _Exception
#define _Attribute
#define _SManip
#include <utils/utils.hpp>
#include "cluster/app/supervisor/SupervisorShared.hpp"
#include "cluster/session/External.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/terminal.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <csignal>
#include <cstdlib>
#include <atomic>
#include <memory>
#include <thread>
#include <chrono>
#include <mutex>
#include <set>
#include <map>

namespace {

    // a selection of the mouse drawn on what is under it (its cells inverted)
    class Selected: public ftxui::Node {
        private:
            std::function<bool(int, int)> _in;
            std::string* _text;         // the text under the selection, at the last frame

        public:
            Selected(ftxui::Element child, std::function<bool(int, int)> in, std::string* text): ftxui::Node({std::move(child)}), _in(std::move(in)), _text(text) {}

            void ComputeRequirement(void) override
            {
                this->children_[0]->ComputeRequirement();
                this->requirement_ = this->children_[0]->requirement();
            }

            void SetBox(ftxui::Box box) override
            {
                ftxui::Node::SetBox(box);
                this->children_[0]->SetBox(box);
            }

            void Render(ftxui::Screen& screen) override
            {
                // drawn, then the cells selected inverted and their text kept (copied when the button is released)
                this->children_[0]->Render(screen);
                std::string text;
                for (int y = this->box_.y_min; y <= this->box_.y_max; ++y) {
                    std::string line;
                    bool any = false;
                    for (int x = this->box_.x_min; x <= this->box_.x_max; ++x) {
                        if (!this->_in(x, y)) continue;
                        any = true;
                        line += screen.PixelAt(x, y).character.empty() ? std::string(" ") : screen.PixelAt(x, y).character;
                        screen.PixelAt(x, y).inverted = !screen.PixelAt(x, y).inverted;
                    }
                    while (!line.empty() && line.back() == ' ')
                        line.pop_back();
                    if (any) text += (text.empty() ? "" : "\n") + line;
                }
                *this->_text = text;
            }
    };

    std::string repeat_(const std::string& piece, const int count)
    {
        std::string out;
        for (int i = 0; i < count; ++i)
            out += piece;
        return out;
    }

    std::string fixed_(const double value, const int digits)
    {
        std::ostringstream text;
        text.setf(std::ios::fixed);
        text.precision(digits);
        text << value;
        return text.str();
    }

    // what a thread of an action of the view uses: it may run longer than the view (w: 10 s, force: 25 s, P), and this process goes on as the interface of the instance chosen:
    // never its frame, gone by then
    struct ActionState {
        std::mutex mutex;
        std::string note;
        cluster::SupPerf perf;
        ftxui::ScreenInteractive* screen = nullptr; // null: the view is gone
    };

} // namespace

_cold int cluster::supervisor_tty(std::string& open)
{
    // every xcluster of this computer, read again every 1.5 s; F2: the details (their sessions); Enter: what to do with the one
    // chosen (a popup, the risky ones asked again); F1 the keys, F9 its web access (settings, devices), P the performance of the computer;
    // a device asking to come in: its popup; its own update: run again at once; quit: its web access closed with it
    ftxui::ScreenInteractive screen = ftxui::ScreenInteractive::Fullscreen();
    screen.ForceHandleCtrlC(false); // Ctrl+C quits through q (its web access closed with it)
    screen.ForceHandleCtrlZ(false);
    const std::shared_ptr<ActionState> shared = std::make_shared<ActionState>();
    shared->screen = &screen;
    std::mutex& mutex = shared->mutex;
    std::vector<cluster::SupInstance> all = cluster::supervisor_scan();
    std::string installed = cluster::supervisor_installed();
    cluster::Json webState = cluster::supervisor_web_state();
    std::vector<cluster::SupAgent> agents = cluster::supervisor_agents(); // the agents running outside xcluster
    bool details = false;
    int focus = 0;
    std::string& note = shared->note;
    enum class Pop {None, Menu, Confirm, Help, Web, Perf};
    Pop pop = Pop::None;
    std::vector<std::pair<std::string, std::string>> menu; // <label, action> of the popup of the one chosen
    int menuAt = 0;
    std::string confirmAction;      // asked again: its action, its text
    std::string confirmText;
    std::string confirmName;
    bool confirmYes = false;
    int webTab = 0;                 // F9: 0 settings, 1 devices
    int webAt = 0;
    bool editing = false;
    std::string edit;
    std::set<std::string> asked;    // the devices already shown in an approval popup (answered or put aside)
    std::set<std::string> picked;   // F9 > Devices: the ticked ones ("<list>:<id>")
    std::function<std::string(void)> confirmWork; // asked again: what it runs (else a supervisor action)
    bool confirmToWeb = false;      // back to F9 after it
    ftxui::Box codeBox;             // the address / code of the header: a click copies the code
    struct Drag {
        int x0 = 0;
        int y0 = 0;
        int x1 = 0;
        int y1 = 0;
        bool on = false;            // the button held
        bool shown = false;         // drawn (kept after the copy until the next click)
    } drag;
    std::string selection;          // the text under it, read while it is drawn
    cluster::Json approve;          // the device waiting now (its popup)
    int approveAt = 0;
    cluster::SupPerf& perf = shared->perf;
    std::atomic<bool> perfOn{false};
    std::atomic<bool> running{true};
    std::atomic<bool> updated{false};
    // the view ends (the lock held): nothing posts to it any more, FTXUI drops what a post goes through once it has left
    const std::function<void(void)> leave = [&]() {
        if (shared->screen == nullptr) return;
        shared->screen = nullptr;
        screen.Exit();
    };
    std::thread reader = cluster::guarded([&]() {
        cluster::SupPerf meter;
        while (running) {
            for (int i = 0; i < 15 && running; ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (!running) break;
            std::vector<cluster::SupInstance> fresh = cluster::supervisor_scan();
            const std::string disk = cluster::supervisor_installed();
            const cluster::Json web = cluster::supervisor_web_state();
            std::vector<cluster::SupAgent> outside = cluster::supervisor_agents();
            if (perfOn) cluster::supervisor_perf(meter, fresh);
            {
                std::lock_guard<std::mutex> lock(mutex);
                all = std::move(fresh);
                installed = disk;
                webState = web;
                agents = std::move(outside);
                if (perfOn) perf = meter;
            }
            std::lock_guard<std::mutex> lock(mutex);
            if (cluster::version_compare(disk, CLUSTER_VERSION) > 0) { // its own update: run again on the new binary, nothing to keep
                updated = true;
                leave();
                break;
            }
            if (shared->screen != nullptr) shared->screen->PostEvent(ftxui::Event::Custom);
        }
    });
    const std::function<void(const std::function<std::string(void)>&)> background = [&](const std::function<std::string(void)>& work) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            note = "…";
        }
        cluster::guarded([shared, work]() {
            std::string done;
            try {
                done = work();
            } catch (const std::exception& e) {
                done = e.what();
            }
            std::lock_guard<std::mutex> lock(shared->mutex);
            shared->note = cluster::one_line(done, 200);
            if (shared->screen != nullptr) shared->screen->PostEvent(ftxui::Event::Custom);
        }).detach();
    };
    const std::function<void(const std::string&, const std::string&)> act = [&](const std::string& name, const std::string& action) {
        background([name, action]() {
            return action.ends_with("*") ? cluster::supervisor_act("*", action.substr(0, action.size() - 1)) : cluster::supervisor_act(name, action);
        });
    };
    const std::function<const cluster::SupInstance*(void)> chosen = [&]() -> const cluster::SupInstance* {
        if (all.empty() || focus >= static_cast<int>(all.size())) return nullptr;
        return &all[static_cast<std::size_t>(std::max(0, focus))];
    };
    const std::function<const cluster::SupAgent*(void)> chosenAgent = [&]() -> const cluster::SupAgent* { // the focus on an outside agent
        const int at = focus - static_cast<int>(all.size());
        return at >= 0 && at < static_cast<int>(agents.size()) ? &agents[static_cast<std::size_t>(at)] : nullptr;
    };
    const std::function<void(const std::string&, const std::string&, const std::string&)> ask_again = [&](const std::string& name, const std::string& action,
        const std::string& text) {
        confirmName = name;
        confirmAction = action;
        confirmText = text;
        confirmYes = false;
        pop = Pop::Confirm;
    };
    // the colours: the kind (the main one, an independent one), the state (its face like a session's: >_< working, •_• ! waiting for you...)
    const ftxui::Color accent = ftxui::Color::RGB(125, 156, 240);
    const ftxui::Color teal = ftxui::Color::RGB(94, 200, 190);
    const ftxui::Color warn = ftxui::Color::RGB(240, 168, 104);
    const ftxui::Color ok = ftxui::Color::RGB(111, 207, 151);
    const ftxui::Color bad = ftxui::Color::RGB(244, 113, 116);
    const ftxui::Color busy = ftxui::Color::RGB(187, 140, 242);
    const ftxui::Color muted = ftxui::Color::RGB(130, 136, 148);
    const ftxui::Color lit = ftxui::Color::RGB(36, 48, 74);
    const std::function<std::pair<std::string, ftxui::Color>(const cluster::SupInstance&)> face = [&](const cluster::SupInstance& it) {
        if (!it.alive) return std::pair<std::string, ftxui::Color>{"z_z", muted};
        if (it.upgrading) return std::pair<std::string, ftxui::Color>{"^_^ ⟳", accent};
        if (it.waiting > 0) return std::pair<std::string, ftxui::Color>{"•_• !", warn};
        if (it.errors > 0) return std::pair<std::string, ftxui::Color>{"o_o", bad};
        if (it.working > 0) return std::pair<std::string, ftxui::Color>{">_<", ok};
        if (it.background > 0) return std::pair<std::string, ftxui::Color>{">_< ~", busy};
        return std::pair<std::string, ftxui::Color>{"-_-", muted};
    };
    const std::function<ftxui::Element(const std::string&, ftxui::Elements)> popup = [&](const std::string& title, ftxui::Elements body) {
        ftxui::Elements rows = {ftxui::text(" " + title + " ") | ftxui::bold | ftxui::color(accent), ftxui::separator()};
        for (ftxui::Element& e: body)
            rows.push_back(std::move(e));
        return ftxui::vbox(std::move(rows)) | ftxui::borderRounded | ftxui::bgcolor(ftxui::Color::RGB(24, 26, 31)) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 100)
            | ftxui::clear_under | ftxui::center;
    };
    const std::function<std::vector<cluster::Setting>(void)> web_settings = []() {
        // the settings of the web access, the port of the supervisor in place of the one of the main xcluster
        std::vector<cluster::Setting> out;
        const cluster::Config config = cluster::supervisor_detail::loaded_();
        for (const cluster::SettingsPage& page: cluster::settings_pages(config))
            for (const cluster::Setting& s: page.settings)
                if (s.section == "web" && s.kind != cluster::SettingKind::Action && s.key != "port" && s.key != "tty_port" && s.key != "enabled") out.push_back(s);
        std::stable_partition(out.begin(), out.end(), [](const cluster::Setting& s) {return s.key == "supervisor_port";});
        return out;
    };
    std::vector<cluster::Setting> webList = web_settings();
    const std::function<void(const cluster::Setting&, const std::string&)> set_web = [&](const cluster::Setting& given, const std::string& value) {
        const cluster::Setting s = given; // it may be a row of webList, replaced below
        const std::string error = cluster::setting_check(s, value);
        if (!error.empty()) {
            note = s.label + ": " + error;
            return;
        }
        cluster::Config config = cluster::supervisor_detail::loaded_();
        (void)cluster::settings_set(config, "web", s.key, value);
        webList = web_settings();
        note = s.label + " = " + value + cluster::display_named(" (every xcluster of this computer; the supervisor's access: closed and opened again to use it)");
    };
    const std::function<std::vector<cluster::Json>(void)> web_rows = [&]() { // F9 > Devices: connected / waiting, trusted, banned
        std::vector<cluster::Json> rows;
        for (const char* list: {"devices", "trusted", "banned"})
            for (const cluster::Json& d: webState.value(list, cluster::Json::array())) {
                cluster::Json one = d;
                one["list"] = list;
                rows.push_back(one);
            }
        return rows;
    };
    const std::function<void(void)> copy_code = [&]() { // the code in the clipboards (the desktop's, the terminal's: OSC 52, over ssh too)
        std::string digits;
        for (const char c: webState.value("pin", std::string()))
            if (c >= '0' && c <= '9') digits += c;
        if (digits.empty()) {
            note = "no code: the web access is closed (w opens it)";
            return;
        }
        const bool desktop = cluster::copy_text(digits);
        const std::string osc = "\x1b]52;c;" + utils::smanip::codec::Base64Codec().encode(digits) + "\a";
        (void)!::write(STDOUT_FILENO, osc.data(), osc.size());
        note = "code " + webState.value("pin", std::string()) + " copied" + (desktop ? "" : " (terminal clipboard)");
    };
    ftxui::Component view = ftxui::Renderer([&]() {
        std::lock_guard<std::mutex> lock(mutex);
        const bool webOn = webState.value("on", false);
        ftxui::Elements rows;
        rows.push_back(ftxui::hbox({ftxui::text(cluster::display_named(" ^_^ xcluster supervisor ")) | ftxui::bold | ftxui::color(accent),
            ftxui::text(std::string(CLUSTER_VERSION) + (installed != CLUSTER_VERSION ? " (installed " + installed + ")" : "")) | ftxui::color(muted), ftxui::filler(),
            (ftxui::text(webOn ? " web " + webState.value("url", std::string()) + (webState.value("remote_ok", false) ? " · " + webState.value("remote_url", std::string()) : "")
                + "  code " + webState.value("pin", std::string()) + " " : " web off ") | ftxui::color(webOn ? teal : muted)) | ftxui::reflect(codeBox),
            ftxui::text("· " + std::string(details ? "details" : "normal") + " (F2) · F1 help ") | ftxui::color(muted)}));
        rows.push_back(ftxui::separator() | ftxui::color(ftxui::Color::RGB(48, 52, 59)));
        for (std::size_t i = 0; i < all.size(); ++i) {
            const cluster::SupInstance& it = all[i];
            const bool selected = static_cast<int>(i) == focus;
            const std::pair<std::string, ftxui::Color> f = face(it);
            const std::string state = !it.alive ? "stopped · " + std::to_string(it.kept) + " session(s) kept" : std::to_string(it.sessions.size()) + " sessions · "
                + std::to_string(it.working) + " working · " + std::to_string(it.idle) + " idle · " + std::to_string(it.waiting) + " waiting for you · "
                + std::to_string(it.background) + " background" + (it.queued > 0 ? " · " + std::to_string(it.queued) + " queued" : "") + (it.errors > 0 ? " · " + std::to_string(it.errors) + " error" : "");
            std::string update;
            if (it.upgrading) update = "  ⟳ updating";
            else if (it.alive && cluster::version_compare(it.version, installed) < 0) update = "  ⬆ " + installed;
            ftxui::Element row = ftxui::hbox({ftxui::text(selected ? " ▌" : "  ") | ftxui::color(accent), ftxui::text(f.first) | ftxui::color(f.second) | ftxui::bold
                | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 7), ftxui::text(it.main ? "◆ " : "◇ ") | ftxui::color(it.main ? accent : teal),
                ftxui::text(it.name) | ftxui::bold | ftxui::color(it.main ? accent : teal) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 18),
                ftxui::text(it.main ? "main" : "independent") | ftxui::color(muted) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 13),
                ftxui::text(it.alive ? it.version : "-") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 9),
                ftxui::paragraph(state) | ftxui::color(it.alive ? ftxui::Color::RGB(200, 203, 210) : muted) | ftxui::flex, // a narrow terminal: wrapped, never cut
                ftxui::text(update) | ftxui::color(accent), ftxui::text(it.web ? "  ◉ web" : "") | ftxui::color(teal)});
            // the list scrolled to it with its details under it (its sessions shown with it, as far as the screen holds them)
            ftxui::Elements block = {selected ? row | ftxui::bgcolor(lit) : row};
            const std::function<void(void)> put = [&rows, &block, selected]() {rows.push_back(selected ? ftxui::vbox(std::move(block)) | ftxui::focus : ftxui::vbox(std::move(block)));};
            if (!details || !it.alive) {
                put();
                continue;
            }
            block.push_back(ftxui::text("              pid " + std::to_string(it.pid) + (it.web ? " · " + it.url : "") + (it.offered.empty() ? "" : " · offered " + it.offered))
                | ftxui::color(muted));
            for (const cluster::Json& s: it.sessions) {
                const std::string st = s.value("state", std::string());
                const bool asking = s.value("asking", 0) > 0;
                const bool global = s.value("name", std::string()) == "global";
                const std::string mark = asking ? "•_• !" : st == "working" || st == "starting" ? ">_<" : st == "error" ? "o_o" : s.value("background", false) ? ">_< ~" : "-_-";
                const ftxui::Color tint = asking ? warn : st == "working" || st == "starting" ? ok : st == "error" ? bad : s.value("background", false) ? busy : muted;
                std::string line = (asking ? std::string("waits for you (a question / a permission)") : s.value("background", false) ? std::string("idle, its background runs") : st);
                if (s.value("queued", 0) > 0) line += " · " + std::to_string(s.value("queued", 0)) + " queued";
                if (s.value("agents", 0) > 0) line += " · " + std::to_string(s.value("agents", 0)) + " agent(s)";
                if (s.value("shells", 0) > 0) line += " · " + std::to_string(s.value("shells", 0)) + " shell(s)";
                if (s.value("keep_warm", false)) line += " · ♨";
                if (!s.value("model", std::string()).empty()) line += " · " + s.value("model", std::string());
                block.push_back(ftxui::hbox({ftxui::text("              "), ftxui::text(mark) | ftxui::color(tint) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 7),
                    ftxui::text((global ? "◆ " : "  ") + cluster::one_line(s.value("name", std::string()), 22)) | (global ? ftxui::bold : ftxui::nothing)
                    | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 26), ftxui::paragraph(line) | ftxui::color(tint) | ftxui::flex}));
            }
            put();
        }
        // the agents of this computer outside xcluster (their own terminals): a coloured dot for their state
        rows.push_back(ftxui::text(""));
        rows.push_back(ftxui::hbox({ftxui::text(" Other agents on this computer ") | ftxui::bold | ftxui::color(accent),
            ftxui::text(agents.empty() ? "none running" : std::to_string(agents.size()) + " running · Enter: its choices (Cancel first)") | ftxui::color(muted)}));
        // the title of an agent: the room left by the other columns (never squeezing them)
        const int room = std::max(16, ftxui::Terminal::Size().dimx - 2 - 3 - 12 - 22 - 34 - 30);
        for (std::size_t i = 0; i < agents.size(); ++i) {
            const cluster::SupAgent& a = agents[i];
            const bool selected = static_cast<int>(all.size() + i) == focus;
            const ftxui::Color dot = a.state == "working" ? ok : a.state == "question" ? warn : a.state == "background" ? busy : muted;
            const std::string state = a.state == "question" ? "waits for you" : a.state == "background" ? "its background runs" : a.state;
            ftxui::Element row = ftxui::hbox({ftxui::text(selected ? " ▌" : "  ") | ftxui::color(accent), ftxui::text("●  ") | ftxui::color(dot),
                ftxui::text(a.agent) | ftxui::bold | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 12), ftxui::text(state) | ftxui::color(dot) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 22),
                ftxui::text(cluster::one_line(cluster::short_path(a.cwd), 32) + "  ") | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 34), ftxui::text(cluster::one_line(a.title, room)) | ftxui::color(ftxui::Color::RGB(200, 203, 210)),
                ftxui::filler(), ftxui::text(a.pid > 0 ? "pid " + std::to_string(a.pid) + (a.tty.empty() ? "" : " · " + a.tty) + " · " + fixed_(a.cpu, 0) + " % " : a.tty + " ") | ftxui::color(muted)});
            rows.push_back(selected ? row | ftxui::bgcolor(lit) | ftxui::focus : row); // the list scrolled to it
            if (!a.needs.empty()) // what it waits for, in full under it
                rows.push_back(ftxui::hbox({ftxui::text("      needs: ") | ftxui::color(warn), ftxui::paragraph(a.needs) | ftxui::color(warn) | ftxui::flex}));
        }
        // the title and the keys stay; the list between them scrolls with the choice (many instances, their sessions, the other agents)
        ftxui::Elements page = {rows[0], rows[1]};
        rows.erase(rows.begin(), rows.begin() + 2);
        page.push_back(ftxui::vbox(std::move(rows)) | ftxui::vscroll_indicator | ftxui::frame | ftxui::flex);
        if (!note.empty()) page.push_back(ftxui::text(" " + note) | ftxui::color(teal));
        page.push_back(ftxui::paragraph(" ↑↓ choose · Enter what to do · u / U update (all) · F2 details · F9 web · P performance · F1 help · q quit") | ftxui::color(muted));
        ftxui::Element base = ftxui::vbox(std::move(page));
        ftxui::Element over = ftxui::emptyElement();
        if (pop == Pop::Menu && chosenAgent() != nullptr) {
            const cluster::SupAgent& a = *chosenAgent();
            ftxui::Elements body = {ftxui::text(" " + a.agent + " · " + cluster::short_path(a.cwd) + " · " + (a.pid > 0 ? "pid " + std::to_string(a.pid) : a.tty))
                | ftxui::color(muted),
                ftxui::text(" " + cluster::one_line(a.title.empty() ? std::string("(no conversation found)") : a.title, 80))};
            if (!a.needs.empty()) body.push_back(ftxui::paragraph(" needs: " + a.needs) | ftxui::color(warn) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 90));
            body.push_back(ftxui::text(""));
            for (std::size_t i = 0; i < menu.size(); ++i) {
                const bool on = static_cast<int>(i) == menuAt;
                ftxui::Element line = ftxui::text((on ? " ❯ " : "   ") + menu[i].first + " ");
                body.push_back(on ? line | ftxui::bgcolor(lit) | ftxui::bold : line);
            }
            body.push_back(ftxui::text(""));
            body.push_back(ftxui::text(" ↑↓ choose · Enter do it · Esc cancel") | ftxui::color(muted));
            over = popup(a.agent + cluster::display_named(" outside xcluster"), std::move(body));
        } else if (pop == Pop::Menu && chosen() != nullptr) {
            const cluster::SupInstance& it = *chosen();
            ftxui::Elements body = {ftxui::text(" " + std::string(it.main ? cluster::display_named("◆ the main xcluster") : "◇ an independent instance") + " · " + (it.alive ? it.version + " · "
                + std::to_string(it.sessions.size()) + " session(s)" : std::string("stopped"))) | ftxui::color(muted), ftxui::text("")};
            for (std::size_t i = 0; i < menu.size(); ++i) {
                const bool on = static_cast<int>(i) == menuAt;
                const bool risky = menu[i].second == "stop" || menu[i].second == "force";
                ftxui::Element line = ftxui::text((on ? " ❯ " : "   ") + menu[i].first + " ") | ftxui::color(risky ? warn : ftxui::Color::RGB(220, 222, 228));
                body.push_back(on ? line | ftxui::bgcolor(lit) | ftxui::bold : line);
            }
            body.push_back(ftxui::text(""));
            body.push_back(ftxui::text(" ↑↓ choose · Enter do it · Esc cancel") | ftxui::color(muted));
            over = popup(it.name, std::move(body));
        } else if (pop == Pop::Confirm) {
            ftxui::Elements body = {ftxui::paragraph(" " + confirmText) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 70), ftxui::text(""),
                ftxui::hbox({ftxui::text("   "), ftxui::text(" Yes ") | (confirmYes ? ftxui::bgcolor(warn) | ftxui::color(ftxui::Color::Black) | ftxui::bold : ftxui::color(warn)),
                    ftxui::text("   "), ftxui::text(" No ") | (!confirmYes ? ftxui::bgcolor(accent) | ftxui::color(ftxui::Color::Black) | ftxui::bold : ftxui::color(accent))}),
                ftxui::text(""), ftxui::text(" ←→ choose · Enter · y / n · Esc no") | ftxui::color(muted)};
            over = popup("Sure?", std::move(body));
        } else if (pop == Pop::Help) {
            ftxui::Elements body;
            for (const auto &[key, what]: std::vector<std::pair<std::string, std::string>>{{"↑ ↓", cluster::display_named("choose a xcluster")}, {"Enter", "what to do with it: open, update, force, stop, start (asked again)"},
                {"u / U", "its smooth update / every one behind the binary installed"}, {"f / F", "force its switch / every one behind (asked again)"},
                {"s / S", "stop it (asked again) / start a stopped one"}, {"F2", "normal / details (the sessions of each one)"},
                {"w", "the web access of the supervisor on / off"}, {"F9", "the web access: its settings, its outside address (tailscale / router), its devices"}, {"D", "the devices of its web access (tick, kick, ban, unban, untrust, allow)"},
                {"c / a click", "the code of its web access copied (on the address at the top)"},
                {"P", "the performance of the computer, live (CPU, memory, GPU, disk)"}, {"↓ below", cluster::display_named("the other agents of the computer (Claude Code, Codex, Ollama...): Enter opens one in xcluster")}, {"F1", "this help"}, {"q / Esc / Ctrl+C", "quit (its web access closed with it)"}, {"mouse", "a drag selects, released: copied"}})
                body.push_back(ftxui::hbox({ftxui::text("  " + key) | ftxui::bold | ftxui::color(accent) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 12), ftxui::text(what)}));
            body.push_back(ftxui::text(""));
            body.push_back(ftxui::hbox({ftxui::text("  faces  ") | ftxui::color(muted), ftxui::text(">_< working  ") | ftxui::color(ok), ftxui::text("•_• ! waits for you  ") | ftxui::color(warn),
                ftxui::text(">_< ~ background  ") | ftxui::color(busy), ftxui::text("o_o error  ") | ftxui::color(bad), ftxui::text("-_- idle  z_z stopped") | ftxui::color(muted)}));
            body.push_back(ftxui::hbox({ftxui::text("  kinds  ") | ftxui::color(muted), ftxui::text(cluster::display_named("◆ the main xcluster  ")) | ftxui::color(accent),
                ftxui::text("◇ an independent instance  ") | ftxui::color(teal), ftxui::text("◆ global: the global session") | ftxui::bold}));
            body.push_back(ftxui::text(""));
            body.push_back(ftxui::text(" any key closes it") | ftxui::color(muted));
            over = popup("Keys", std::move(body));
        } else if (pop == Pop::Web) {
            ftxui::Elements body = {ftxui::hbox({ftxui::text(webTab == 0 ? " [Settings] " : "  Settings  ") | (webTab == 0 ? ftxui::bold | ftxui::color(accent) : ftxui::color(muted)),
                ftxui::text(webTab == 1 ? " [Devices] " : "  Devices  ") | (webTab == 1 ? ftxui::bold | ftxui::color(accent) : ftxui::color(muted)), ftxui::filler(),
                ftxui::text(webOn ? webState.value("url", std::string()) + "  code " + webState.value("pin", std::string()) : std::string("closed (w opens it)")) | ftxui::color(webOn ? teal : muted)}),
                ftxui::text("")};
            if (webOn) { // beyond the LAN: its address, else why not (tailscale down, the router refused...)
                const std::string mode = cluster::supervisor_detail::loaded_().web.remote;
                if (mode != "off" && !mode.empty())
                    body.insert(body.begin() + 1, ftxui::hbox({ftxui::text(" outside (" + mode + ") ") | ftxui::color(muted),
                        ftxui::text(webState.value("remote_ok", false) ? webState.value("remote_url", std::string()) : "✗ " + cluster::one_line(webState.value("remote", std::string("not reached")), 90))
                            | ftxui::color(webState.value("remote_ok", false) ? ok : warn)}));
            }
            if (webTab == 0) {
                const cluster::Config config = cluster::supervisor_detail::loaded_();
                for (std::size_t i = 0; i < webList.size(); ++i) {
                    const cluster::Setting& s = webList[i];
                    const bool on = static_cast<int>(i) == webAt;
                    std::string value = on && editing ? edit + "▏" : s.value(config);
                    if (!editing || !on) value = s.kind == cluster::SettingKind::Bool ? (value == "true" ? "● on" : "○ off") : s.kind == cluster::SettingKind::Choice ? "‹ " + value + " ›" : value;
                    ftxui::Element line = ftxui::hbox({ftxui::text(on ? " ❯ " : "   "), ftxui::text(s.label) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 34),
                        ftxui::text(value) | ftxui::color(on ? accent : ftxui::Color::RGB(200, 203, 210))});
                    body.push_back(on ? line | ftxui::bgcolor(lit) : line);
                }
                if (webAt >= 0 && webAt < static_cast<int>(webList.size()))
                    body.push_back(ftxui::paragraph(" " + cluster::one_line(webList[static_cast<std::size_t>(webAt)].description, 300)) | ftxui::color(muted)
                        | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 96));
                body.push_back(ftxui::text(cluster::display_named(" shared by every xcluster of this computer (but its port); the access closed and opened again uses them")) | ftxui::color(muted));
                body.push_back(ftxui::text(" ↑↓ · Enter edit / switch · ←→ a choice · Tab devices · c copy the code · Esc close") | ftxui::color(muted));
                body.push_back(ftxui::text(" outside: r ask the router / tailscale again · T tailscale up · O allow the tailscale certificates") | ftxui::color(muted));
            } else {
                const std::vector<cluster::Json> devices = web_rows();
                if (devices.empty()) body.push_back(ftxui::text("   nobody connected, no trusted or banned device") | ftxui::color(muted));
                std::string title;
                for (std::size_t i = 0; i < devices.size(); ++i) {
                    const cluster::Json& d = devices[i];
                    const std::string list = d.value("list", std::string());
                    const std::string section = list == "trusted" ? " trusted (no code, no approval)" : list == "banned" ? " banned (refused, its code too)" : " connected / waiting";
                    if (section != title) {
                        body.push_back(ftxui::text(section) | ftxui::bold | ftxui::color(list == "banned" ? bad : muted));
                        title = section;
                    }
                    const bool on = static_cast<int>(i) == webAt;
                    const bool ticked = picked.contains(list + ":" + d.value("id", std::string()));
                    const std::string state = list == "trusted" ? "last " + (d.value("seen", 0) > 0 ? cluster::human_age(d.value("seen", static_cast<std::int64_t>(0))) + " ago" : std::string("never"))
                        : list == "banned" ? "since " + cluster::human_age(d.value("since", static_cast<std::int64_t>(0))) + " ago"
                        : d.value("state", std::string()) + (d.value("trusted", false) ? " · trusted" : "");
                    const int ping = d.value("ping", -1);
                    const std::string pinged = d.value("state", std::string()) != "connected" ? "" : ping < 0 ? "  ping …" : "  ping " + std::to_string(ping) + " ms";
                    ftxui::Element line = ftxui::hbox({ftxui::text(std::string(on ? " ❯" : "  ") + (ticked ? " [x] " : " [ ] ")), ftxui::text(cluster::one_line(d.value("name", std::string("device")), 26) + "  "),
                        ftxui::text(d.value("address", std::string()) + "  ") | ftxui::color(muted),
                        ftxui::text(state) | ftxui::color(d.value("state", std::string()) == "connected" ? ok : d.value("state", std::string()) == "waiting" ? warn : list == "banned" ? bad : muted),
                        ftxui::text(pinged) | ftxui::color(ping > 300 ? warn : accent), ftxui::filler()});
                    body.push_back(on ? line | ftxui::bgcolor(lit) | ftxui::bold : line);
                }
                body.push_back(ftxui::text(""));
                body.push_back(ftxui::text(" Space tick · k kick the ticked · K kick all · b ban · n unban · u trust no more · a / t / d a waiting one (allow, allow and trust, deny)") | ftxui::color(muted));
                body.push_back(ftxui::text(" none ticked: the one under the cursor · ping: the round trip of its page · Tab settings · c copy the code · Esc close") | ftxui::color(muted));
            }
            over = popup("Web access of the supervisor", std::move(body));
        } else if (pop == Pop::Perf) {
            ftxui::Elements body;
            const std::function<ftxui::Element(const std::string&, double, const std::string&)> bar = [&](const std::string& label, const double ratio, const std::string& text) {
                const int width = 30;
                const int full = std::clamp(static_cast<int>(ratio * width + 0.5), 0, width);
                const ftxui::Color tint = ratio > 0.9 ? bad : ratio > 0.7 ? warn : ok;
                return ftxui::hbox({ftxui::text("  " + label) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 12), ftxui::text(repeat_("█", full)) | ftxui::color(tint),
                    ftxui::text(repeat_("░", width - full)) | ftxui::color(ftxui::Color::RGB(60, 64, 72)), ftxui::text("  " + text)});
            };
            if (perf.at == 0) body.push_back(ftxui::text("  reading…") | ftxui::color(muted));
            else {
                body.push_back(ftxui::text("  " + perf.cpu) | ftxui::bold);
                body.push_back(ftxui::text("  " + std::to_string(perf.physical) + " cores · " + std::to_string(perf.threads) + " threads" + (perf.mhz > 0 ? " · " + std::to_string(perf.mhz) + " MHz" : "")
                    + (perf.tempC > 0 ? " · " + std::to_string(static_cast<int>(perf.tempC)) + " °C" : "")) | ftxui::color(muted));
                body.push_back(bar("CPU", perf.cpuPercent / 100.0, std::to_string(static_cast<int>(perf.cpuPercent)) + " % · load " + fixed_(perf.load1, 2) + " / " + fixed_(perf.load5, 2)
                    + " / " + fixed_(perf.load15, 2)));
                body.push_back(bar("RAM", perf.memTotalMb > 0 ? 1.0 - static_cast<double>(perf.memAvailMb) / static_cast<double>(perf.memTotalMb) : 0,
                    fixed_(static_cast<double>(perf.memTotalMb - perf.memAvailMb) / 1024.0, 1) + " / " + fixed_(static_cast<double>(perf.memTotalMb) / 1024.0, 1) + " GB"));
                if (perf.swapTotalMb > 0) body.push_back(bar("swap", static_cast<double>(perf.swapUsedMb) / static_cast<double>(perf.swapTotalMb),
                    fixed_(static_cast<double>(perf.swapUsedMb) / 1024.0, 1) + " / " + fixed_(static_cast<double>(perf.swapTotalMb) / 1024.0, 1) + " GB"));
                for (const cluster::SupGpu& g: perf.gpus) {
                    body.push_back(ftxui::text("  " + g.name + (g.driver.empty() ? "" : " (" + g.driver + ")")) | ftxui::bold);
                    if (g.vramTotalMb > 0) body.push_back(bar("VRAM", g.vramUsedMb >= 0 ? static_cast<double>(g.vramUsedMb) / static_cast<double>(g.vramTotalMb) : 0,
                        (g.vramUsedMb >= 0 ? fixed_(static_cast<double>(g.vramUsedMb) / 1024.0, 1) : std::string("?")) + " / " + fixed_(static_cast<double>(g.vramTotalMb) / 1024.0, 1) + " GB"));
                    if (g.busy >= 0) body.push_back(bar("GPU", g.busy / 100.0, std::to_string(static_cast<int>(g.busy)) + " %" + (g.tempC > 0 ? " · " + std::to_string(static_cast<int>(g.tempC)) + " °C" : "")));
                }
                if (perf.diskTotalGb > 0) body.push_back(bar("disk", 1.0 - static_cast<double>(perf.diskFreeGb) / static_cast<double>(perf.diskTotalGb),
                    std::to_string(perf.diskTotalGb - perf.diskFreeGb) + " / " + std::to_string(perf.diskTotalGb) + " GB (the data folder)"));
                if (perf.psiCpu >= 0) body.push_back(ftxui::text("  pressure (stalled, 10 s): cpu " + fixed_(perf.psiCpu, 1) + " % · memory " + fixed_(perf.psiMem, 1)
                    + " % · io " + fixed_(perf.psiIo, 1) + " %") | ftxui::color(muted));
                body.push_back(ftxui::text("  " + perf.power + " · up " + perf.uptime) | ftxui::color(muted));
                body.push_back(ftxui::text(""));
                for (const auto &[name, mb]: perf.cores)
                    body.push_back(ftxui::text("  " + name + ": " + fixed_(static_cast<double>(mb), 0) + " MB") | ftxui::color(muted));
            }
            body.push_back(ftxui::text(""));
            body.push_back(ftxui::text(" read again every 1.5 s · any key closes it") | ftxui::color(muted));
            over = popup("Performance of this computer", std::move(body));
        } else if (!approve.is_null() && approve.is_object()) {
            ftxui::Elements body = {ftxui::text("  " + approve.value("name", std::string("a device")) + " · " + approve.value("address", std::string())) | ftxui::bold,
                ftxui::paragraph("  " + cluster::one_line(approve.value("agent", std::string()), 160)) | ftxui::color(muted) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, 80),
                ftxui::text("")};
            const std::vector<std::string> choices = {"Allow", "Allow and trust (no code next time)", "Deny"};
            for (std::size_t i = 0; i < choices.size(); ++i) {
                const bool on = static_cast<int>(i) == approveAt;
                ftxui::Element line = ftxui::text((on ? " ❯ " : "   ") + choices[i] + " ") | ftxui::color(i == 2 ? bad : ftxui::Color::RGB(220, 222, 228));
                body.push_back(on ? line | ftxui::bgcolor(lit) | ftxui::bold : line);
            }
            body.push_back(ftxui::text(""));
            body.push_back(ftxui::text(" ↑↓ choose · Enter · Esc later (F9 > Devices)") | ftxui::color(muted));
            over = popup("A device asks to use the supervisor", std::move(body));
        }
        // the selection of the mouse: from (x0, y0) to (x1, y1), line by line like a terminal's
        const std::function<bool(int, int)> in = [&drag](const int x, const int y) {
            if (!drag.shown) return false;
            int ax = drag.x0, ay = drag.y0, bx = drag.x1, by = drag.y1;
            if (ay > by || (ay == by && ax > bx)) {
                std::swap(ax, bx);
                std::swap(ay, by);
            }
            if (y < ay || y > by) return false;
            if (ay == by) return x >= ax && x <= bx;
            return (y == ay && x >= ax) || (y == by && x <= bx) || (y > ay && y < by);
        };
        return std::make_shared<Selected>(ftxui::dbox({base, over}), in, &selection);
    });
    ftxui::Component keys = ftxui::CatchEvent(view, [&](const ftxui::Event& event) {
        std::unique_lock<std::mutex> lock(mutex);
        if (event == ftxui::Event::Custom) {
            // a device waiting for its approval, not shown yet: its popup (when nothing else is open)
            if (approve.is_null() && pop == Pop::None)
                for (const cluster::Json& d: webState.value("devices", cluster::Json::array()))
                    if (d.value("state", std::string()) == "waiting" && !asked.contains(d.value("id", std::string()))) {
                        approve = d;
                        approveAt = 0;
                        break;
                    }
            return false;
        }
        if (event.is_mouse()) {
            // a drag selects (inverted), released: copied like in a session; a click on the code of the header copies the code
            ftxui::Event copy = event;
            const ftxui::Mouse mouse = copy.mouse();
            if (mouse.button == ftxui::Mouse::Left && mouse.motion == ftxui::Mouse::Pressed) {
                drag = Drag{mouse.x, mouse.y, mouse.x, mouse.y, true, false};
                return true;
            }
            if (drag.on && mouse.motion == ftxui::Mouse::Moved) {
                drag.x1 = mouse.x;
                drag.y1 = mouse.y;
                drag.shown = drag.x1 != drag.x0 || drag.y1 != drag.y0;
                return true;
            }
            if (drag.on && mouse.motion == ftxui::Mouse::Released) {
                drag.on = false;
                if (!drag.shown) { // a click
                    if (pop == Pop::None && codeBox.Contain(mouse.x, mouse.y)) copy_code();
                    return true;
                }
                const std::string text = selection;
                if (!text.empty()) {
                    const bool desktop = cluster::copy_text(text);
                    const std::string osc = "\x1b]52;c;" + utils::smanip::codec::Base64Codec().encode(text) + "\a";
                    (void)!::write(STDOUT_FILENO, osc.data(), osc.size());
                    note = "copied (" + std::to_string(text.size()) + " characters)" + (desktop ? "" : " (terminal clipboard)");
                }
                return true;
            }
            return false;
        }
        if (event == ftxui::Event::Special("\x03") || event.input() == "\x03") { // Ctrl+C: quit (as q)
            leave();
            return true;
        }
        if (event == ftxui::Event::Special("\x1a") || event.input() == "\x1a") return true; // Ctrl+Z: nothing
        const int count = static_cast<int>(all.size() + agents.size());
        if (pop == Pop::Help || pop == Pop::Perf) {
            pop = Pop::None;
            perfOn = false;
            return true;
        }
        if (pop == Pop::Confirm) {
            if (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight || event == ftxui::Event::Tab) confirmYes = !confirmYes;
            else if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y') || (event == ftxui::Event::Return && confirmYes)) {
                pop = confirmToWeb ? Pop::Web : Pop::None;
                const std::function<std::string(void)> work = confirmWork;
                confirmWork = nullptr;
                confirmToWeb = false;
                lock.unlock();
                if (work) background(work);
                else act(confirmName, confirmAction);
            } else if (event == ftxui::Event::Character('n') || event == ftxui::Event::Escape || event == ftxui::Event::Return) {
                pop = confirmToWeb ? Pop::Web : Pop::None;
                confirmWork = nullptr;
                confirmToWeb = false;
                note = "nothing done";
            }
            return true;
        }
        if (pop == Pop::Menu) {
            const int n = static_cast<int>(menu.size());
            if (event == ftxui::Event::ArrowDown) menuAt = (menuAt + 1) % std::max(1, n);
            else if (event == ftxui::Event::ArrowUp) menuAt = (menuAt + n - 1) % std::max(1, n);
            else if (event == ftxui::Event::Escape) pop = Pop::None;
            else if (event == ftxui::Event::Return && n > 0 && chosenAgent() != nullptr) {
                const std::string action = menu[static_cast<std::size_t>(menuAt)].second;
                const cluster::SupAgent agent = *chosenAgent();
                pop = Pop::None;
                if (action == "agent_open") {
                    lock.unlock();
                    background([agent]() {return cluster::supervisor_agent_open(agent);});
                } else if (action == "agent_agents" || action == "agent_terminal") {
                    const std::string command = action == "agent_agents" ? "claude agents" : "";
                    const std::string folder = agent.cwd.empty() ? cluster::expand_home("~").string() : agent.cwd;
                    const std::string opened = command.empty() ? cluster::open_terminal(folder) : cluster::open_terminal_command(folder, command);
                    note = opened.empty() ? "no terminal emulator found (Interface > Terminal emulator)" : "opened in " + opened + (command.empty() ? "" : ": " + command);
                } else if (action == "agent_copy") {
                    const bool desktop = cluster::copy_text(agent.cwd);
                    const std::string osc = "\x1b]52;c;" + utils::smanip::codec::Base64Codec().encode(agent.cwd) + "\a";
                    (void)!::write(STDOUT_FILENO, osc.data(), osc.size());
                    note = agent.cwd + " copied" + (desktop ? "" : " (terminal clipboard)");
                }
            } else if (event == ftxui::Event::Return && n > 0 && chosen() != nullptr) {
                const std::string action = menu[static_cast<std::size_t>(menuAt)].second;
                const std::string name = chosen()->name;
                pop = Pop::None;
                if (action == "cancel") return true;
                if (action == "open") {
                    open = name;
                    leave();
                } else if (action == "stop") {
                    ask_again(name, "stop", "Stop " + name + "? Its terminals and windows close, its sessions are kept (Start brings them back).");
                } else if (action == "force") {
                    ask_again(name, "force", "Force the switch of " + name + "? Its turns and its background are stopped now, then continued by the new version.");
                } else {
                    lock.unlock();
                    act(name, action);
                }
            }
            return true;
        }
        if (pop == Pop::Web) {
            if (editing) {
                if (event == ftxui::Event::Escape) editing = false;
                else if (event == ftxui::Event::Return) {
                    editing = false;
                    set_web(webList[static_cast<std::size_t>(webAt)], edit);
                } else if (event == ftxui::Event::Backspace) {
                    if (!edit.empty()) edit.pop_back();
                } else if (event.is_character()) {
                    edit += event.character();
                }
                return true;
            }
            if (event == ftxui::Event::Escape) pop = Pop::None;
            else if (event == ftxui::Event::Tab || event == ftxui::Event::TabReverse) {
                webTab = 1 - webTab;
                webAt = 0;
            } else if (event == ftxui::Event::ArrowDown) {
                ++webAt;
            } else if (event == ftxui::Event::ArrowUp) {
                webAt = std::max(0, webAt - 1);
            } else if (webTab == 0 && webAt < static_cast<int>(webList.size())) {
                const cluster::Setting s = webList[static_cast<std::size_t>(webAt)];
                const std::string now = s.value(cluster::supervisor_detail::loaded_());
                if (s.kind == cluster::SettingKind::Bool && (event == ftxui::Event::Return || event == ftxui::Event::Character(' '))) {
                    set_web(s, now == "true" ? "false" : "true");
                } else if (s.kind == cluster::SettingKind::Choice && !s.choices.empty() && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight
                    || event == ftxui::Event::Return)) {
                    const auto at = std::find(s.choices.begin(), s.choices.end(), now);
                    const int i = at == s.choices.end() ? 0 : static_cast<int>(at - s.choices.begin());
                    const int n = static_cast<int>(s.choices.size());
                    set_web(s, s.choices[static_cast<std::size_t>((i + (event == ftxui::Event::ArrowLeft ? n - 1 : 1)) % n)]);
                } else if (event == ftxui::Event::Return) {
                    editing = true;
                    edit = now;
                }
            } else if (webTab == 1 && (event.is_character() || event == ftxui::Event::Character(' '))) {
                const std::vector<cluster::Json> rows = web_rows();
                const std::string c = event.character();
                std::vector<std::string> ids; // the ticked ones of that list, else the one under the cursor
                const std::function<std::string(const std::string&)> chosenIds = [&](const std::string& list) {
                    std::string out;
                    for (const cluster::Json& d: rows)
                        if (picked.contains(d.value("list", std::string()) + ":" + d.value("id", std::string())) && (list.empty() || d.value("list", std::string()) == list))
                            out += (out.empty() ? "" : ",") + d.value("id", std::string());
                    if (out.empty() && webAt < static_cast<int>(rows.size()) && (list.empty() || rows[static_cast<std::size_t>(webAt)].value("list", std::string()) == list))
                        out = rows[static_cast<std::size_t>(webAt)].value("id", std::string());
                    return out;
                };
                if (c == " " && webAt < static_cast<int>(rows.size())) {
                    const std::string key = rows[static_cast<std::size_t>(webAt)].value("list", std::string()) + ":" + rows[static_cast<std::size_t>(webAt)].value("id", std::string());
                    if (!picked.erase(key)) picked.insert(key);
                } else if (c == "k" || c == "n" || c == "u") {
                    const std::string what = c == "k" ? "kick" : c == "n" ? "unban" : "untrust";
                    const std::string which = chosenIds(c == "k" ? "devices" : c == "n" ? "banned" : "trusted");
                    if (which.empty()) note = "none to " + what + " there";
                    else {
                        picked.clear();
                        lock.unlock();
                        background([what, which]() {return cluster::supervisor_web_device(what, which, "");});
                    }
                } else if (c == "K") {
                    confirmText = "Kick every device of the supervisor's web access? A new code too.";
                    confirmWork = []() {return cluster::supervisor_web_device("kick", "", "");};
                    confirmToWeb = true;
                    confirmYes = false;
                    pop = Pop::Confirm;
                } else if (c == "b") {
                    const std::string which = chosenIds("");
                    if (!which.empty()) {
                        confirmText = "Ban the device(s)? Refused from now, their code too, until unbanned.";
                        confirmWork = [which]() {return cluster::supervisor_web_device("ban", which, "");};
                        confirmToWeb = true;
                        confirmYes = false;
                        pop = Pop::Confirm;
                        picked.clear();
                    }
                } else if ((c == "a" || c == "t" || c == "d") && webAt < static_cast<int>(rows.size())
                    && rows[static_cast<std::size_t>(webAt)].value("state", std::string()) == "waiting") {
                    const std::string id = rows[static_cast<std::size_t>(webAt)].value("id", std::string());
                    const std::string answer = c == "a" ? "allow" : c == "t" ? "trust" : "deny";
                    lock.unlock();
                    background([id, answer]() {return cluster::supervisor_web_device("approve", id, answer);});
                } else if (c == "c") {
                    copy_code();
                }
                if (lock.owns_lock()) webAt = std::clamp(webAt, 0, std::max(0, static_cast<int>(rows.size()) - 1));
                return true;
            }
            if (webTab == 0 && (event == ftxui::Event::Character('r') || event == ftxui::Event::Character('T') || event == ftxui::Event::Character('O'))) {
                const std::string action = event == ftxui::Event::Character('r') ? "reopen" : event == ftxui::Event::Character('T') ? "tailscale_up" : "tailscale_operator";
                lock.unlock();
                background([action]() {return cluster::supervisor_web_service(action);});
                return true;
            }
            if (event == ftxui::Event::Character('c')) copy_code();
            if (webTab == 0) webAt = std::clamp(webAt, 0, std::max(0, static_cast<int>(webList.size()) - 1));
            return true;
        }
        if (approve.is_object()) { // the popup of a device waiting
            if (event == ftxui::Event::ArrowDown) approveAt = (approveAt + 1) % 3;
            else if (event == ftxui::Event::ArrowUp) approveAt = (approveAt + 2) % 3;
            else if (event == ftxui::Event::Escape || event == ftxui::Event::Return) {
                const std::string id = approve.value("id", std::string());
                asked.insert(id);
                const int at = approveAt;
                const bool answered = event == ftxui::Event::Return;
                approve = cluster::Json();
                if (answered) {
                    lock.unlock();
                    background([id, at]() {return cluster::supervisor_web_device("approve", id, at == 0 ? "allow" : at == 1 ? "trust" : "deny");});
                }
            }
            return true;
        }
        if (event == ftxui::Event::ArrowDown) focus = count > 0 ? (focus + 1) % count : 0;
        else if (event == ftxui::Event::ArrowUp) focus = count > 0 ? (focus + count - 1) % count : 0;
        else if (event == ftxui::Event::F2) details = !details;
        else if (event == ftxui::Event::F1 || event == ftxui::Event::Character('?')) pop = Pop::Help;
        else if (event == ftxui::Event::F9 || event == ftxui::Event::Character('D')) {
            webList = web_settings();
            webTab = event == ftxui::Event::Character('D') ? 1 : 0;
            webAt = 0;
            pop = Pop::Web;
        } else if (event == ftxui::Event::Character('c')) {
            copy_code();
        } else if (event == ftxui::Event::Character('p') || event == ftxui::Event::Character('P')) {
            perfOn = true;
            pop = Pop::Perf;
            const std::vector<cluster::SupInstance> now = all;
            lock.unlock();
            cluster::guarded([shared, now]() { // the first reading at once (the next with the list)
                cluster::SupPerf meter;
                cluster::supervisor_perf(meter, now);
                std::lock_guard<std::mutex> guard(shared->mutex);
                if (shared->perf.at == 0) shared->perf = meter;
                if (shared->screen != nullptr) shared->screen->PostEvent(ftxui::Event::Custom);
            }).detach();
        } else if (event == ftxui::Event::Return && chosenAgent() != nullptr) {
            const cluster::SupAgent& a = *chosenAgent();
            menu = {{"Cancel", "cancel"}};
            if (a.agent.starts_with("claude"))
                menu.push_back({a.agent == "claude job" && a.state == "question" ? "Reply: Claude Code's agents view (a new terminal; Space replies)"
                    : "Claude Code's agents view (a new terminal)", "agent_agents"});
            if (!a.id.empty()) menu.push_back({cluster::display_named("Open in xcluster (a copy: its terminal keeps the original)"), "agent_open"});
            if (!a.cwd.empty()) {
                menu.push_back({"A terminal in its folder", "agent_terminal"});
                menu.push_back({"Copy its folder", "agent_copy"});
            }
            menuAt = 0; // Cancel: never an action by a stray Enter
            pop = Pop::Menu;
        } else if (event == ftxui::Event::Return && chosen() != nullptr) {
            const cluster::SupInstance& it = *chosen();
            menu = {{"Cancel", "cancel"}}; // first and focused: never an action by a stray Enter
            if (it.alive) {
                menu.push_back({"Open it (the supervisor closes)", "open"});
                if (cluster::version_compare(it.version, installed) < 0) menu.push_back({"Update it to " + installed + " (smooth)", "update"});
                if (cluster::version_compare(it.version, installed) < 0) menu.push_back({"Force its switch to " + installed, "force"});
                menu.push_back({"Stop it", "stop"});
            } else {
                menu.push_back({"Start it (its sessions restored)", "start"});
                menu.push_back({"Start and open it", "open"});
            }
            menuAt = 0;
            pop = Pop::Menu;
        } else if (event == ftxui::Event::Character('u') && chosen() != nullptr) {
            const std::string name = chosen()->name;
            lock.unlock();
            act(name, "update");
        } else if (event == ftxui::Event::Character('U')) {
            lock.unlock();
            act("", "update*");
        } else if (event == ftxui::Event::Character('f') && chosen() != nullptr) {
            ask_again(chosen()->name, "force", "Force the switch of " + chosen()->name + "? Its turns and its background are stopped now, then continued by the new version.");
        } else if (event == ftxui::Event::Character('F')) {
            ask_again("", "force*", cluster::display_named("Force the switch of every xcluster behind the binary installed? Their turns and background are stopped now, then continued."));
        } else if (event == ftxui::Event::Character('s') && chosen() != nullptr) {
            ask_again(chosen()->name, "stop", "Stop " + chosen()->name + "? Its terminals and windows close, its sessions are kept (Start brings them back).");
        } else if (event == ftxui::Event::Character('S') && chosen() != nullptr) {
            const std::string name = chosen()->name;
            lock.unlock();
            act(name, "start");
        } else if (event == ftxui::Event::Character('w')) {
            lock.unlock();
            background([]() {return cluster::supervisor_web_toggle();});
        } else if (event == ftxui::Event::Character('q') || event == ftxui::Event::Escape) {
            leave();
        } else {
            return false;
        }
        return true;
    });
    screen.Loop(keys);
    running = false;
    if (reader.joinable()) reader.join();
    {
        std::lock_guard<std::mutex> lock(mutex); // an action still running: it no longer wakes this view up
        shared->screen = nullptr;
    }
    (void)cluster::supervisor_web_close_mine(); // quit: its web access never left open
    if (updated) { // the binary installed is newer: this supervisor runs it at once (the same choice: the supervisor again)
        (void)::setenv("XCLUSTER_SUPERVISOR", "1", 1);
        cluster::upgrade_request(false);
    }
    return 0;
}
