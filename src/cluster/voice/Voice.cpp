/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Voice.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/voice/Voice.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/agent/Auth.hpp"
#include <sys/epoll.h>
#include <sys/prctl.h>
#include <functional>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <optional>
#include <fcntl.h>
#include <chrono>
#include <cctype>
#include <array>
#include <regex>

/* tools */
_cold static std::int64_t now_ms_(void)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

_cold static std::string engine_voice_(const std::string& voices, const std::string& language)
{
    // [voice] say_voices "fr=ff_siwis, en=bf_emma, es=kokoro:ef_dora": the one of the language, empty: none
    for (const std::string& entry: cluster::split(voices, ',')) {
        const std::size_t equal = entry.find('=');
        if (equal != std::string::npos && cluster::lower(cluster::trim(entry.substr(0, equal))) == language) return cluster::trim(entry.substr(equal + 1));
    }
    return "";
}

_cold static std::string normalize_(const std::string& text)
{
    // lower case, punctuation as spaces, single spaces: "Ok, Claude !" -> "ok claude"
    std::string out;
    for (const char c: cluster::lower(text)) {
        const bool keep = std::isalnum(static_cast<unsigned char>(c)) || (static_cast<unsigned char>(c) & 0x80);
        if (keep) out += c;
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    return cluster::trim(out);
}

_cold static std::optional<std::string> wake_rest_(const std::string& text, const std::string& phrases)
{
    // The words after the first wake phrase found (any variant of the comma list), std::nullopt when absent
    const std::string heard = " " + normalize_(text) + " ";
    for (const std::string& variant: cluster::split(phrases, ',')) {
        const std::string phrase = " " + normalize_(variant) + " ";
        if (phrase.size() <= 2) continue;
        const std::size_t at = heard.find(phrase);
        if (at == std::string::npos) continue;
        // keep the original words after the phrase (same number of words skipped)
        const std::size_t skip = cluster::split(heard.substr(0, at + phrase.size()), ' ').size();
        const std::vector<std::string> words = cluster::split(text, ' ');
        std::string rest;
        for (std::size_t i = skip; i < words.size(); ++i)
            rest += (rest.empty() ? "" : " ") + words[i];
        while (!rest.empty() && (rest.front() == ',' || rest.front() == ':' || rest.front() == '!' || rest.front() == '.')) rest = cluster::trim(rest.substr(1));
        return rest;
    }
    return std::nullopt;
}

/* constructor */
_cold cluster::Voice::Voice(cluster::Manager& manager)
    : _manager(manager)
{
    if (!this->_manager.replica()) this->_manager.onGlobalAnswer = [this](const std::string& text) {this->speak(text);}; // an interface: its core reads them
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    // loaded now: its model takes ~10 s; push mode: at the first press (nothing records before); a replica: the voice of its core
    if (conf.enabled && conf.mode != "push" && !this->_manager.replica()) this->start();
}

_cold cluster::Voice::~Voice()
{
    this->halt();
}

_cold void cluster::Voice::halt(void)
{
    this->_manager.onGlobalAnswer = nullptr;
    if (this->_checker.joinable()) this->_checker.join();
    this->stop();
    this->mute();
}

/* listening */
_cold void cluster::Voice::start(void)
{
    if (this->onListener_()) return; // said aloud: it runs
    std::lock_guard<std::recursive_mutex> lifecycle(this->_lifecycle);
    if (this->_listening || !this->_manager.config().voice.enabled || this->_manager.replica()) return;
    if (this->_listener.joinable()) this->_listener.join();
    this->_listening = true;
    this->_ready = false;
    this->_loadStart = cluster::now();
    this->_lastStart = now_ms_();
    this->_idleSince = now_ms_();
    this->_listener = cluster::guarded(&cluster::Voice::listen_, this);
    cluster::debug("voice", "listening started (" + this->_manager.config().voice.listenCommand + ")");
    ++this->_version;
}

_cold void cluster::Voice::stop(void)
{
    const bool own = this->onListener_(); // said aloud: the listener ends by itself, never joined from its own thread
    std::unique_lock<std::recursive_mutex> lifecycle(this->_lifecycle, std::defer_lock);
    if (!own) lifecycle.lock();
    if (this->_listening) cluster::debug("voice", "listening stopped");
    this->_listening = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_open = false; // stopped by the user: the tick starts nothing again in push mode
        this->_partial.clear(); // its live line gone at once
    }
    ++this->_version;
    const pid_t pid = this->_listenPid;
    if (pid > 0) ::kill(pid, SIGTERM);
    if (!own && this->_listener.joinable()) this->_listener.join();
    ++this->_version;
}

