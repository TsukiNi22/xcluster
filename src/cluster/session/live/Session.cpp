/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Session.cpp

File Description:
##  A live session: its start, its process, its state read
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/tools/ToolManager.hpp"
#include "cluster/session/Session.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Wire.hpp"
#include <sys/epoll.h>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <fstream>
#include <sstream>
#include <fcntl.h>
#include <cstring>
#include <chrono>
#include <poll.h>
#include <cstdio>
#include <cctype>
#include <random>
#include <regex>
#include <tuple>
#include <array>
#include <cmath>
#include <set>
#include <map>

_cold static void cloexec_(const int fd)
{
    if (fd >= 0) ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC);
}

/* constructor */
_cold cluster::Session::Session(cluster::Launch launch)
    : _launch(std::move(launch))
{
    this->_made = cluster::now_ms();
    this->_data.spec = this->_launch.spec;
    this->_data.state = cluster::State::Idle;
    this->_data.metrics.cost = this->_launch.spec.cost;
    if (const cluster::Json& last = this->_launch.spec.usage; last.is_object() && last.contains("told") && last["told"].is_number() && last.contains("told_of") && last["told_of"].is_string()) {
        this->_told = last["told"].get<double>();
        this->_toldOf = last["told_of"].get<std::string>();
    }
    if (const cluster::Json& last = this->_launch.spec.usage; last.is_object() && last.contains("codex_of") && last["codex_of"].is_string()) {
        const std::function<std::int64_t(const char*)> count = [&last](const char* name) {
            const auto found = last.find(name);
            return found != last.end() && found->is_number_integer() ? found->get<std::int64_t>() : std::int64_t{0};
        };
        this->_codexTold = {count("codex_input"), count("codex_output"), count("codex_cache_read"), count("codex_cache_write"), 0, count("codex_thinking")};
        this->_codexToldOf = last["codex_of"].get<std::string>();
    }
    // the total restored by kind; a state of before (or a total zeroed: a new conversation) has no split that adds up: all as input
    const cluster::Json& split = this->_launch.spec.usage;
    const std::function<std::int64_t(const char*)> kept = [&split](const char* name) {
        const auto found = split.is_object() ? split.find(name) : split.end();
        return found != split.end() && found->is_number_integer() ? found->get<std::int64_t>() : std::int64_t{0};
    };
    cluster::Usage total{kept("input"), kept("output"), kept("cache_read"), kept("cache_write"), kept("cache_write_1h"), kept("thinking")};
    if (total.total() == this->_launch.spec.tokens && total.total() > 0) {
        this->_data.metrics.total = total;
        this->_data.metrics.unsplit = kept("unsplit") != 0;
    } else {
        this->_data.metrics.total.input = this->_launch.spec.tokens;
        this->_data.metrics.unsplit = this->_launch.spec.tokens > 0; // kept with it: a split that adds up would not say it
    }
    if (this->_launch.spec.tokens > 0) this->_data.metrics.turns = static_cast<int>(kept("turns")); // counted apart: kept with or without a split
    // Claude Code and opencode tell a cost; Codex and Qwen Code none (not available, never $0)
    this->_data.metrics.costKnown = !this->_launch.backend.provider.local && this->_launch.backend.provider.driver == "claude";
    if (this->_launch.backend.provider.driver == "claude" && this->_launch.backend.provider.name != "anthropic"
        && this->_launch.backend.provider.name != "anthropic-api")
        this->_data.metrics.costKnown = false; // claude prices other models as if they were Claude ones
    // the window of another agent is not told by it (Codex: in its rollout, after a turn): not available, never a guess
    if (this->_launch.backend.provider.driver != "claude") this->_data.metrics.contextWindow = 0;
    std::error_code error;
    std::filesystem::create_directories(this->_launch.log.parent_path(), error);
    this->_memBytes = std::max<std::uintmax_t>(this->_launch.memoryBytes, 64 * 1024);
    this->_memEntries = this->_launch.memoryEntries;
    if (const int limit = this->_launch.transcriptLimitMb; limit > 0) // its oldest entries dropped before it is read
        (void)cluster::keep_newest(this->_launch.log, 0, static_cast<std::uintmax_t>(limit) * 1024 * 1024);
    this->_log.open(this->_launch.log, std::ios::app);
}

