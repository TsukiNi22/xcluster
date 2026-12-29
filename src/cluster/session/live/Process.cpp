/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Process.cpp

File Description:
##  A live session: what its process says, read line by line
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/live/SessionShared.hpp"
#include "cluster/session/Attachments.hpp"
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
#include <sys/wait.h>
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

static constexpr std::int64_t FORCE_READ_MS = 2000; // a stop: its pipes read that long at most once its agent is gone

namespace cluster::session_detail { // namespace start

_cold void add_(cluster::Usage& to, const cluster::Usage& from)
{
    to.input += from.input;
    to.output += from.output;
    to.cacheRead += from.cacheRead;
    to.cacheCreation += from.cacheCreation;
    to.cacheCreation1h += from.cacheCreation1h;
    to.thinking += from.thinking;
}

_cold Prepared prepare_(const cluster::Queued& queued, const bool blocks, const bool attached)
{
    // what was pasted: between <pasted> and </pasted> for the agent, the plain text in the transcript
    std::string sent = cluster::paste_reveal(cluster::attach_neutral(queued.context.empty() ? queued.text : queued.context + "\n\n" + queued.text));
    const std::string line = cluster::attach_line(queued.images); // for the agent alone, never in the transcript entry
    Prepared out{cluster::paste_keep(queued.text), sent, cluster::Json::array()}; // its pastes still marked: their place found once the images are in
    for (std::size_t i = 0; i < queued.images.size(); ++i) {
        const std::string& path = queued.images[i];
        const std::string token = "[Image #" + std::to_string(i + 1) + "]";
        for (std::size_t at = out.shown.find(token); at != std::string::npos; at = out.shown.find(token, at + path.size() + 9)) // after what it put (a path holding the token: never read again)
            out.shown.replace(at, token.size(), "[Image: " + path + "]");
        for (std::size_t at = out.prompt.find(token); !attached && at != std::string::npos; at = out.prompt.find(token, at + path.size() + 1))
            out.prompt.replace(at, token.size(), "@" + path);
        if (!blocks) continue;
        std::ifstream file(path, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (bytes.empty()) continue;
        const std::string extension = cluster::lower(std::filesystem::path(path).extension().string());
        const std::string media = extension == ".jpg" || extension == ".jpeg" ? "image/jpeg" : extension == ".gif" ? "image/gif"
            : extension == ".webp" ? "image/webp" : "image/png";
        out.content.push_back(cluster::Json::object({{"type", "image"}, {"source", {{"type", "base64"}, {"media_type", media}, {"data", utils::smanip::codec::Base64Codec().encode(bytes)}}}}));
    }
    out.shown = cluster::paste_strip(out.shown, &out.pastes);
    if (!line.empty()) {
        sent += "\n" + line;
        out.prompt += "\n" + line;
    }
    // one object (an initializer list given to insert() would add its elements: ["type", "text"], refused by the API)
    if (!out.content.empty()) out.content.insert(out.content.begin(), cluster::Json::object({{"type", "text"}, {"text", sent}}));
    return out;
}

_nodiscard bool asked_(const cluster::Queued& prompt)
{
    // a prompt whose answer someone waits for: the global session, a task (the user's, a wake-up, a schedule: nobody)
    return prompt.origin == "mcp" || prompt.origin == "task";
}

} // namespace end

_cold void cluster::Session::read_(void)
{
    // stdout / stderr of the process read in the worker until both are closed, then the end of the process
    this->_workerId = std::this_thread::get_id();
    const int outFd = this->_outFd;
    const int errFd = this->_errFd;
    utils::encapsulation::Poll poll;
    int open = 0;
    for (const int fd: {outFd, errFd})
        if (fd != -1) {
            poll.link(fd, EPOLLIN);
            ++open;
        }
    std::array<char, 16384> chunk{};
    std::set<int> closed;
    while (open > 0) {
        if (this->_detach) return; // handed over to the next version: its pipes left open, its process running
        // a stop, forced or not: its agent is dead, a process detached from it may hold these pipes for ever
        if (const std::int64_t gone = this->_forcedAt != 0 ? this->_forcedAt.load() : this->_goneAt.load(); gone != 0 && cluster::now_ms() - gone > FORCE_READ_MS) {
            for (const int fd: {outFd, errFd})
                if (!closed.contains(fd)) {
                    poll.unlink(fd);
                    ::close(fd);
                }
            break;
        }
        for (const epoll_event& event: poll.wait(500)) {
            const int fd = event.data.fd;
            const ssize_t size = ::read(fd, chunk.data(), chunk.size());
            if (size <= 0) {
                poll.unlink(fd);
                ::close(fd);
                closed.insert(fd);
                --open;
                (fd == outFd ? this->_outFd : this->_errFd) = -1; // never handed over
                continue;
            }
            std::string& buffer = fd == outFd ? this->_outBuffer : this->_errBuffer;
            buffer.append(chunk.data(), static_cast<std::size_t>(size));
            if (buffer.size() > 512U * 1024U * 1024U) buffer.clear(); // no line without end (an agent gone wrong): never the memory of the computer
            for (std::size_t nl = buffer.find('\n'); nl != std::string::npos; nl = buffer.find('\n')) {
                const std::string line = buffer.substr(0, nl);
                buffer.erase(0, nl + 1);
                if (fd == outFd) {
                    this->line_(line);
                } else {
                    std::lock_guard<std::mutex> lock(this->_mutex);
                    this->_stderr = (this->_stderr + line + "\n").substr(this->_stderr.size() > 4000 ? this->_stderr.size() - 4000 : 0);
                }
            }
        }
    }
    int code = -1;
    try {
        if (this->_process) {
            const utils::encapsulation::Status status = this->_process->wait();
            code = status.exited ? status.code : 128 + status.sig;
        } else if (int status = 0; ::waitpid(this->_running, &status, 0) == this->_running) { // handed over: still a child of this process
            code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        }
    } catch (const std::exception& e) { // reaped elsewhere: it ended all the same
        cluster::debug("session", this->_data.spec.name + ": the end of its agent not read: " + e.what());
    }
    this->_running = -1;
    {
        std::lock_guard<std::mutex> lock(this->_mutex); // a prompt being written never sees this descriptor closed, or given to something else
        if (this->_in != -1) {
            ::close(this->_in);
            this->_in = -1;
        }
    }
    this->finished_(code);
}

_cold void cluster::Session::runTurns_(void)
{
    this->_workerId = std::this_thread::get_id();
    while (!this->_stopping) {
        std::string prompt;
        std::vector<std::string> images;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_pending.empty() || this->_data.spec.halted) {
                this->_busy = false;
                return;
            }
            // codex and opencode take the pictures as files of their command line: the text keeps its "[Image #N]"
            const bool attached = this->_launch.backend.provider.driver == "codex" || this->_launch.backend.provider.driver == "opencode";
            const cluster::session_detail::Prepared prepared = cluster::session_detail::prepare_(this->_pending.front(), false, attached);
            prompt = prepared.prompt;
            images = attached ? this->_pending.front().images : std::vector<std::string>();
            this->entry_(cluster::EntryKind::User, prepared.shown, prepared.pastes, this->_pending.front().origin);
            this->_data.warming = this->_pending.front().warm; // a keep-warm wake-up: nothing to tell of this turn
            this->_turnAsked = cluster::session_detail::asked_(this->_pending.front());
            this->_pending.pop_front();
            this->queue_();
            this->_data.state = cluster::State::Working;
            this->_interruptAt = this->_interruptDue = 0; // of the turn before
            this->_turn = {};
            this->clearRunning_();
            this->turnStart_();
            this->_data.metrics.lastCost = 0.0; // a process per turn: its cost added step by step
            this->_lastText.clear();
        }
        this->touch_();
        try {
            this->spawn_(this->args_(prompt, images), false);
            this->read_();
        } catch (const utils::exception::IException& e) {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_data.state = cluster::State::Error;
            this->_data.lastError = std::string(e.what()) + ": " + e.info();
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_data.state = cluster::State::Error;
            this->_data.lastError = e.what();
        }
    }
    this->_workerId = std::thread::id();
    this->_busy = false;
}