/* an interface of the core: the voice of its core */
_cold cluster::Json cluster::Voice::remote_(void) const
{
    const cluster::Json state = this->_manager.replicaState("voice");
    return state.is_object() ? state : cluster::Json::object();
}

_cold bool cluster::Voice::forward_(const std::string& action, const std::string& text)
{
    if (!this->_manager.replica()) return false;
    try {
        (void)this->_manager.call({{"cmd", "voice"}, {"action", action}, {"text", text}});
    } catch (const utils::exception::IException& e) {
        this->_manager.notice(GLOBAL_ID, std::string("voice: ") + e.info(), true);
    }
    return true;
}

_cold cluster::Json cluster::Voice::json(void) const
{
    cluster::Json pending = cluster::Json::array();
    for (const cluster::Pending& p: this->pending())
        pending.push_back({{"text", p.text}, {"target", p.target}, {"deadline", p.deadline}, {"paused", p.paused}});
    return {{"listening", this->listening()}, {"ready", this->ready()}, {"running", this->running()}, {"speaking", this->speaking()},
        {"armed", this->armed()}, {"version", this->version()}, {"pending", pending}, {"silent", this->silent()}};
}

/* the microphone */
std::string cluster::Voice::silent(void) const
{
    if (this->_manager.replica()) return this->remote_().value("silent", std::string());
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_silent;
}

_cold void cluster::Voice::checkMicrophone_(void)
{
    if (this->_checking.exchange(true)) return; // one at a time: the one running tells it
    if (this->_checker.joinable()) this->_checker.join();
    this->_micChecked = now_ms_();
    this->_checker = cluster::guarded([this]() {
        const std::string warning = this->listening() ? cluster::microphone_warning() : std::string();
        const bool asked = this->_micTell.exchange(false);
        bool appeared = false;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            appeared = this->_silent.empty() && !warning.empty();
            changed = this->_silent != warning;
            this->_silent = warning;
        }
        if (!warning.empty() && (asked || appeared)) this->_manager.notice(this->screen_(), "voice: " + warning, true);
        if (changed) ++this->_version;
        this->_checking = false;
    });
}

bool cluster::Voice::listening(void) const
{
    if (this->_manager.replica()) return this->remote_().value("listening", false);
    return this->_manager.config().voice.mode == "push" ? this->_open.load() && this->_listening.load() : this->_listening.load();
}

_cold void cluster::Voice::toggle(void)
{
    // push mode: the key opens / closes what is taken, voice-listen kept a while after it closes; other modes: pause / resume
    if (this->forward_("toggle")) return;
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    if (!conf.enabled) return;
    std::unique_lock<std::recursive_mutex> lifecycle(this->_lifecycle, std::defer_lock);
    if (!this->onListener_()) lifecycle.lock();
    if (conf.mode == "push") {
        const bool open = !(this->_open && this->_listening); // stopped under it: opened again, never closed twice
        if (open) this->start();
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            this->_open = open;
            if (!open) {
                // closed: the live line gone; what was said is sent after the end of the last sentence (grace) and the confirmation
                this->_partial.clear();
                this->_idleSince = now_ms_();
                this->_graceUntil = now_ms_() + 2500;
                for (cluster::Pending& pending: this->_pending)
                    if (pending.deadline == 0) pending.deadline = this->_graceUntil + conf.confirmSeconds * 1000;
            }
        }
        ++this->_version;
    } else {
        this->_paused = this->_listening.load();
        if (this->_listening) this->stop();
        else this->start();
    }
    if (!this->listening()) return;
    this->_micTell = true;
    this->checkMicrophone_(); // never unmuted: told
}

