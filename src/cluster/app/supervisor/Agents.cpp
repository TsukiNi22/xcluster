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
##  @file Agents.cpp

File Description:
##  The supervisor of the instances: the performance, the agents running outside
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

_cold void cluster::supervisor_perf(cluster::SupPerf& meter, const std::vector<cluster::SupInstance>& all)
{
    // what the computer has (read every 30 s: its names, its disk) and what it does now (CPU, memory, GPU, pressure)
    const std::int64_t now = cluster::now();
    if (meter.scanned == 0 || now - meter.scanned >= 30) {
        meter.hardware = cluster::hardware_scan();
        meter.scanned = now;
    }
    const cluster::Hardware& hw = meter.hardware;
    const cluster::Host host = cluster::host_sample();
    meter.cpu = hw.cpu;
    meter.physical = hw.physical;
    meter.threads = hw.cores;
    meter.load1 = host.load1;
    meter.load5 = host.load5;
    meter.load15 = host.load15;
    meter.memTotalMb = host.memTotalMb;
    meter.memAvailMb = host.memAvailMb;
    meter.swapTotalMb = host.swapTotalMb;
    meter.swapUsedMb = host.swapUsedMb;
    meter.psiCpu = host.psiCpu;
    meter.psiMem = host.psiMem;
    meter.psiIo = host.psiIo;
    meter.diskTotalGb = hw.diskTotalGb;
    meter.diskFreeGb = hw.diskFreeGb;
    meter.power = hw.power == "battery" ? "on battery" + (hw.batteryPercent >= 0 ? " " + std::to_string(hw.batteryPercent) + " %" : std::string()) : hw.power == "ac" ? "on mains" : "power unknown";
    // CPU: busy since the last reading (/proc/stat), its mean frequency, its hottest sensor
    {
        std::ifstream stat("/proc/stat");
        std::string cpu;
        unsigned long long user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
        stat >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
        const unsigned long long total = user + nice + system + idle + iowait + irq + softirq + steal;
        const unsigned long long rest = idle + iowait;
        if (meter.lastTotal > 0 && total > meter.lastTotal)
            meter.cpuPercent = 100.0 * (1.0 - static_cast<double>(rest - meter.lastIdle) / static_cast<double>(total - meter.lastTotal));
        meter.lastTotal = total;
        meter.lastIdle = rest;
    }
    {
        std::ifstream info("/proc/cpuinfo");
        double sum = 0;
        int count = 0;
        for (std::string line; std::getline(info, line);)
            if (line.starts_with("cpu MHz")) {
                sum += std::atof(line.substr(line.find(':') + 1).c_str());
                ++count;
            }
        meter.mhz = count > 0 ? static_cast<int>(sum / count) : 0;
    }
    meter.tempC = hw.maxTempC;
    std::error_code error;
    for (const std::filesystem::directory_entry& zone: std::filesystem::directory_iterator("/sys/class/thermal", error)) {
        std::ifstream t(zone.path() / "temp");
        long milli = 0;
        if (t >> milli) meter.tempC = std::max(meter.tempC, static_cast<double>(milli) / 1000.0);
    }
    // GPU: the cards found, their memory and their use now (nvidia-smi, amdgpu in /sys)
    meter.gpus.clear();
    std::vector<std::string> nvidia;
    if (std::any_of(hw.gpus.begin(), hw.gpus.end(), [](const cluster::Gpu& g) {return g.vendor == "nvidia";})) {
        const cluster::Captured got = cluster::capture({"nvidia-smi", "--query-gpu=memory.used,memory.total,utilization.gpu,temperature.gpu", "--format=csv,noheader,nounits"}, "", 3);
        if (got.code == 0) nvidia = cluster::split(cluster::trim(got.out), '\n');
    }
    std::size_t nv = 0;
    for (const cluster::Gpu& g: hw.gpus) {
        cluster::SupGpu one;
        one.name = g.name;
        one.driver = g.driver;
        one.vramTotalMb = g.vramMb;
        if (g.vendor == "nvidia" && nv < nvidia.size()) {
            const std::vector<std::string> v = cluster::split(nvidia[nv++], ',');
            if (v.size() >= 4) {
                one.vramUsedMb = std::atol(cluster::trim(v[0]).c_str());
                one.vramTotalMb = std::atol(cluster::trim(v[1]).c_str());
                one.busy = std::atof(cluster::trim(v[2]).c_str());
                one.tempC = std::atof(cluster::trim(v[3]).c_str());
            }
        }
        meter.gpus.push_back(one);
    }
    for (const std::filesystem::directory_entry& card: std::filesystem::directory_iterator("/sys/class/drm", error)) {
        const std::filesystem::path dev = card.path() / "device";
        if (!std::filesystem::exists(dev / "mem_info_vram_total", error) || card.path().filename().string().find('-') != std::string::npos) continue;
        long total = 0, used = 0, busy = -1;
        std::ifstream(dev / "mem_info_vram_total") >> total;
        std::ifstream(dev / "mem_info_vram_used") >> used;
        std::ifstream(dev / "gpu_busy_percent") >> busy;
        cluster::SupGpu* one = nullptr;
        for (cluster::SupGpu& g: meter.gpus)
            if (g.vramUsedMb < 0 && one == nullptr && (g.name.find("AMD") != std::string::npos || g.name.find("Radeon") != std::string::npos || g.driver == "amdgpu")) one = &g;
        if (one == nullptr) {
            meter.gpus.push_back({});
            one = &meter.gpus.back();
            one->name = "GPU " + card.path().filename().string();
            one->driver = "amdgpu";
        }
        one->vramTotalMb = total / (1024 * 1024);
        one->vramUsedMb = used / (1024 * 1024);
        one->busy = busy >= 0 ? static_cast<double>(busy) : -1;
        for (const std::filesystem::directory_entry& mon: std::filesystem::directory_iterator(dev / "hwmon", error)) {
            long milli = 0;
            if (std::ifstream(mon.path() / "temp1_input") >> milli) one->tempC = static_cast<double>(milli) / 1000.0;
        }
    }
    // up since, the memory of each xcluster core
    {
        std::ifstream up("/proc/uptime");
        double seconds = 0;
        up >> seconds;
        const long s = static_cast<long>(seconds);
        meter.uptime = s >= 86400 ? std::to_string(s / 86400) + "d " + std::to_string(s % 86400 / 3600) + "h" : std::to_string(s / 3600) + "h " + std::to_string(s % 3600 / 60) + "m";
    }
    meter.cores.clear();
    for (const cluster::SupInstance& it: all) {
        if (!it.alive || it.pid <= 0) continue;
        std::ifstream status("/proc/" + std::to_string(it.pid) + "/status");
        for (std::string line; std::getline(status, line);)
            if (line.starts_with("VmRSS:")) meter.cores.push_back({cluster::display_named("xcluster ") + it.name + " (its core)", std::atol(line.substr(6).c_str()) / 1024});
    }
    meter.at = now;
}

