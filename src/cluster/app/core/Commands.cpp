/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Commands.cpp

File Description:
##  The core: the commands of the command line
\**************************************************************/

#define _Exception
#define _Attribute
#define _Arguments
#define _IOManip
#include <utils/utils.hpp>
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/manager/Services.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/desktop/Service.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/app/StartMenu.hpp"
#include "cluster/desktop/Icons.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Shared.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/app/Core.hpp"
#include "cluster/app/Apk.hpp"
#include "cluster/web/Web.hpp"
#include <unordered_map>
#include <unordered_set>
#include <sys/wait.h>
#include <iostream>
#include <unistd.h>
#include <cstring>
#include <csignal>
#include <fstream>
#include <iomanip>
#include <cstdlib>
#include <cerrno>
#include <thread>
#include <chrono>
#include <set>

_cold int cluster::Core::trustCa_(void)
{
    // the authority of the web access trusted by this computer (Firefox, Chrome, curl read the system store through
    // p11-kit): the password asked by its window (sudo -A, else pkexec)
    const bool remove = this->_words[1] == "untrust-ca";
    const std::filesystem::path ca = cluster::config_dir() / "web" / "ca.pem";
    if (!std::filesystem::exists(ca)) {
        std::cerr << cluster::display_named("no authority yet: open the web access once with https (xcluster web on)") << std::endl;
        return 1;
    }
    if (!cluster::has_command("trust")) {
        std::cerr << "no 'trust' command (p11-kit): import " << ca.string() << " in the browser (Settings > Certificates > Authorities)" << std::endl;
        return 1;
    }
    const std::vector<std::string> trust = remove ? std::vector<std::string>{"trust", "anchor", "--remove", ca.string()}
        : std::vector<std::string>{"trust", "anchor", "--store", ca.string()};
    const std::filesystem::path askpass = cluster::expand_home("~/.local/bin/sudo-askpass");
    std::vector<std::string> command;
    if (std::filesystem::exists(askpass) && cluster::has_command("sudo")) {
        (void)::setenv("SUDO_ASKPASS", askpass.c_str(), 1);
        command = {"sudo", "-A"};
    } else if (cluster::has_command("pkexec")) {
        command = {"pkexec"};
    } else {
        command = {"sudo"};
    }
    command.insert(command.end(), trust.begin(), trust.end());
    const cluster::Captured done = cluster::capture(command, "", 300);
    if (done.code != 0) {
        std::cerr << "not done: " << cluster::one_line(done.out, 300) << std::endl;
        return 1;
    }
    std::cout << (remove ? cluster::display_named("the authority of xcluster is trusted no more by this computer")
        : cluster::display_named("the authority of xcluster is trusted by this computer: its web page opens without warning (restart the browser)")) << std::endl;
    return 0;
}

_cold int cluster::Core::icon_(void)
{
    // a face named, or the one of the xcluster running (its state, its badge): the SVG on the output
    static const std::set<std::string> names = {"happy", "grin", "attentive", "waiting", "idle", "working"};
    const std::string name = this->_words.size() > 1 ? this->_words[1] : "";
    if (!name.empty() && !names.contains(name)) {
        std::cerr << cluster::display_named("xcluster icon [happy | grin | attentive | waiting | idle | working] [badge]") << std::endl;
        return 1;
    }
    int badge = 0;
    try {
        badge = this->_words.size() > 2 ? std::stoi(this->_words[2]) : 0;
    } catch (const std::exception&) {}
    if (!name.empty()) {
        std::cout << cluster::face_svg(cluster::face_of(name), badge, false) << std::endl;
        return 0;
    }
    try {
        const cluster::Json face = cluster::Control::request({{"cmd", "face"}}).value("data", cluster::Json::object());
        std::cout << face.value("svg", std::string()) << std::endl;
    } catch (const utils::exception::IException&) {
        std::cout << cluster::face_svg(cluster::Face::Idle) << std::endl; // not running: asleep
    }
    return 0;
}