_cold void cluster::Voice::listen_(void)
{
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    this->_listenThread = std::this_thread::get_id();
    std::vector<std::string> args = {"--json", "--partial"};
    if (conf.onlyMe) args.push_back("--only-me");
    if (!conf.listenModel.empty()) args.insert(args.end(), {"--model", conf.listenModel}); // else its own choice (voice-models)
    if (conf.endSilence > 0.0) args.insert(args.end(), {"--end-silence", std::to_string(conf.endSilence)});
    if (!cluster::trim(conf.listenLanguage).empty()) args.insert(args.end(), {"--language", cluster::trim(conf.listenLanguage)});
    this->_model = conf.listenModel;
    this->_endSilence = conf.endSilence;
    this->_language = conf.listenLanguage;

    // voice-listen: one JSON object per sentence on stdout, the partial hypothesis on stderr
    utils::encapsulation::Pipe out;
    utils::encapsulation::Pipe err;
    out.trigger();
    err.trigger();
    for (const int fd: {out.getRead(), out.getWrite(), err.getRead(), err.getWrite()})
        ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC);
    utils::encapsulation::Process process;
    process.dup(out.getWrite(), STDOUT_FILENO);
    process.dup(err.getWrite(), STDERR_FILENO);
    const std::string program = cluster::expand_home(conf.listenCommand).string(); // argv made before the fork
    std::vector<char*> argv = {const_cast<char*>(program.c_str())};
    for (const std::string& arg: args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    try {
        this->_listenPid = process.spawn();
        if (this->_listenPid == 0) { // the child
            (void)::prctl(PR_SET_PDEATHSIG, SIGTERM); // gone with this thread, whatever ends xcluster: no microphone left open
            (void)::execvp(argv[0], argv.data()); // xstyle: ignore LU-SYSCALL (prctl between the fork and the exec)
            ::_exit(127);
        }
    } catch (const utils::exception::IException& e) {
        this->_listening = false;
        return;
    }
    out.closeWrite();
    err.closeWrite();
    if (!this->_listening) ::kill(this->_listenPid, SIGTERM); // stopped while it started

    utils::encapsulation::Poll poll;
    poll.link(out.getRead(), EPOLLIN);
    poll.link(err.getRead(), EPOLLIN);
    std::string outBuffer;
    std::string errBuffer;
    std::array<char, 4096> chunk{};
    int open = 2;
    while (open > 0) {
        for (const epoll_event& event: poll.wait(300)) {
            const int fd = event.data.fd;
            const ssize_t size = ::read(fd, chunk.data(), chunk.size());
            if (size <= 0) {
                poll.unlink(fd);
                --open;
                continue;
            }
            if (fd == out.getRead()) {
                outBuffer.append(chunk.data(), static_cast<std::size_t>(size));
                for (std::size_t nl = outBuffer.find('\n'); nl != std::string::npos; nl = outBuffer.find('\n')) {
                    const std::string line = outBuffer.substr(0, nl);
                    outBuffer.erase(0, nl + 1);
                    try {
                        this->heard_(cluster::json_parse(line).value("text", std::string()));
                    } catch (const cluster::Json::exception&) {}
                }
            } else {
                // partial hypothesis: "\r\033[K<text>" without new line ("voice-listen: ready" once the model is loaded)
                errBuffer.append(chunk.data(), static_cast<std::size_t>(size));
                if (errBuffer.find("voice-listen:") != std::string::npos) { // its own messages ("ready"), not a partial text
                    if (errBuffer.find("ready") != std::string::npos && !this->_ready) {
                        // the speech model loaded (~10 s): told, its notification when it took long
                        this->_ready = true;
                        const std::int64_t took = cluster::now() - this->_loadStart;
                        this->_manager.notice(GLOBAL_ID, "voice ready: the speech model is loaded (" + std::to_string(took) + " s)");
                        if (took >= 3)
                            (void)this->_manager.notify({"voice", "the voice is ready", "its speech model is loaded (" + std::to_string(took) + " s): speak",
                                cluster::Face::Attentive, false, "message"}, "ready");
                    }
                    errBuffer.clear();
                    ++this->_version;
                    continue;
                }
                if (conf.mode == "push" && !this->_open) {
                    errBuffer.clear();
                    continue;
                }
                const std::size_t cr = errBuffer.rfind('\r');
                std::string partial = cr == std::string::npos ? errBuffer : errBuffer.substr(cr + 1);
                partial = std::regex_replace(partial, std::regex("\x1b\\[[0-9;]*[A-Za-z]"), "");
                if (cluster::voice_noise(partial)) partial.clear(); // ".": nobody speaks
                {
                    std::lock_guard<std::mutex> lock(this->_mutex);
                    // closed or stopped meanwhile (same lock): a late chunk never brings the live line back
                    if (!this->_listening || (conf.mode == "push" && !this->_open)) {errBuffer.clear(); continue;}
                    this->_partial = cluster::tail_utf8(cluster::one_line(partial, 100000), 300); // its end: what is being said
                }
                if (!partial.empty()) this->_lastSound = now_ms_(); // the user speaks: what waits is held
                if (errBuffer.size() > 8192) errBuffer.erase(0, errBuffer.size() - 1024);
                ++this->_version;
            }
        }
    }
    (void)process.wait();
    this->_listenPid = -1;
    this->_listening = false;
    this->_ready = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_partial.clear();
    }
    ++this->_version;
}