_cold void cluster::Session::limitLog(const std::uintmax_t maxBytes)
{
    std::error_code error;
    if (maxBytes == 0 || std::filesystem::file_size(this->_launch.log, error) <= maxBytes || error) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_log.close();
    (void)cluster::keep_newest(this->_launch.log, 0, maxBytes);
    this->_log.open(this->_launch.log, std::ios::app);
}

_cold cluster::Session::~Session()
{
    this->stop();
}

/* process */
_cold std::vector<std::string> cluster::Session::args_(const std::string& prompt, const std::vector<std::string>& images) const
{
    const cluster::SessionSpec& spec = this->_data.spec;
    const std::string& driver = this->_launch.backend.provider.driver;
    const std::string& model = this->_launch.backend.model;
    const std::string& mode = spec.mode;
    const std::vector<std::string> effort = cluster::effort_args(driver, spec.effort); // thinking / reasoning
    std::vector<std::string> args = {this->_launch.command};

    if (driver == "claude") {
        args.insert(args.end(), {"-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
            "--include-partial-messages", "--replay-user-messages", "--permission-prompt-tool", "stdio"}); // replay: the prompts of claude.ai
        // without it claude refuses to switch to bypassPermissions later (it only makes the mode possible)
        if (this->_launch.allowBypass) args.push_back("--allow-dangerously-skip-permissions");
        if (!mode.empty()) args.insert(args.end(), {"--permission-mode", mode});
        if (!model.empty()) args.insert(args.end(), {"--model", model});
        args.insert(args.end(), effort.begin(), effort.end());
        if (!spec.claudeId.empty()) args.insert(args.end(), {"--resume", spec.claudeId});
        if (!spec.claudeId.empty() && spec.fork) args.push_back("--fork-session"); // a copy: its own id from now on
        if (!spec.claudeId.empty() && !spec.resumeAt.empty()) args.insert(args.end(), {"--resume-session-at", spec.resumeAt}); // after a rewind
    } else if (driver == "qwen") {
        const std::string approval = mode == "plan" ? "plan" : mode == "acceptEdits" || mode == "auto" ? "auto-edit"
            : mode == "bypassPermissions" ? "yolo" : "default";
        args.insert(args.end(), {"-o", "stream-json", "--approval-mode", approval, "--auth-type", "openai"});
        if (!model.empty()) args.insert(args.end(), {"-m", model});
        if (!spec.claudeId.empty()) args.insert(args.end(), {"-r", spec.claudeId});
        args.insert(args.end(), {"-p", prompt});
    } else if (driver == "opencode") {
        args.insert(args.end(), {"run", "--format", "json"});
        if (!model.empty()) args.insert(args.end(), {"-m", model});
        args.insert(args.end(), effort.begin(), effort.end());
        if (!spec.claudeId.empty()) args.insert(args.end(), {"-s", spec.claudeId});
        if (mode == "bypassPermissions") args.push_back("--auto");
        for (const std::string& image: images) args.push_back("--file=" + image);
        args.insert(args.end(), {"--", prompt});
    } else if (driver == "codex") {
        args.insert(args.end(), {"exec", "--json", "--skip-git-repo-check"});
        args.insert(args.end(), this->_launch.driverArgs.begin(), this->_launch.driverArgs.end()); // before resume: options of exec
        if (mode == "bypassPermissions") args.push_back("--dangerously-bypass-approvals-and-sandbox");
        else args.insert(args.end(), {"--sandbox", mode == "acceptEdits" || mode == "auto" ? "workspace-write" : "read-only"});
        if (!model.empty()) args.insert(args.end(), {"-m", model});
        args.insert(args.end(), effort.begin(), effort.end());
        if (!spec.claudeId.empty()) args.insert(args.end(), {"resume", spec.claudeId});
        for (const std::string& image: images) args.push_back("--image=" + image); // one value each: the prompt is never taken for one
        args.push_back(prompt);
    }
    args.insert(args.end(), this->_launch.extraArgs.begin(), this->_launch.extraArgs.end());
    args.insert(args.end(), spec.extraArgs.begin(), spec.extraArgs.end());
    return args;
}