/* auth */
_cold int cluster::Core::engines_(void)
{
    // the engines of the voice: speech to text, text to speech; what each one handles, its limits, its free use, its links
    cluster::Config config;
    config.load();
    const cluster::Json engines = cluster::voice_engines_json(config);
    const bool rtk = this->_options.rtk;
    std::string kind;

    for (const cluster::Json& e: engines) {
        if (rtk) {
            std::cout << e["id"].get<std::string>() << "|" << e["kind"].get<std::string>() << "|" << (e["local"].get<bool>() ? "local" : "api")
                << "|" << (e["ready"].get<bool>() ? "ready" : "--") << (e["used"].get<bool>() ? "|used" : "") << "|" << e["state"].get<std::string>()
                << "|" << e["languages"].get<std::string>() << "|+ " << e["strengths"].get<std::string>() << "|- " << e["limits"].get<std::string>()
                << "|free: " << e["free"].get<std::string>() << "|" << e["link"].get<std::string>() << "\n";
            continue;
        }
        if (e["kind"].get<std::string>() != kind) {
            kind = e["kind"].get<std::string>();
            std::cout << (kind == "speech to text" ? "" : "\n") << "== " << kind << " (" << (kind == "speech to text" ? "[voice] listen_model" : "[voice] say_engine") << ")\n";
        }
        std::cout << (e["used"].get<bool>() ? "* " : "  ") << std::left << std::setw(11) << e["id"].get<std::string>()
            << (e["ready"].get<bool>() ? "ready  " : "--     ") << e["state"].get<std::string>() << "\n";
        for (const std::string& line: cluster::voice_engine_lines(*cluster::voice_engine(kind == "speech to text" ? "listen" : "say", e["id"].get<std::string>())))
            std::cout << "      " << line << "\n";
    }
    if (!rtk) std::cout << cluster::display_named("\n* used   change: settings page > Voice (F9), or config.toml   a key: xcluster auth login <provider>\n");
    return 0;
}

_cold int cluster::Core::docs_(void)
{
    // xcluster docs [open [page|screen]] | search <words> | url [page|screen]: the documentation online (the gh-pages of xcluster)
    const std::string sub = this->_words.size() > 1 ? this->_words[1] : "open";
    const bool known = sub == "open" || sub == "search" || sub == "url";
    std::string rest;
    for (std::size_t i = known ? 2: 1; i < this->_words.size(); ++i)
        rest += (rest.empty() ? "" : " ") + this->_words[i];
    if (sub == "search" || !known) {
        const std::string lang = std::getenv("LANG") != nullptr && std::string(std::getenv("LANG")).starts_with("fr") ? "fr" : "en";
        const cluster::Json found = cluster::docs_search(rest, lang, 8);
        for (const cluster::Json& hit: found["results"])
            std::cout << hit.value("k", std::string()) << "  " << hit.value("t", std::string()) << "  " << hit.value("u", std::string()) << "\n";
        if (found["results"].empty())
            std::cout << (found.contains("error") ? found.value("error", std::string()) : std::string("nothing found")) << "\n" << found.value("url", std::string()) << "\n";
        return found["results"].empty() ? 1 : 0;
    }
    if (sub == "url") {
        std::cout << cluster::docs_url(cluster::docs_page(rest)) << "\n";
        return 0;
    }
    const cluster::DocOpened opened = cluster::docs_open(rest);
    std::cout << (opened.opened ? "opened " : "no display, open it in a browser: ") << opened.url << "\n";
    return 0;
}

_cold int cluster::Core::app_(void)
{
    // xcluster app [build|install]: the Android app served by the web access (/app.apk), built on this computer (its own signing key) - by the
    // install of xcluster and by a core of a new version too - and installed on a phone plugged in (adb, USB debugging)
    const std::filesystem::path apk = cluster::apk_dir() / "xcluster.apk";
    const std::string sub = this->_words.size() > 1 ? this->_words[1] : "";
    const std::function<void(const std::string&)> print = [](const std::string& line) {std::cout << line << std::endl;};
    std::string built = cluster::apk_version();
    if (sub.empty()) {
        const std::string missing = cluster::android_sdk();
        if (built.empty()) std::cout << cluster::display_named("no Android app built on this computer: xcluster app build")
            << (missing.empty() ? "" : " (missing: " + missing + ")") << "\n";
        else std::cout << "android app " << built << ": " << apk.string() << "\n  the web access serves it (/app.apk: the link of the page), "
            << cluster::display_named("on a phone plugged in: xcluster app install") << "\n";
        if (!built.empty() && built != CLUSTER_VERSION)
            std::cout << "  built by " << built << ", this is " CLUSTER_VERSION << (missing.empty() ? ": built again by the next core started" : " (missing: " + missing + ")") << "\n";
        std::cout << "  its sources: " << cluster::apk_sources().string() << "\n";
        return built.empty() ? 1 : 0;
    }
    if (sub != "build" && sub != "install") {
        std::cerr << cluster::display_named("xcluster app [build|install]") << std::endl;
        return 1;
    }
    if (sub == "build" || built != CLUSTER_VERSION) {
        const std::string missing = cluster::android_sdk();
        if (!missing.empty() && (sub == "build" || built.empty())) {
            std::cerr << "the Android app is not built here, missing: " << missing << std::endl;
            return 1;
        }
        if (missing.empty()) {
            const int code = cluster::apk_build(print, true);
            if (code != 0) return code;
            built = cluster::apk_version();
        }
    }
    if (sub == "build") return 0;
    // install: on each phone plugged in (adb install -r keeps its data; another key: removed first by the user)
    const std::string adb = cluster::android_adb();
    if (adb.empty()) {
        std::cerr << "no adb (the platform-tools of the Android SDK): the phone gets the app from the web page instead (/app.apk)" << std::endl;
        return 1;
    }
    std::vector<std::string> phones;
    (void)cluster::run_logged({adb, "devices"}, [&phones](const std::string& line) {
        const std::size_t tab = line.find('\t');
        if (tab != std::string::npos && line.substr(tab + 1) == "device") phones.push_back(line.substr(0, tab));
    });
    if (phones.empty()) {
        std::cerr << "no phone plugged in (USB debugging on, the computer allowed on the phone): adb devices lists none" << std::endl;
        return 1;
    }
    int result = 0;
    for (const std::string& phone: phones) {
        std::string said;
        std::cout << "android app " << built << " -> " << phone << std::endl;
        const int code = cluster::run_logged({adb, "-s", phone, "install", "-r", apk.string()}, [&said, &print](const std::string& line) {
            said += line + "\n";
            print(line);
        });
        if (said.find("INSTALL_FAILED_UPDATE_INCOMPATIBLE") != std::string::npos)
            std::cerr << "  an app of another key is on this phone (built on another computer): remove it first (" << adb << " -s " << phone
                << " uninstall com.xcluster.app), then again" << std::endl;
        result = code != 0 ? code : result;
    }
    return result;
}