_cold void cluster::Voice::heard_(const std::string& heard)
{
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    std::string text = cluster::trim(heard);
    {
        // the end of a sentence: its live text over, whatever becomes of it (kept, it stayed for ever)
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_partial.clear();
    }
    ++this->_version;
    if (cluster::voice_noise(text)) return; // "." alone: ignored
    if (conf.mode == "push" && !this->_open && now_ms_() > this->_graceUntil) return; // push-to-talk closed
    if (const std::string done = this->_manager.asking().spoken(text); !done.empty()) { // a question shown: its words
        this->_manager.notice(GLOBAL_ID, "voice: \"" + text + "\": " + done);
        ++this->_version;
        return;
    }
    if (const std::string clicked = this->clickAction_(text); !clicked.empty()) { // the label of an action shown
        this->_manager.notice(GLOBAL_ID, "voice: \"" + text + "\": " + clicked);
        ++this->_version;
        return;
    }
    if (this->command_(text)) return; // "annule" / "envoie" said alone: on what waits (no wake phrase needed)
    text = cluster::vocabulary_correct(text, this->terms_()); // the proper names the recognition bent
    const bool late = conf.mode == "push" && !this->_open; // the end of a sentence after F5: joins what is waiting

    // Wake mode: nothing is taken before the wake phrase; the phrase with a command sends it, the phrase alone
    // arms the listening for wake_seconds (the next sentence is the command)
    if (conf.mode == "wake") {
        const std::int64_t now = now_ms_();
        const std::optional<std::string> rest = wake_rest_(text, conf.wakeWord);
        if (rest) {
            if (rest->empty()) {
                this->_armedUntil = now + conf.wakeSeconds * 1000;
                ++this->_version;
                if (!conf.wakeReply.empty()) this->say_(conf.wakeReply);
                return;
            }
            text = *rest;
        } else if (now <= this->_armedUntil) {
            // the sentence following the phrase alone
        } else {
            return;
        }
        this->_armedUntil = 0;
    }

    // push mode: sent when F5 closes the listening (deadline 0 until then)
    const bool holding = conf.mode == "push" && this->_open;
    const cluster::VoiceRoute route = this->route(text);
    cluster::Pending pending{route.text, route.target, holding ? 0 : now_ms_() + conf.confirmSeconds * 1000};
    pending.follow = route.target.empty();
    {
        // the next sentences of the same utterance (still waiting, same target) go in the same prompt
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_pending.empty() && this->_pending.back().follow == pending.follow && this->_pending.back().target == pending.target) {
            this->_pending.back().text += " " + pending.text;
            if (!late) this->_pending.back().deadline = pending.deadline; // its countdown full again
            this->_pending.back().paused = false;
        } else {
            this->_pending.push_back(pending);
        }
        this->_partial.clear();
    }
    ++this->_version;
    if (conf.confirmSeconds <= 0 && !holding) this->confirm();
}

/* where a sentence goes */
_cold cluster::VoiceRoute cluster::Voice::route(const std::string& text) const
{
    // the session named goes first; the rest to the one on screen (target = current, an empty target until sent) or to the
    // global one
    const std::string rest = this->_manager.config().voice.target == "global" ? std::string(GLOBAL_ID) : std::string();
    return cluster::voice_route(text, rest, [this](const std::string& word) -> std::pair<std::string, std::string> {
        try {
            const std::string id = this->_manager.resolve(word);
            const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(id);
            return {id, snap ? snap->spec.name : std::string()};
        } catch (const utils::exception::IException&) {
            return {};
        }
    });
}