_cold void cluster::Session::spawn_(const std::vector<std::string>& args, const bool input)
{
    // sh reads its environment (the API key...) on a pipe (fd 3), goes to <cwd> and execs <agent> <args>: nothing secret in
    // a command line (/proc/<pid>/cmdline is readable by every user of the computer); the child only dup2 then exec
    // (safe after a fork in a threaded program)
    std::string variables;
    // claude -p has no todo tools by default: given (its todo list: the Tasks session, its panel)
    if (std::none_of(this->_launch.env.begin(), this->_launch.env.end(), [](const std::pair<std::string, std::string>& v) {return v.first == "CLAUDE_CODE_ENABLE_TODO_TOOLS";}))
        variables += "CLAUDE_CODE_ENABLE_TODO_TOOLS=true\n";
    for (const auto &[name, value]: this->_launch.env)
        if (name.find('\n') == std::string::npos && value.find('\n') == std::string::npos) variables += name + "=" + value + "\n";
    const std::string marker = std::to_string(::getpid()) + ":" + this->_data.spec.id + ":" + std::to_string(cluster::now_ms());
    variables += "XCLUSTER_AGENT=" + marker + "\n"; // inherited by all it starts: found again by a forced stop
    std::vector<std::string> envArgs = {"-c", "while IFS= read -r v; do export \"$v\"; done <&3; exec 3<&-; cd \"$1\" || exit 126; shift; exec \"$@\"", "sh",
        cluster::expand_home(this->_data.spec.cwd).string()};
    envArgs.insert(envArgs.end(), args.begin(), args.end());
    utils::encapsulation::Pipe environment;
    environment.trigger();
    cloexec_(environment.getWrite());
    for (std::size_t written = 0; written < variables.size();) {
        const ssize_t size = ::write(environment.getWrite(), variables.data() + written, variables.size() - written);
        if (size <= 0) throw utils::exception::ErrorException(utils::exception::InternalCode::Write, "the environment of the agent not written");
        written += static_cast<std::size_t>(size);
    }
    environment.closeWrite();

    utils::encapsulation::Pipe in;
    utils::encapsulation::Pipe out;
    utils::encapsulation::Pipe err;
    in.trigger();
    out.trigger();
    err.trigger();
    for (const int fd: {in.getRead(), in.getWrite(), out.getRead(), out.getWrite(), err.getRead(), err.getWrite()})
        cloexec_(fd);
    if (!input) in.closeWrite();

    std::unique_ptr<utils::encapsulation::Process> process = std::make_unique<utils::encapsulation::Process>();
    utils::encapsulation::Dup toIn(in.getRead(), STDIN_FILENO);
    utils::encapsulation::Dup toOut(out.getWrite(), STDOUT_FILENO);
    utils::encapsulation::Dup toErr(err.getWrite(), STDERR_FILENO);
    utils::encapsulation::Dup toEnv(environment.getRead(), 3);
    process->dup(toIn);
    process->dup(toOut);
    process->dup(toErr);
    process->dup(toEnv);
    // a session of its own (setsid, same pid: exec without a fork): the signals of the terminal (its tab closed: SIGHUP)
    // never reach the agent, xcluster stops it itself
    int pid = -1;
    if (cluster::has_command("setsid")) {
        envArgs.insert(envArgs.begin(), "sh");
        pid = static_cast<int>(process->spawn("setsid", envArgs));
    } else {
        pid = static_cast<int>(process->spawn("sh", envArgs));
    }
    environment.closeRead();

    // Parent: keep the write end of stdin and the read ends of the outputs (released from the Pipe objects)
    in.closeRead();
    out.closeWrite();
    err.closeWrite();
    if (input) (void)::fcntl(in.getWrite(), F_SETFL, ::fcntl(in.getWrite(), F_GETFL) | O_NONBLOCK); // a full stdin never holds the lock for long (write_)
    this->_outFd = out.getRead();
    this->_errFd = err.getRead();
    const int stdinFd = input ? in.getWrite() : -1;
    in.setWrite(-1);
    out.setRead(-1);
    err.setRead(-1);
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_process = std::move(process); // under the lock: an interrupt reads it
    this->_outBuffer.clear();
    this->_errBuffer.clear();
    this->_in = stdinFd;
    this->_data.pid = pid;
    this->_running = pid;
    this->_marker = marker;
    this->_agentStart = cluster::process_start(pid);
    this->_forcedAt = 0;
    this->_data.lastError.clear();
    this->_stderr.clear();
    this->_costBase = this->_data.metrics.cost;
    this->_processCost = 0.0;
    // a resumed conversation: its first total may hold what was already counted (found at the first result)
    this->_baseline = this->_launch.backend.provider.driver == "claude" && !this->_data.spec.claudeId.empty() ? -1.0 : 0.0;
    this->_toldBefore = this->_toldOf == this->_data.spec.claudeId ? this->_told : 0.0;
}