namespace {

    // the processes of this user: <pid, its parent, its name (argv[0] or the script node runs), its arguments>
    struct Proc {
        int pid = 0;
        int ppid = 0;
        std::string name;
        std::vector<std::string> argv;
        unsigned long long ticks = 0;   // its CPU time (utime + stime)
    };

    // a text of a file of another tool (Claude Code's sessions, jobs, transcripts): of another type (its format changed, another program wrote it), as if it were not there, never
    // an exception that stops the view at its start and its reader thread later
    std::string text_(const cluster::Json& from, const char* key)
    {
        const auto it = from.find(key);
        return it != from.end() && it->is_string() ? it->get<std::string>() : std::string();
    }

    // Claude Code from its transcript: its last entry the user's (a prompt, a tool's result): the model answers (working); a tool asked not
    // answered: working while it runs (a child of its own), else waits for you (a permission, a question); end_turn or interrupted: idle
    std::string transcript_state_(const std::filesystem::path& transcript, const bool running)
    {
        std::ifstream in(transcript, std::ios::binary);
        if (!in) return "";
        in.seekg(0, std::ios::end);
        const std::streamoff size = in.tellg();
        in.seekg(std::max<std::streamoff>(0, size - 131072));
        std::string last;
        for (std::string line; std::getline(in, line);)
            if (line.find("\"type\":\"assistant\"") != std::string::npos || line.find("\"type\":\"user\"") != std::string::npos
                || line.find("\"subtype\":\"turn_duration\"") != std::string::npos)
                last = line;
        if (last.empty() || last.find("\"subtype\":\"turn_duration\"") != std::string::npos) return "idle"; // its turn ended
        if (last.find("\"type\":\"user\"") != std::string::npos) return last.find("Request interrupted") != std::string::npos ? "idle" : "working";
        if (last.find("\"tool_use\"") != std::string::npos) return running ? "working" : "question";
        return last.find("\"stop_reason\":\"end_turn\"") != std::string::npos ? "idle" : "working";
    }