_cold std::string cluster::Voice::screen_(void) const
{
    const std::string id = this->_manager.frontSession();
    return !id.empty() && id != TASKS_ID && this->_manager.snapshot(id) ? id : std::string(GLOBAL_ID);
}

/* voice commands and vocabulary */
_cold cluster::VoiceMatch cluster::Voice::voiceWord(const std::string& text, const bool waiting) const
{
    // a sentence that is only a cancel / send word: exact, or close to one while a transcription waits
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    cluster::VoiceWords words = cluster::voice_words(cluster::voice_words_path(conf.words)); // edited: taken at once
    words.cancel.insert(words.cancel.end(), conf.cancelWords.begin(), conf.cancelWords.end());
    words.send.insert(words.send.end(), conf.sendWords.begin(), conf.sendWords.end());
    return cluster::voice_match(text, {{"cancel", words.cancel}, {"send", words.send}}, waiting);
}

_cold std::string cluster::Voice::clickAction_(const std::string& text)
{
    // the buttons of the actions displays (the session shown, the global one): the one whose label is said, clicked
    const std::string said = cluster::vocabulary_key(text);
    if (said.size() < 3) return "";
    for (const std::string& id: {this->screen_(), std::string(GLOBAL_ID)}) {
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(id);
        if (!snap) continue;
        std::size_t seen = 0;
        for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && seen < 10; ++it) {
            if (it->kind != cluster::EntryKind::Display) continue;
            ++seen;
            const cluster::Json d = cluster::json_parse(it->text, nullptr, false);
            if (!d.is_object() || d.value("type", std::string()) != "actions") continue;
            for (std::size_t i = 0; i < d["buttons"].size(); ++i)
                if (cluster::vocabulary_key(d["buttons"][i].value("label", std::string())) == said) {
                    try {
                        return this->_manager.displayAct(id, d.value("id", std::string()), {{"item", i}});
                    } catch (const utils::exception::IException& e) {
                        return e.info();
                    }
                }
        }
    }
    return "";
}

_cold bool cluster::Voice::command_(const std::string& text)
{
    // a sentence that is only a cancel / send word: on the transcriptions waiting (a close word taken too); cancel with
    // nothing waiting (exact only) stops the answer being read and the turn of the global session
    bool waiting = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        waiting = !this->_pending.empty();
    }
    const cluster::VoiceMatch match = this->voiceWord(text, waiting);
    const std::string& word = match.action;
    if (word.empty()) return false;
    const std::function<void(const std::string&)> notice = [&](const std::string& what) {
        this->_manager.notice(this->screen_(), match.exact ? "voice: \"" + text + "\": " + what : "voice: heard \"" + text + "\": " + word);
    };
    if (word == "cancel") {
        if (waiting) {
            this->cancel();
            notice("the transcription waiting dropped");
            return true;
        }
        const std::optional<cluster::Snapshot> global = this->_manager.snapshot(GLOBAL_ID);
        const bool working = global && (global->state == cluster::State::Working || global->state == cluster::State::Waiting);
        if (!this->speaking() && !working) return false; // nothing to stop: a prompt like the others
        this->mute();
        if (working) {
            try {
                this->_manager.interrupt(GLOBAL_ID);
            } catch (const utils::exception::IException&) {}
        }
        notice(working ? "the answer stopped" : "the reading stopped");
        return true;
    }
    if (waiting && word == "send") {
        this->confirm();
        notice("sent now");
        return true;
    }
    return false;
}

_cold std::vector<cluster::Term> cluster::Voice::terms_(void)
{
    // the file and the map of this computer read again when they changed; the sessions and the user every time
    const cluster::Config& config = this->_manager.config();
    const std::filesystem::path file = cluster::vocabulary_path(config.voice.vocabulary);
    const std::filesystem::path machine = cluster::config_dir() / "machine.md";
    std::error_code error;
    const std::filesystem::file_time_type fileTime = std::filesystem::last_write_time(file, error);
    const std::filesystem::file_time_type machineTime = std::filesystem::last_write_time(machine, error);
    if (fileTime != this->_fileTime || machineTime != this->_machineTime || this->_fileTerms.empty()) {
        this->_fileTerms = cluster::vocabulary_file(file);
        for (const cluster::Term& term: cluster::vocabulary_projects(machine))
            if (std::none_of(this->_fileTerms.begin(), this->_fileTerms.end(), [&](const cluster::Term& t) {return t.keys.front() == term.keys.front();}))
                this->_fileTerms.push_back(term);
        this->_fileTime = fileTime;
        this->_machineTime = machineTime;
    }
    std::vector<cluster::Term> terms = this->_fileTerms;
    for (const cluster::Snapshot& snap: this->_manager.list(false))
        cluster::vocabulary_add(terms, snap.spec.name);
    cluster::vocabulary_add(terms, config.user.nickname);
    if (const char* login = std::getenv("USER")) cluster::vocabulary_add(terms, login);
    return terms;
}