_cold int cluster::Core::name_(void)
{
    // xcluster name [name|default]: the name shown; a new one written (ui.name: every interface follows) and its command made, the previous one
    // removed; default (or xcluster): the default name again, no command of its own
    cluster::Config config;
    if (this->_words.size() < 2) {
        const std::string installed = cluster::name_installed();
        std::cout << "name: " << cluster::display_name() << (installed.empty() ? " (the default)" : " (the command " + installed + " -> " + cluster::self_exe().string() + ")") << "\n";
        return 0;
    }
    const std::string word = cluster::trim(this->_words[1]);
    const std::string wanted = word == "xcluster" || word == "default" ? "" : word;
    const cluster::NameApplied applied = cluster::name_apply(wanted);
    for (const std::string& line: applied.lines)
        std::cout << line << "\n";
    if (!applied.ok) return 1;
    try {
        (void)cluster::settings_set(config, "ui", "name", wanted);
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    cluster::set_display_name(wanted); // this process too: what it says next
    std::cout << "name: " << cluster::display_name() << (wanted.empty() ? " (the default)" : "") << ", shown by every interface (the app: "
        << cluster::display_name() << " app build again)\n";
    return 0;
}

_cold int cluster::Core::auth_(void)
{
    cluster::Config config;
    config.load();
    cluster::Auth auth(config);
    const std::string sub = this->_words.size() > 1 ? this->_words[1] : "list";

    if (sub == "list" || sub == "status") {
        cluster::shared_fact_drop("auth-"); // asked by hand: the states as they are now, told to the running instances
        for (const cluster::Provider& p: auth.providers()) {
            const auto [ready, detail] = auth.status(p);
            if (this->_options.rtk) std::cout << (ready ? "ok" : "--") << "|" << p.name << "|" << p.driver << "|" << detail << "\n";
            else std::cout << (ready ? "ok " : "-- ") << std::left << std::setw(15) << p.name << std::setw(10) << p.driver << detail
                << (this->_words.size() > 2 || sub == "status" ? "" : "") << "\n";
        }
        if (!this->_options.rtk) std::cout << cluster::display_named("\nbackend = <provider>[/<model>]   login: xcluster auth login <provider>   remove: xcluster auth logout <provider>\n");
        return 0;
    }
    if (this->_words.size() < 3) throw utils::exception::ErrorException(utils::exception::InternalCode::ArgumentsNumber, "auth " + sub + " <provider>");
    if (sub == "login") auth.login(this->_words[2]);
    else if (sub == "logout") auth.logout(this->_words[2]);
    else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "auth list | login <provider> | logout <provider>");
    return 0;
}