    // the title of a Claude Code conversation (its summary, else its first prompt), read once per transcript
    std::string title_(const std::filesystem::path& transcript)
    {
        static std::mutex lock;
        static std::map<std::string, std::string> titles;
        std::lock_guard<std::mutex> guard(lock);
        if (titles.contains(transcript.string())) return titles[transcript.string()];
        std::ifstream in(transcript);
        std::string title;
        std::string line;
        for (int n = 0; n < 400 && std::getline(in, line); ++n) {
            if (line.find("\"summary\"") == std::string::npos && line.find("\"type\":\"user\"") == std::string::npos) continue;
            const cluster::Json entry = cluster::json_parse(line, nullptr, false);
            if (!entry.is_object()) continue;
            if (text_(entry, "type") == "summary") {
                title = text_(entry, "summary");
                break;
            }
            if (title.empty() && text_(entry, "type") == "user" && entry.contains("message") && entry["message"].is_object()) {
                const cluster::Json content = entry["message"].value("content", cluster::Json());
                if (content.is_string()) title = content.get<std::string>();
                else if (content.is_array())
                    for (const cluster::Json& part: content)
                        if (text_(part, "type") == "text" && title.empty()) title = text_(part, "text");
                if (title.starts_with("<")) title.clear(); // a command or a hook, not what was asked
            }
        }
        title = cluster::one_line(title, 80);
        titles[transcript.string()] = title;
        return title;
    }

    std::vector<Proc> procs_(void)
    {
        std::vector<Proc> out;
        std::error_code error;
        const uid_t me = ::getuid();
        for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator("/proc", error)) {
            const std::string id = entry.path().filename().string();
            if (id.empty() || !std::all_of(id.begin(), id.end(), [](const char c) {return std::isdigit(static_cast<unsigned char>(c));})) continue;
            struct stat info{};
            if (::stat(entry.path().c_str(), &info) != 0 || info.st_uid != me) continue;
            Proc p;
            p.pid = std::atoi(id.c_str());
            std::ifstream args(entry.path() / "cmdline", std::ios::binary);
            for (std::string arg; std::getline(args, arg, '\0');)
                p.argv.push_back(arg);
            if (p.argv.empty()) continue;
            std::ifstream stat(entry.path() / "stat");
            std::string line;
            std::getline(stat, line);
            const std::size_t close = line.rfind(')');
            if (close == std::string::npos) continue;
            std::istringstream rest(line.substr(close + 2));
            std::string state;
            rest >> state >> p.ppid;
            std::string skip;
            for (int i = 0; i < 9; ++i)
                rest >> skip;
            unsigned long long utime = 0, stime = 0;
            rest >> utime >> stime;
            p.ticks = utime + stime;
            const std::string first = std::filesystem::path(p.argv[0]).filename().string();
            p.name = (first == "node" || first == "bun" || first == "python3" || first == "python") && p.argv.size() > 1 ? std::filesystem::path(p.argv[1]).filename().string() : first; // xstyle: ignore LU-ARGS (the command line of another process, not ours)
            out.push_back(p);
        }
        return out;
    }

} // namespace