/* pending transcriptions */
_cold void cluster::Voice::tick(void)
{
    // voice-listen follows the config: started when the voice is enabled (again 10 s after a crash), stopped when not
    if (this->_manager.replica()) return; // an interface: its core listens, reads, sends
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    // a new question of an agent: read aloud with its options (answered by voice: a number, valide, retour...)
    (void)this->_manager.asking().check();
    if (const std::optional<cluster::Ask> ask = this->_manager.asking().current(); ask && conf.enabled && conf.speak
        && ask->requestId + ":" + std::to_string(ask->index) != this->_askSpoken) {
        this->_askSpoken = ask->requestId + ":" + std::to_string(ask->index);
        const cluster::Json& q = ask->questions[ask->index];
        std::string said = ask->name + " : " + q.value("question", std::string());
        int n = 0;
        for (const cluster::Json& option: q.value("options", cluster::Json::array()))
            said += " " + std::to_string(++n) + ", " + option.value("label", std::string()) + ".";
        this->mute();
        this->say_(said);
    }
    // push mode closed: nothing records after a while (voice-listen has no pause), loaded again at the next press
    const bool idle = conf.mode == "push" && !this->_open;
    if (!conf.enabled) {
        if (this->_listening || this->_open) this->stop();
    } else if (idle && this->_listening && now_ms_() - this->_idleSince > VOICE_RELEASE_MS) {
        this->stop();
    } else if (!idle && !this->_listening && !this->_paused && now_ms_() - this->_lastStart > 10000) {
        this->start();
    } else if (this->_listening && (conf.listenModel != this->_model || conf.endSilence != this->_endSilence || conf.listenLanguage != this->_language)) {
        // voice-listen again on them, the key as it was
        const bool open = this->_open;
        this->stop();
        this->_open = open;
        this->start();
    }
    // a microphone muted while it listens: seen within a few seconds, its warning kept while it lasts
    if (this->listening()) {
        if (now_ms_() - this->_micChecked >= 3000) this->checkMicrophone_();
    } else {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_silent.empty()) {
            this->_silent.clear();
            ++this->_version;
        }
    }
    // the session on screen changed: the transcription waiting for it shown again
    if (const std::string shown = this->screen_(); shown != this->_shown) {
        this->_shown = shown;
        ++this->_version;
    }
    std::vector<cluster::Pending> ready;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const std::int64_t now = now_ms_();
        if (!this->_partial.empty() && now - this->_lastSound > 10000) { // a live text no sentence ever ended
            this->_partial.clear();
            ++this->_version;
        }
        // the user speaks ("…" / live text), or stopped less than 2 s ago (the end of the sentence still decoded): its
        // countdown stopped and full again (confirm_seconds) once the new text is added - or sent / dropped by a word
        const bool speaking = !cluster::trim(this->_partial).empty() || now - this->_lastSound < 2000;
        for (cluster::Pending& pending: this->_pending) {
            if (pending.deadline == 0) continue; // push-to-talk still open
            if (speaking) pending.deadline = now + conf.confirmSeconds * 1000;
            if (pending.paused != speaking) ++this->_version;
            pending.paused = speaking;
        }
        for (auto it = this->_pending.begin(); it != this->_pending.end();) {
            if (it->deadline != 0 && it->deadline <= now && !speaking) { // 0: push-to-talk still open
                ready.push_back(*it);
                it = this->_pending.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const cluster::Pending& pending: ready)
        this->dispatch_(pending);
    if (!ready.empty()) ++this->_version;
}