/* machine */
_cold int cluster::Core::machine_(void)
{
    const std::string sub = this->_words.size() > 1 ? this->_words[1] : "show";
    if (sub == "path") {
        std::cout << cluster::machine_file().string() << std::endl;
        return 0;
    }
    if (sub == "show") {
        std::ifstream file(cluster::machine_file());
        if (!file) {
            std::cout << cluster::display_named("no map of this computer yet: xcluster machine sync") << std::endl;
            return 1;
        }
        std::cout << file.rdbuf();
        return 0;
    }
    if (sub != "sync") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "machine sync [--yes] | show | path");
    std::cout << cluster::machine_scope() << std::endl;
    if (!this->_options.values.contains("yes")) {
        if (!::isatty(STDIN_FILENO)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "machine sync: --yes (no terminal to ask)");
        std::cout << "[y/N] " << std::flush;
        std::string answer;
        std::getline(std::cin, answer);
        if (cluster::lower(cluster::trim(answer)) != "y" && cluster::lower(cluster::trim(answer)) != "yes") {
            std::cout << "nothing scanned" << std::endl;
            return 0;
        }
    }
    // the questions about the user still empty (a terminal: asked, its suggestion kept with Enter)
    cluster::Config config;
    config.load();
    if (!this->_options.values.contains("yes") && ::isatty(STDIN_FILENO)) {
        for (const cluster::ProfileQuestion& q: cluster::machine_questions(config)) {
            std::string choices;
            for (const std::string& choice: q.choices)
                choices += (choices.empty() ? "" : ", ") + (choice.empty() ? std::string("(none)") : choice);
            std::cout << q.question << (choices.empty() ? "" : " (" + choices + ")") << " [" << q.value << "]: " << std::flush;
            std::string answer;
            std::getline(std::cin, answer);
            answer = cluster::trim(answer).empty() ? q.value : cluster::trim(answer);
            (void)cluster::settings_set(config, "user", q.key, answer);
        }
        (void)config.reload();
    }
    std::size_t shown = 0;
    const std::size_t repos = cluster::machine_scan(config.current(), [&shown](const cluster::MachineProgress& progress) {
        // the lines of the log done since the last report (the log keeps the last 3)
        for (; shown < progress.finished && !progress.log.empty(); ++shown)
            std::cout << "✓ " << progress.log[progress.log.size() - std::min(progress.log.size(), progress.finished - shown)] << std::endl;
    });
    std::cout << "written: " << cluster::machine_file().string() << " (" << repos << " repositories)" << std::endl;
    return 0;
}

/* help */
_cold void cluster::Core::help_(void) const
{
    const bool tty = ::isatty(::fileno(stdout)) && !std::getenv("NO_COLOR");
    const std::string bold = tty ? utils::iomanip::strong() : "";
    const std::string green = tty ? utils::iomanip::color(utils::iomanip::Color::Green) : "";
    const std::string reset = tty ? utils::iomanip::reset() : "";

    std::cout << bold << cluster::display_version(CLUSTER_VERSION) << reset << " - " << this->_parser.getDescription() << "\n\n"
        << bold << "USAGE" << reset << "\n"
        << cluster::display_named("    xcluster [--tty | --gui] [--backend B] [--restore | --fresh]   interface (terminal by default)\n")
        << cluster::display_named("    xcluster <command> [args] [--rtk | --json]                    headless, on the running instance\n")
        << cluster::display_named("    xcluster auth list | login <provider> | logout <provider>      providers and credentials\n")
        << cluster::display_named("    xcluster service setup | enable | disable | status | remove     \"ok claude\" opens xcluster (background)\n\n")
        << bold << "COMMANDS" << reset << "\n";
    for (const cluster::Command& command: cluster::commands()) {
        const std::string usage = command.name + (command.usage.empty() ? "" : " " + command.usage);
        std::cout << "    " << green << usage << reset << std::string(usage.size() < 32 ? 32 - usage.size() : 1, ' ') << command.description << "\n";
    }
    std::cout << "\n" << bold << "FLAGS" << reset << "\n";
    for (const auto &[id, flag]: this->_parser.getFlags()) {
        const auto &[shortName, flagName, longName, env] = flag.flag;
        std::string usage = (shortName.empty() ? "    " : "-" + shortName + ", ") + "--" + longName;
        for (const auto &[name, mandatory, check]: flag.options)
            usage += " <" + name + ">";
        std::cout << "    " << green << usage << reset << std::string(usage.size() < 32 ? 32 - usage.size() : 1, ' ') << flag.description << "\n";
    }
    std::cout << "\n" << bold << "FILES" << reset << "\n"
        << "    " << cluster::short_path(cluster::config_dir().string()) << "/config.toml   settings (reloaded live), global.md: system prompt of the global session\n"
        << "    " << cluster::short_path(cluster::data_dir().string()) << "/   state.json (sessions, trash, tasks), logs/<id>.jsonl (history)\n";
}