_cold void cluster::Session::start(void)
{
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    if (!this->persistent() || this->_worker.joinable()) return;
    this->_stopping = false;
    if (this->adopt_()) return; // an update: its agent goes on
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_data.state = cluster::State::Starting;
        this->_turnOver = this->_deaf = this->_killing = false;
        this->_interruptAt = this->_interruptDue = 0;
    }
    this->touch_();
    cluster::busy_step("starting " + this->_data.spec.name + " (" + this->_launch.backend.provider.driver + " in " + cluster::short_path(this->_data.spec.cwd) + ")");
    // The process is started here (an error goes to the caller), read by the worker
    try {
        this->spawn_(this->args_(""), true);
    } catch (const utils::exception::IException& e) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_data.state = cluster::State::Error;
        this->_data.lastError = std::string(e.what()) + ": " + e.info();
        throw;
    }
    {
        // claude waits for the first message before its init: ready as soon as it runs
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_data.state == cluster::State::Starting) this->_data.state = cluster::State::Idle;
        this->_heard = cluster::now_ms(); // idle from here
        this->_data.asleep = this->_timers = false;
        // its initialize answered once it is loaded (its tools, MCP): "ready" (xcluster ready, its notification)
        if (this->_launch.backend.provider.driver == "claude" && this->_in != -1)
            this->write_({{"type", "control_request"}, {"request_id", "init-" + std::to_string(cluster::now())}, {"request", {{"subtype", "initialize"}}}});
        if (!this->_launch.remoteName.empty() && cluster::remote_unavailable(this->_launch.backend).empty() && this->_in != -1)
            this->write_({{"type", "control_request"}, {"request_id", "rc-on-" + std::to_string(cluster::now())},
                {"request", {{"subtype", "remote_control"}, {"enabled", true}, {"name", this->_launch.remoteName}}}});
    }
    this->startReader_();
}

_cold void cluster::Session::startParked(void)
{
    // nothing to hand over, keep warm or reach from afar: idle without a process until send() finds it down and starts it
    bool parked = false;
    {
        const std::lock_guard<std::recursive_mutex> life(this->_life);
        std::lock_guard<std::mutex> lock(this->_mutex);
        parked = this->persistent() && !this->_worker.joinable() && this->_handed.is_null() && !this->_data.spec.keepWarm
            && !this->_data.spec.global && this->_launch.remoteName.empty();
        if (parked) this->_data.state = cluster::State::Idle;
    }
    if (parked) this->touch_();
    else this->start();
}

_cold void cluster::Session::startReader_(void)
{
    this->_worker = cluster::guarded([this]() {
        try {
            this->read_();
        } catch (const std::exception& e) { // whatever happens to one session, never the end of every other one
            cluster::debug("session", this->_data.spec.name + ": its reader stopped: " + e.what());
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_data.state = cluster::State::Error;
            this->_data.lastError = std::string("its reader stopped: ") + e.what();
        }
        this->_workerId = std::thread::id(); // ended: once joined, the next thread made may have this id (a prompt it serves is no self-join)
    });
}