_cold void cluster::Session::finished_(int code)
{
    std::vector<cluster::Event> events;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::string error = cluster::trim(this->_stderr);
        // the process that told the state of its background is gone: nothing can end them any more ("running" for ever: never a take-back again, an update waiting an hour)
        std::string lost;
        for (cluster::SubAgent& agent: this->_data.agents)
            if (agent.status == "running") {
                agent.status = "stopped";
                agent.ended = cluster::now_ms();
                agent.stopping = false;
                if (agent.background || agent.kind == "shell") lost += (lost.empty() ? "" : ", ") + cluster::one_line(agent.description, 60);
            }
        if (!lost.empty()) this->entry_(cluster::EntryKind::System, "stopped with its agent: " + lost);
        if (this->_data.metrics.estimated) this->_data.metrics.contextUsed = this->_contextReal; // what was guessed never told: back to what the API told
        this->real_();
        if (this->persistent()) {
            cluster::session_detail::add_(this->_data.metrics.total, this->_turn); // a turn cut by the end of its process: its requests were spent, never a step back
            cluster::session_detail::add_(this->_data.metrics.total, this->_live);
            this->_turn = {};
            this->_live = {};
            this->_data.metrics.current = {};
            this->clearRunning_();
            const bool turning = this->_data.state == cluster::State::Working || this->_data.state == cluster::State::Waiting;
            const bool killed = std::exchange(this->_killing, false); // stopped on purpose (a forced stop): no failure, started by the next prompt
            this->_interruptAt = this->_interruptDue = 0;
            this->_data.state = this->_stopping ? cluster::State::Stopped : killed ? cluster::State::Idle : cluster::State::Error;
            if (!this->_stopping && !killed) {
                this->_data.lastError = "agent exited (" + std::to_string(code) + ")" + (error.empty() ? "" : ": " + cluster::one_line(error, 300));
                if (turning) { // cut by the end of its agent: to retry
                    this->_data.stopped = true;
                    this->_data.failure = this->_data.lastError;
                }
                // what ran in the background ends here, its result will never come: told to whoever follows it (spontaneous), even with no callback owed any more
                events.push_back({cluster::Event::Kind::Exited, this->_data.spec.id, this->_data.lastError + (lost.empty() ? std::string() : " (stopped with it: " + lost + ")"), true, false, !lost.empty()});
            }
        } else {
            // per-turn driver: the end of the process is the end of the turn
            const bool interrupted = std::exchange(this->_interrupted, false);
            const bool failed = code != 0 && !this->_stopping && !interrupted;
            if (failed) this->_data.lastError = "exit " + std::to_string(code) + (error.empty() ? "" : ": " + cluster::one_line(error, 300));
            cluster::session_detail::add_(this->_data.metrics.total, this->_turn);
            this->_data.metrics.last = this->_turn;
            this->_data.metrics.current = {};
            this->clearRunning_();
            this->_data.metrics.turns++;
            this->_data.state = this->_stopping ? cluster::State::Stopped : failed ? cluster::State::Error : cluster::State::Idle;
            if (failed) {
                cluster::Entry entry{cluster::EntryKind::Error, this->_data.lastError, "", cluster::now()};
                this->_data.entries.push_back(entry);
            }
            this->_data.stopped = failed || interrupted; // to continue (Continue / F4)
            this->_data.failure = failed ? this->_data.lastError : std::string();
            const bool askedTurn = std::exchange(this->_turnAsked, false);
            const bool askedNext = std::any_of(this->_pending.begin(), this->_pending.end(), [](const cluster::Queued& q) {return cluster::session_detail::asked_(q);});
            events.push_back({cluster::Event::Kind::TurnDone, this->_data.spec.id, failed ? this->_data.lastError : this->_lastText, failed, interrupted, false, this->_data.warming, askedTurn, askedNext});
        }
    }
    this->touch_();
    this->tell_(events);
}