_cold void cluster::Voice::dispatch_(const cluster::Pending& pending)
{
    const std::string target = pending.follow ? this->screen_() : pending.target; // the session on screen now
    try {
        // The global session knows a voice message can hold misheard words (global.md)
        this->_manager.send(target, target == GLOBAL_ID ? "[voice] " + pending.text : pending.text);
        this->_manager.addHistory({pending.text, {}, {}}, target); // said by the user: in the history
    } catch (const utils::exception::IException& e) {
        this->_manager.notice(target, std::string("voice: ") + e.info(), true);
    }
}

_cold void cluster::Voice::confirm(void)
{
    if (this->forward_("confirm")) return;
    std::vector<cluster::Pending> ready;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        ready.swap(this->_pending);
    }
    for (const cluster::Pending& pending: ready)
        this->dispatch_(pending);
    ++this->_version;
}

_cold void cluster::Voice::cancel(void)
{
    if (this->forward_("cancel")) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_pending.clear();
    this->_partial.clear(); // the live line too
    ++this->_version;
}

_cold void cluster::Voice::cancelLast(void)
{
    if (this->forward_("cancel_last")) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_pending.empty()) this->_pending.pop_back();
    ++this->_version;
}

_cold void cluster::Voice::edit(const std::string& text)
{
    if (this->forward_("edit", text)) return;
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (this->_pending.empty()) return;
    this->_pending.back().text = text;
    this->_pending.back().deadline = now_ms_() + this->_manager.config().voice.confirmSeconds * 1000;
    ++this->_version;
}

/* speech */
_cold void cluster::Voice::speak(const std::string& text)
{
    if (this->forward_("speak", text)) return;
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    if (!conf.enabled || !conf.speak || text.empty()) return;
    const std::string summary = cluster::summary_of(text, conf.summaryChars);
    if (summary.empty()) return;

    this->mute(); // a new answer replaces the one being read
    this->say_(summary);
}

_cold std::vector<std::string> cluster::Voice::sayArgs(const std::string& text) const
{
    // the engine and its voice for the language of the text ([voice] say_voices, else its default one); the Piper voice
    // of the language: the engine piper, the fallback of the others (no key, quota, model missing)
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    const std::string command = cluster::expand_home(conf.sayCommand).string();
    const std::string language = cluster::language_of(text);
    const std::string engine = cluster::trim(conf.sayEngine).empty() ? std::string("piper") : cluster::trim(conf.sayEngine);
    const std::string piper = language == "en" ? conf.voiceEn : language == "fr" ? conf.voiceFr : "";
    std::string voice = engine_voice_(conf.sayVoices, language);
    if (voice.empty() && engine == "piper") voice = piper;
    std::vector<std::string> args = {command, "-e", engine, "-l", language, "-f", piper};
    if (!voice.empty()) args.insert(args.end(), {"-v", voice});
    args.push_back(text);
    return args;
}

_cold void cluster::Voice::say_(const std::string& text)
{
    const std::vector<std::string> args = this->sayArgs(text);
    cluster::guarded([this, args]() {
        utils::encapsulation::Process process;
        try {
            const int null = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
            if (null != -1) {
                process.dup(null, STDOUT_FILENO);
                process.dup(null, STDERR_FILENO);
            }
            // setsid: voice-say leads a group of its own, its piper | pacat stopped with it (mute: the whole group)
            if (cluster::has_command("setsid")) this->_sayPid = process.spawn("setsid", args);
            else this->_sayPid = process.spawn(args[0], std::vector<std::string>(args.begin() + 1, args.end()));
            if (null != -1) ::close(null);
            ++this->_version;
            (void)process.wait();
        } catch (const utils::exception::IException&) {}
        this->_sayPid = -1;
        ++this->_version;
    }).detach();
}

_cold void cluster::Voice::mute(void)
{
    // the group of voice-say (its piper | pacat): the reading stops at once, xcluster closed too
    if (this->_manager.replica() && !this->speaking()) return; // nothing read by the core: nothing asked (Escape, Ctrl+C)
    if (this->forward_("mute")) return;
    const pid_t pid = this->_sayPid;
    if (pid <= 0) return;
    if (::kill(-pid, SIGTERM) != 0) ::kill(pid, SIGTERM);
}