_cold std::vector<cluster::SupAgent> cluster::supervisor_agents(void)
{
    // the agents running on this computer outside xcluster (a terminal of their own): Claude Code, Codex, OpenCode, Qwen Code,
    // Gemini, Aider, Ollama; their state from their CPU, their transcript, their children (a shell running: their background)
    static std::mutex lock;
    static std::map<int, std::pair<unsigned long long, std::int64_t>> before; // pid: its CPU ticks, when (ms)
    std::lock_guard<std::mutex> guard(lock);
    static const std::map<std::string, std::string> agents = {{"claude", "claude"}, {"codex", "codex"}, {"opencode", "opencode"}, {"qwen", "qwen"},
        {"gemini", "gemini"}, {"aider", "aider"}, {"ollama", "ollama"}};
    const std::vector<Proc> all = procs_();
    std::map<int, const Proc*> by;
    for (const Proc& p: all)
        by[p.pid] = &p;
    const std::string mine = cluster::self_exe().string();
    const std::function<bool(int)> under_cluster = [&](int pid) { // started by xcluster (its sessions): not an outside one
        for (int depth = 0; depth < 12 && pid > 1; ++depth) {
            std::error_code error;
            std::string exe = std::filesystem::read_symlink("/proc/" + std::to_string(pid) + "/exe", error).string();
            if (exe.ends_with(" (deleted)")) exe.resize(exe.size() - 10);
            if (!error && (exe == mine || std::filesystem::path(exe).filename() == "xcluster")) return true; // any install of it
            const auto it = by.find(pid);
            if (it == by.end()) return false;
            pid = it->second->ppid;
        }
        return false;
    };
    const std::int64_t nowMs = cluster::now_ms();
    const long hz = ::sysconf(_SC_CLK_TCK);
    static std::map<std::string, std::pair<std::int64_t, std::vector<cluster::Conversation>>> conversations; // agent: <read at, its list>
    std::vector<cluster::SupAgent> out;
    std::map<int, std::pair<unsigned long long, std::int64_t>> seen;
    for (const Proc& p: all) {
        const auto agent = agents.find(p.name);
        if (agent == agents.end()) continue;
        if (by.contains(p.ppid) && agents.contains(by[p.ppid]->name)) continue; // a child of an agent (its own helpers)
        if (agent->second == "ollama" && !(p.argv.size() > 1 && (p.argv[1] == "serve" || p.argv[1] == "run" || p.argv[1] == "runner"))) continue;
        if (under_cluster(p.ppid)) continue;
        cluster::SupAgent a;
        a.pid = p.pid;
        a.agent = agent->second;
        std::error_code error;
        a.cwd = std::filesystem::read_symlink("/proc/" + std::to_string(p.pid) + "/cwd", error).string();
        const std::string tty = std::filesystem::read_symlink("/proc/" + std::to_string(p.pid) + "/fd/0", error).string();
        a.tty = tty.starts_with("/dev/pts/") ? tty.substr(5) : std::string();
        seen[p.pid] = {p.ticks, nowMs};
        if (before.contains(p.pid) && nowMs > before[p.pid].second)
            a.cpu = 100.0 * static_cast<double>(p.ticks - before[p.pid].first) / static_cast<double>(hz) / (static_cast<double>(nowMs - before[p.pid].second) / 1000.0);
        bool shell = false; // a shell or a command of its own running (its background, a tool)
        for (const Proc& c: all)
            shell = shell || (c.ppid == p.pid && (c.name == "bash" || c.name == "sh" || c.name == "zsh" || c.name == "fish")); // not its MCP servers
        // its conversation: the newest one of this agent in its folder
        std::int64_t updated = 0;
        std::filesystem::path transcript;
        std::string status; // Claude Code: its own status (~/.claude/sessions/<pid>.json), the job it parked
        std::string parked;
        if (a.agent == "claude") {
            const std::optional<cluster::Json> own = cluster::read_json(cluster::expand_home("~/.claude/sessions") / (std::to_string(p.pid) + ".json"));
            if (own && own->is_object()) {
                status = text_(*own, "status");
                parked = text_(*own, "parkedJobId");
                const std::string session = text_(*own, "sessionId");
                a.title = text_(*own, "name");
                for (const std::filesystem::directory_entry& project: std::filesystem::directory_iterator(cluster::expand_home("~/.claude/projects"), error))
                    if (!session.empty() && std::filesystem::exists(project.path() / (session + ".jsonl"), error)) transcript = project.path() / (session + ".jsonl");
                if (!transcript.empty()) {
                    a.id = session;
                    updated = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::file_clock::to_sys(std::filesystem::last_write_time(transcript, error))
                        .time_since_epoch()).count();
                    if (a.title.empty()) a.title = title_(transcript);
                }
            }
        }
        if (a.agent == "claude" && transcript.empty()) { // no session file: its folder in ~/.claude/projects (the path, every other character a -), its newest transcript
            std::string folder;
            for (const char c: a.cwd)
                folder += std::isalnum(static_cast<unsigned char>(c)) ? c : '-';
            std::filesystem::file_time_type newest{};
            for (const std::filesystem::directory_entry& f: std::filesystem::directory_iterator(cluster::expand_home("~/.claude/projects") / folder, error))
                if (f.path().extension() == ".jsonl" && f.last_write_time(error) > newest) {
                    newest = f.last_write_time(error);
                    transcript = f.path();
                }
            if (!transcript.empty()) {
                a.id = transcript.stem().string();
                updated = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::file_clock::to_sys(newest).time_since_epoch()).count();
                a.title = title_(transcript);
            }
        } else if (a.agent != "ollama" && a.agent != "aider") { // the others: their list, read again every 15 s at most
            if (!conversations.contains(a.agent) || cluster::now() - conversations[a.agent].first >= 15)
                conversations[a.agent] = {cluster::now(), cluster::external_conversations(a.agent, 100)};
            for (const cluster::Conversation& c: conversations[a.agent].second)
                if (c.cwd == a.cwd && c.updated > updated) {
                    updated = c.updated;
                    a.id = c.id;
                    a.title = c.title.empty() ? c.first : c.title;
                    transcript = c.path;
                }
        } else if (a.agent == "ollama") {
            a.title = p.argv.size() > 2 ? p.argv[1] + " " + p.argv[2] : p.argv.size() > 1 ? p.argv[1] : std::string("ollama");
        }
        a.updated = updated;
        const bool fresh = updated > 0 && cluster::now() - updated < 4;
        const std::string told = a.agent == "claude" && !transcript.empty() ? transcript_state_(transcript, shell || a.cpu > 4) : std::string();
        if (!parked.empty() && status == "idle") a.state = "idle"; // its work handed to a background job (listed with the jobs)
        else if (status == "busy" || status == "working" || status == "running" || told == "working" || a.cpu > 4 || fresh) a.state = "working";
        else if (status == "waiting" || status == "blocked" || told == "question") a.state = "question";
        else if (shell) a.state = "background";
        else a.state = "idle";
        if (!parked.empty()) a.title = (a.title.empty() ? std::string() : a.title + " · ") + "its work in a background job (below)";
        out.push_back(a);
    }
    before = seen;
    // the background jobs of Claude Code (its daemon): working (tempo active), waiting for you (blocked), a finished one for 2 h
    std::error_code error;
    for (const std::filesystem::directory_entry& job: std::filesystem::directory_iterator(cluster::expand_home("~/.claude/jobs"), error)) {
        const std::optional<cluster::Json> state = cluster::read_json(job.path() / "state.json");
        if (!state || !state->is_object()) continue;
        const std::string tempo = text_(*state, "tempo");
        const std::string phase = text_(*state, "state");
        const std::int64_t at = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::file_clock::to_sys(std::filesystem::last_write_time(job.path() / "state.json", error))
            .time_since_epoch()).count();
        if ((phase == "done" || tempo == "idle") && cluster::now() - at > 7200) continue;
        cluster::SupAgent a;
        a.agent = "claude job";
        a.cwd = text_(*state, "cwd");
        // waiting for you: what it needs (its question, the reply it suggests), else its last request
        const std::string needs = text_(*state, "needs");
        const std::string reply = text_(*state, "suggestedReply");
        a.title = text_(*state, "name") + (text_(*state, "detail").empty() ? std::string() : " · " + cluster::one_line(text_(*state, "detail"), 80));
        if (tempo == "blocked" && !needs.empty()) a.needs = needs + (reply.empty() ? std::string() : "  (suggested reply: " + reply + ")");
        a.state = tempo == "active" ? "working" : tempo == "blocked" ? "question" : phase == "done" ? "done" : "idle";
        a.tty = "job " + job.path().filename().string();
        a.updated = at;
        out.push_back(a);
    }
    std::sort(out.begin(), out.end(), [](const cluster::SupAgent& x, const cluster::SupAgent& y) {return x.agent != y.agent ? x.agent < y.agent : x.pid < y.pid;});
    return out;
}

_cold std::string cluster::supervisor_agent_open(const cluster::SupAgent& agent)
{
    // its conversation in the main xcluster, as a copy (a fork: the terminal it runs in keeps its own)
    if (agent.id.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no conversation of it to open (" + agent.agent + ")");
    const cluster::Json done = cluster::supervisor_detail::ask_(cluster::supervisor_detail::main_socket_(), {{"cmd", "import"}, {"agent", agent.agent}, {"id", agent.id},
        {"name", cluster::one_line(agent.title.empty() ? agent.agent : agent.title, 30)}, {"fork", true}});
    if (!done.value("ok", false))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, done.value("error", std::string(cluster::display_named("the main xcluster does not run (start it first)"))));
    return cluster::display_named("opened in the main xcluster as a copy (its terminal keeps the original)");
}