_cold void cluster::Session::restart(void)
{
    // not from the reader thread: it is joined here. Only when still down: a prompt may have started its agent again meanwhile, its reader lives as long
    // as that agent, joined under _life nothing could ever stop it (stop() takes _life first)
    const std::lock_guard<std::recursive_mutex> life(this->_life);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (this->_retired) return;
    }
    if (!this->down_()) return;
    if (this->_worker.joinable()) this->_worker.join();
    this->start();
}

_cold bool cluster::Session::down_(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_in == -1 || this->_data.state == cluster::State::Stopped || this->_data.state == cluster::State::Error;
}

_cold void cluster::Session::retire(const bool on)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_retired = on;
}

cluster::Snapshot cluster::Session::snapshot(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::Snapshot copy = this->_data;
    copy.version = this->_version;
    return copy;
}

cluster::Snapshot cluster::Session::snapshotLight(void) const
{
    // its entries set aside while the rest is copied (under its lock), then put back: never copied
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::vector<cluster::Entry>& entries = const_cast<std::vector<cluster::Entry>&>(this->_data.entries);
    std::vector<cluster::Entry> aside;
    aside.swap(entries);
    cluster::Snapshot copy = this->_data;
    entries.swap(aside);
    copy.version = this->_version;
    return copy;
}

bool cluster::Session::holds(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return !this->_data.permissions.empty();
}

cluster::Snapshot cluster::Session::snapshotSince(const std::vector<std::uint64_t>& held, std::vector<std::uint64_t>& now, cluster::Delta& delta) const
{
    // as snapshotLight, then only the entries past the ones held: a long transcript never copied to send one line
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::vector<cluster::Entry>& entries = const_cast<std::vector<cluster::Entry>&>(this->_data.entries);
    now.clear();
    now.reserve(entries.size());
    for (const cluster::Entry& entry: entries)
        now.push_back(cluster::entry_hash(entry));
    delta = cluster::entries_delta(held, now);
    std::vector<cluster::Entry> aside;
    aside.swap(entries);
    cluster::Snapshot copy = this->_data;
    entries.swap(aside);
    copy.entries.assign(entries.begin() + static_cast<std::ptrdiff_t>(delta.keep), entries.end());
    copy.version = this->_version;
    return copy;
}

cluster::SessionSpec cluster::Session::spec(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::SessionSpec spec = this->_data.spec;
    spec.cost = this->_data.metrics.cost;
    spec.tokens = this->_data.metrics.total.total();
    const cluster::Usage& total = this->_data.metrics.total;
    spec.usage = {{"input", total.input}, {"output", total.output}, {"cache_read", total.cacheRead}, {"cache_write", total.cacheCreation},
        {"cache_write_1h", total.cacheCreation1h}, {"thinking", total.thinking}, {"turns", this->_data.metrics.turns}, {"unsplit", this->_data.metrics.unsplit ? 1 : 0}};
    if (this->_told > 0.0 && std::isfinite(this->_told)) spec.usage.update({{"told", this->_told}, {"told_of", this->_toldOf}});
    if (!this->_codexToldOf.empty())
        spec.usage.update({{"codex_of", this->_codexToldOf}, {"codex_input", this->_codexTold.input}, {"codex_output", this->_codexTold.output},
            {"codex_cache_read", this->_codexTold.cacheRead}, {"codex_cache_write", this->_codexTold.cacheCreation}, {"codex_thinking", this->_codexTold.thinking}});
    return spec;
}

std::tuple<cluster::State, std::size_t, bool> cluster::Session::brief(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const bool safety = std::any_of(this->_data.permissions.begin(), this->_data.permissions.end(), [](const cluster::Permission& p) {return p.safety && !p.hidden;});
    return {this->_data.state, this->_data.asked(), safety};
}

cluster::State cluster::Session::state(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_data.state;
}

/* state name */
const char* cluster::state_name(cluster::State state)
{
    switch (state) {
        case cluster::State::Starting: return "starting";
        case cluster::State::Idle: return "idle";
        case cluster::State::Working: return "working";
        case cluster::State::Waiting: return "permission";
        case cluster::State::Remote: return "remote";
        case cluster::State::Error: return "error";
        case cluster::State::Stopped: return "stopped";
    }
    return "?";
}