_cold std::vector<std::string> cluster::voice_missing(const cluster::Config& config)
{
    const cluster::VoiceConf& conf = config.voice;
    const std::filesystem::path home = cluster::expand_home("~/.local/share/voice");
    const cluster::Auth auth(config);
    std::vector<std::string> missing;

    if (!cluster::has_command(conf.listenCommand)) missing.push_back("`" + conf.listenCommand + "` not found (voice-text tools: ~/testing/voice-text)");
    if (!cluster::has_command(conf.sayCommand)) missing.push_back("`" + conf.sayCommand + "` not found (voice-text tools: ~/testing/voice-text)");
    if (conf.onlyMe && !std::filesystem::exists(home / "speaker.json"))
        missing.push_back("your voice is not enrolled (only_me): run `voice-enroll` (then `voice-enroll --tune`)");
    for (const std::string& voice: {conf.voiceFr, conf.voiceEn}) {
        const std::string file = voice.find('_') == std::string::npos ? "fr_FR-" + voice : voice;
        if (!std::filesystem::exists(home / "voices" / (file + ".onnx")))
            missing.push_back("voice " + voice + " not installed: `voice-voices set " + voice + "` (downloads it)");
    }
    // French, English and mixed: Parakeet (or Whisper); the French streaming model alone recognizes French only
    const bool english = std::filesystem::exists(home / "models" / "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8")
        || std::filesystem::exists(home / "models" / "sherpa-onnx-whisper-small");
    if (!english) missing.push_back("no English / mixed speech model (only French is recognized): `voice-models install parakeet`");
    if (conf.listenModel == "kroko-fr") missing.push_back("[voice] listen_model = kroko-fr: French only (faster, live text)");
    // the engines chosen: their model, their API key (the local model / Piper meanwhile)
    const std::array<std::pair<std::string, std::string>, 2> chosen = {{{"listen", conf.listenModel}, {"say", conf.sayEngine}}};
    for (const auto &[kind, id]: chosen) {
        const cluster::VoiceEngine* engine = cluster::voice_engine(kind, id);
        if (engine == nullptr) {
            if (!id.empty()) missing.push_back("[voice] " + std::string(kind == "listen" ? "listen_model" : "say_engine") + " = " + id + ": unknown engine (xcluster engines)");
            continue;
        }
        const std::string instead = kind == "listen" ? "the local model meanwhile" : "Piper meanwhile";
        if (engine->local && !cluster::voice_engine_installed(*engine) && !engine->install.empty())
            missing.push_back(engine->id + " not installed: `" + engine->install + "` (" + instead + ")");
        const std::optional<cluster::Provider> provider = engine->provider.empty() ? std::nullopt : auth.find(engine->provider);
        if (provider && !auth.status(*provider).first)
            missing.push_back("no " + engine->id + " API key: `xcluster auth login " + engine->id + "` (made on " + engine->keyLink + "; " + instead + ")");
    }
    if (cluster::trim(conf.sayEngine) != "piper" && !cluster::trim(conf.sayEngine).empty() && !std::filesystem::exists(home / "bin" / "voice-tts"))
        missing.push_back("voice-tts not found (" + (home / "bin").string() + "): the engine " + conf.sayEngine + " needs it (Piper meanwhile)");
    return missing;
}

bool cluster::Voice::armed(void) const
{
    if (this->_manager.replica()) return this->remote_().value("armed", false);
    return now_ms_() <= this->_armedUntil;
}

std::vector<cluster::Pending> cluster::Voice::pending(void) const
{
    if (this->_manager.replica()) { // the ones of its core (its live text last, without a target)
        std::vector<cluster::Pending> list;
        for (const cluster::Json& p: this->remote_().value("pending", cluster::Json::array()))
            list.push_back({p.value("text", std::string()), p.value("target", std::string()), p.value("deadline", std::int64_t{0}), p.value("paused", false)});
        return list;
    }
    std::vector<cluster::Pending> list;
    std::string live;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        list = this->_pending;
        live = this->_partial;
    }
    for (cluster::Pending& p: list)
        if (p.follow) p.target = this->screen_(); // never under _mutex: the manager locks its own
    if (!live.empty()) list.push_back({live + " ...", "", 0});
    return list;
}

_cold bool cluster::Voice::waiting(void) const
{
    const std::vector<cluster::Pending> list = this->pending();
    return std::any_of(list.begin(), list.end(), [](const cluster::Pending& p) {return !p.target.empty();}); // the live text has none
}