_cold void cluster::Session::tell_(const std::vector<cluster::Event>& events)
{
    // what a listener throws (an event of an unexpected shape) stays here: this thread reads the agent, its end would be the end of the core
    for (const cluster::Event& event: events) {
        try {
            if (this->_launch.listener) this->_launch.listener(event);
        } catch (const std::exception& e) {
            cluster::debug("session", this->_data.spec.name + ": an event not handled: " + e.what());
        }
    }
}

/* parsing */
_cold void cluster::Session::line_(const std::string& line)
{
    if (this->_forcedAt != 0 || cluster::trim(line).empty()) return; // being stopped by force: its last words change nothing
    cluster::Json event;
    try {
        event = cluster::json_parse(line);
    } catch (const cluster::Json::exception&) {
        return; // not a json line (banner, warning): ignored
    }
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::string& driver = this->_launch.backend.provider.driver;
        this->_heard = this->_data.heard = cluster::now_ms();
        this->_deaf = false;
        try {
            if (driver == "opencode") this->opencode_(event);
            else if (driver == "codex") this->codex_(event);
            else this->claude_(event);
        } catch (const std::exception& e) {
            // an event of an unexpected shape (a null where a text was, a new field type), a prompt not written to an agent ending: left
            // out, never the end of xcluster
            this->_stderr += std::string("event left out (") + e.what() + "): " + cluster::one_line(line, 200) + "\n";
        }
    }
    this->touch_();
    std::vector<cluster::Event> events;
    events.swap(cluster::session_detail::pending_events_);
    this->tell_(events);
}
