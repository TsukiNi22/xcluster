/**************************************************************\
Edition:
##  @date 15/10/2026 by @author Tsukini

File Name:
##  @file Manager-Describe.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/session/Display.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include <functional>
#include <algorithm>
#include <fstream>
#include <numeric>
#include <thread>
#include <regex>

/* tools */
struct Source {
    std::string first;      // its first prompt
    std::string text;       // its prompts and its last answer, for the model
};

_cold static std::string ai_title_(const std::string& claudeId)
{
    // the title Claude Code wrote in its transcript (its own sessions: "ai-title", a /rename there: "custom-title"), the last one
    if (claudeId.empty()) return "";
    std::error_code error;
    std::filesystem::path file;
    for (const std::filesystem::directory_entry& folder: std::filesystem::directory_iterator(cluster::expand_home("~/.claude/projects"), error))
        if (std::filesystem::exists(folder.path() / (claudeId + ".jsonl"), error)) file = folder.path() / (claudeId + ".jsonl");
    if (file.empty()) return "";
    std::ifstream in(file);
    std::string line;
    std::string title;
    while (std::getline(in, line)) {
        if (line.find("\"type\":\"ai-title\"") == std::string::npos && line.find("\"type\":\"custom-title\"") == std::string::npos) continue;
        const cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (json.is_discarded()) continue;
        for (const char* key: {"aiTitle", "customTitle"})
            if (json.contains(key) && json[key].is_string() && !json[key].get<std::string>().empty()) title = json[key].get<std::string>();
    }
    return cluster::one_line(title, 120);
}

_cold static Source source_(const std::string& id)
{
    // what it is about: its first prompt, its last two, its last answer (its log: a session of the trash too)
    std::ifstream in(cluster::data_dir() / "logs" / (id + ".jsonl"));
    std::vector<std::string> prompts;
    std::string answer;
    std::string line;
    while (std::getline(in, line)) {
        const cluster::Json json = cluster::json_parse(line, nullptr, false);
        if (json.is_discarded() || !json.is_object()) continue;
        const cluster::EntryKind kind = static_cast<cluster::EntryKind>(json.value("kind", 0));
        if (kind == cluster::EntryKind::User) prompts.push_back(json.value("text", std::string()));
        else if (kind == cluster::EntryKind::Assistant) answer = json.value("text", std::string());
    }
    if (prompts.empty()) return {};
    std::string text = "user: " + cluster::one_line(prompts.front(), 700);
    const std::size_t last = prompts.size() > 3 ? prompts.size() - 2 : 1; // its last two (after the first)
    for (std::size_t i = last; i < prompts.size(); ++i)
        text += "\nuser: " + cluster::one_line(prompts[i], 400);
    if (!answer.empty()) text += "\nassistant: " + cluster::one_line(answer, 700);
    return {prompts.front(), text};
}

struct OneShot {
    std::vector<std::string> args;  // the command (empty: none for this driver)
    cluster::Env env;               // its keys, its base URL: given apart, never on its command line
    std::string prompt;             // the words of the conversation: on its input, never on its command line
};

// the system prompt of a one-shot: a few lines in place of the one of Claude Code (a coding agent's, about 3000 tokens more a call)
static const std::string ONE_SHOT_SYSTEM = "You are a small helper of xcluster, a manager of coding agent sessions. You have no tool: answer only what "
    "the message asks, from what it gives, in plain text, nothing more.";
// the chat about a question (Alt+C): in a small box of the popup, so short; a whole session about it (Alt+S) has the room for the rest
static const std::string CHAT_SYSTEM = "You are the chat about a question in xcluster, a manager of coding agent sessions: an agent asks the user "
    "questions, and the user talks with you before answering them. You do not answer the agent: you help the user choose (explain the options, "
    "their consequences and costs, what you would pick and why), and you answer their other questions too. You are told where the user is in the "
    "popup and what each question holds (answered, ticked, typed, empty): \"this one\" is the question the user is on. Your answer is shown in a small box "
    "inside the question popup (a terminal, a window or a web page): 6 lines at most (about 80 words), plain sentences or a short list, no heading, "
    "no table, no code block, no preamble, in the language of the user. When a good answer needs more room (a table, code, a picture, a long "
    "comparison), give its gist and say in one line that Alt+S (the Session button in the window or the page) opens a whole session about these "
    "questions. " + cluster::ASK_CRITICAL + " When the user wants the questions themselves changed (reworded, removed, added, other options), say in one line that Alt+R "
    "(Tell the session) asks the agent to rewrite them in the popup. When the user asks you to answer, tick, choose or fill questions for them, and only then, say in one line what you chose and end "
    "your answer with one block <fill>{\"answers\": [{\"question\": 1, \"pick\": [\"an exact label\"]}, {\"question\": 2, \"other\": \"a text of "
    "its own\"}], \"show\": 2}</fill>: the questions numbered from 1 in their order, the labels exactly as given, pick and other together on a "
    "multiple choice, show the question to open or \"review\" (the page of every answer) and left out to stay where the user is. Questions sorted in "
    "categories (a menu of them in the popup, each answered / partial / empty): still numbered from 1 across all the categories in their order (Q1, "
    "Q2... in the state you are told), show also takes \"menu\" (the menu of the categories). It only fills the popup: the user checks the answers "
    "and sends them, never say they are sent.";

_cold static std::string model_spec_(const cluster::Auth& auth, const std::string& chosen, const std::string& sessionBackend)
{
    // the backend of a one-shot from its setting ([sessions] chat_model / describe_model): empty or "session" the one of the session,
    // <provider>[/<model>] as it is, a model alone: Anthropic's for a Claude name (sonnet, claude-sonnet-5-5...), else the provider of the session
    if (chosen.empty() || chosen == "session") return sessionBackend;
    if (chosen.find('/') != std::string::npos || auth.find(chosen)) return chosen;
    static const std::regex claude("^(claude-.*|opus|sonnet|haiku|fable)(\\[1m\\])?$", std::regex::icase);
    if (std::regex_match(chosen, claude)) return "anthropic/" + chosen;
    return sessionBackend.substr(0, sessionBackend.find('/')) + "/" + chosen;
}

_cold static OneShot one_shot_(const cluster::Config& config, const cluster::Auth& auth, const std::string& backendSpec,
    const std::string& prompt, const std::filesystem::path& answer, const bool small = true, const std::string& system = ONE_SHOT_SYSTEM)
{
    // one question to a model, its own process, nothing kept: the driver of the provider (claude, codex, opencode, qwen) with its
    // environment (keys, base URL); the provider of Anthropic: its small model (haiku). No tool, no MCP server, no hook of the user;
    // its system prompt given (claude: in place of its own, a few lines; the others: before the prompt, on its input)
    const cluster::Backend backend = auth.resolve(backendSpec);
    const std::string& driver = backend.provider.driver;
    const bool anthropic = backend.provider.name == "anthropic" || backend.provider.name == "anthropic-api";
    const std::string model = small && anthropic ? "haiku" : backend.model;
    std::vector<std::string> args = {config.command(driver)};
    // none with the prompt in its arguments: each one reads its input when it is no terminal
    if (driver == "claude") {
        args.insert(args.end(), {"-p", "--no-session-persistence", "--tools", "", "--strict-mcp-config", "--setting-sources", "", "--system-prompt", system});
        if (!model.empty()) args.insert(args.end(), {"--model", model});
        return {args, auth.env(backend), prompt};
    } else if (driver == "codex") {
        args.insert(args.end(), {"exec", "--skip-git-repo-check", "--sandbox", "read-only", "--output-last-message", answer.string()});
        if (!model.empty()) args.insert(args.end(), {"-m", model});
        args.emplace_back("-");
    } else if (driver == "opencode") {
        args.emplace_back("run");
        if (!model.empty()) args.insert(args.end(), {"-m", model});
    } else if (driver == "qwen") {
        args.insert(args.end(), {"--auth-type", "openai"});
        if (!model.empty()) args.insert(args.end(), {"-m", model});
    } else {
        return {};
    }
    return {args, auth.env(backend), system + "\n\n" + prompt};
}

_cold static std::optional<std::string> said_(const OneShot& command, const std::filesystem::path& answer, const int seconds, cluster::Abort* abort = nullptr)
{
    // the file it wrote (codex), else its output, its colors out; none: it failed
    const cluster::Captured out = cluster::capture_fed(command.args, command.prompt, command.env, cluster::data_dir().string(), seconds, abort);
    if (out.code != 0) return std::nullopt;
    std::error_code error;
    std::string text = out.out;
    if (std::filesystem::is_regular_file(answer, error)) {
        std::ifstream in(answer);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        std::filesystem::remove(answer, error);
    }
    return std::regex_replace(text, std::regex("\x1b\\[[0-9;?]*[A-Za-z]"), "");
}

_cold static std::string answer_(const OneShot& command, const std::filesystem::path& answer, cluster::Abort* abort = nullptr)
{
    // its whole answer ("" failed)
    return cluster::trim(said_(command, answer, 120, abort).value_or(""));
}

// what a one-shot does now, for who shows it live: its tokens, its phase, its text so far
using Live_ = std::function<void(std::int64_t, const std::string&, const std::string&)>;

_cold static std::string reading_(const std::string& tool, const cluster::Json& input)
{
    // "reading <what>": the tool of the helper and what it was given
    std::string what = tool.starts_with("mcp__") ? tool.substr(tool.rfind("__") + 2) : tool == "Read" ? "a file" : "the files";
    for (const char* key: {"file_path", "pattern", "session", "query"})
        if (const cluster::Json v = cluster::json_field(input, key, cluster::Json()); v.is_string()) {
            const std::string given = v.get<std::string>();
            if (std::string(key) == "file_path") what = std::filesystem::path(given).filename().string();
            else what += " " + given;
            break;
        }
    return "reading " + cluster::one_line(what, 60);
}

_cold static void follow_(const cluster::Json& event, std::string& phase, std::string& partial, bool& fresh)
{
    // one event of claude (stream-json): the phase it says, the text of the message being written
    const std::string type = event.value("type", std::string());
    if (type == "system" && event.value("subtype", std::string()) == "api_retry") {
        phase = "no answer from the model yet, trying again";
    } else if (type == "user") {
        phase = "thinking"; // a result of a tool given back
    } else if (type == "assistant") {
        for (const cluster::Json& block: cluster::json_field(cluster::json_field(event, "message", cluster::Json::object()), "content", cluster::Json::array()))
            if (block.is_object() && block.value("type", std::string()) == "tool_use")
                phase = reading_(block.value("name", std::string()), cluster::json_field(block, "input", cluster::Json::object()));
    } else if (type == "stream_event") {
        const cluster::Json e = cluster::json_field(event, "event", cluster::Json::object());
        const std::string kind = e.value("type", std::string());
        const cluster::Json block = cluster::json_field(e, "content_block", cluster::Json::object());
        const cluster::Json delta = cluster::json_field(e, "delta", cluster::Json::object());
        if (kind == "message_start") {
            fresh = true; // its text replaces the former one once it writes: nothing disappears while a tool is read
        } else if (kind == "content_block_start" && block.value("type", std::string()) == "tool_use") {
            phase = reading_(block.value("name", std::string()), cluster::Json::object());
        } else if (kind == "content_block_start" && block.value("type", std::string()) == "thinking") {
            phase = "thinking";
        } else if (kind == "content_block_delta" && delta.value("type", std::string()) == "text_delta") {
            if (std::exchange(fresh, false)) partial.clear();
            partial += delta.value("text", std::string());
            phase = "writing";
        } else if (kind == "content_block_delta" && delta.value("type", std::string()) == "thinking_delta") {
            phase = "thinking";
        }
    }
}

_cold static std::string streamed_(const OneShot& command, const std::function<void(std::int64_t)>& told, cluster::Json* ended = nullptr, const int seconds = 120,
    cluster::Abort* abort = nullptr, const Live_& live = {})
{
    // its answer from the events of claude (stream-json): its tokens told as they come (its text and thinking so far, about 4 characters a
    // token, exact once counted; told 4 times a second at most), the text of its result; another output (a driver of its own): all of it
    std::string result;
    std::string plain;
    bool done = false;
    std::size_t chars = 0;
    std::int64_t tokens = 0;
    std::int64_t last = 0;
    std::string phase = "waiting for the model";
    std::string partial;
    std::string shown = phase;
    bool fresh = true;
    const int code = cluster::stream_fed(command.args, command.prompt, command.env, cluster::data_dir().string(), seconds, [&](const std::string& line) {
        const cluster::Json event = cluster::json_parse(line, nullptr, false);
        if (event.is_discarded() || !event.is_object()) {
            plain += line + "\n";
            return;
        }
        const std::string type = event.value("type", std::string());
        if (type == "stream_event" && event.contains("event") && event["event"].is_object()) {
            const cluster::Json& e = event["event"];
            const std::string kind = e.value("type", std::string());
            if (kind == "content_block_delta" && e.contains("delta") && e["delta"].is_object()) {
                chars += e["delta"].value("text", std::string()).size() + e["delta"].value("thinking", std::string()).size();
                tokens = std::max(tokens, static_cast<std::int64_t>(chars / 4));
            } else if (kind == "message_delta" && e.contains("usage") && e["usage"].is_object()) {
                tokens = std::max(tokens, e["usage"].value("output_tokens", std::int64_t{0}));
            }
        } else if (type == "result") {
            done = true;
            result = event.value("is_error", false) ? std::string() : event.value("result", std::string());
            if (ended != nullptr) *ended = event;
            if (event.contains("usage") && event["usage"].is_object()) tokens = event["usage"].value("output_tokens", tokens);
        }
        if (live) follow_(event, phase, partial, fresh);
        // a new phase told at once, the rest 4 times a second (a live text: 10)
        if (done || phase != shown || cluster::now_ms() - last >= (live ? 100 : 250)) {
            last = cluster::now_ms();
            shown = phase;
            if (live) live(tokens, phase, partial);
            else told(tokens);
        }
    }, abort);
    if (code != 0) return "";
    return cluster::trim(std::regex_replace(done ? result : plain, std::regex("\x1b\\[[0-9;?]*[A-Za-z]"), ""));
}

_cold static std::string written_(const OneShot& command, const std::filesystem::path& answer)
{
    // its answer: the last line (a warning may come before it)
    const std::string text = said_(command, answer, 90).value_or("");
    std::string last;
    for (const std::string& line: cluster::split(text, '\n'))
        if (!cluster::trim(line).empty()) last = cluster::trim(line);
    while (!last.empty() && (last.front() == '"' || last.front() == '\'' || last.front() == '*'))
        last.erase(0, 1);
    while (!last.empty() && (last.back() == '"' || last.back() == '\'' || last.back() == '*' || last.back() == '.'))
        last.pop_back();
    return cluster::one_line(last, 120);
}

/* descriptions */
_cold void cluster::Manager::describe(const std::string& id, const std::string& text)
{
    // given (the user, the global session): kept, never written again; empty: written again by xcluster
    // a live session (its id or name), else one of the trash (its id or name)
    std::string found = id;
    try {
        found = this->resolve(id);
    } catch (const utils::exception::IException&) {
        for (const cluster::SessionSpec& spec: this->trash())
            if (spec.id == id || spec.name == id) found = spec.id;
    }
    const std::string clean = cluster::one_line(cluster::trim(text), 160);
    if (!this->describe_(found, clean, true)) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + id);
    if (clean.empty()) this->describeAuto_(found);
}

_cold std::vector<cluster::Snapshot> cluster::Manager::shown(void) const
{
    // the order of the lists of the interfaces: each tree (its global, then its sessions depth first), the primary's first, then the
    // annexes, the neutral ones (a scratch folder) last; grouped by category ([ui] group_by_category, the palette): the siblings of a
    // tree and the annexes by category in alphabetical order, none last, the order of the sessions kept in a group
    std::vector<cluster::Snapshot> all = this->list(true);
    std::vector<std::size_t> order(all.size());
    std::iota(order.begin(), order.end(), static_cast<std::size_t>(0));
    if (this->ui("group_by_category", this->config().groupByCategory ? "true" : "false") == "true") {
        // nested: the path of each session in the taxonomy (its category, else its first tag, under its parents), alphabetical level by level
        const cluster::Taxonomy taxonomy = this->taxonomy();
        std::vector<std::vector<std::string>> paths;
        for (const cluster::Snapshot& s: all)
            paths.push_back(s.spec.global ? std::vector<std::string>() : taxonomy.group(s.spec));
        const std::function<int(const std::size_t)> rank = [&](const std::size_t i) {return all[i].spec.global ? 0 : paths[i].empty() ? 2 : 1;};
        std::stable_sort(order.begin(), order.end(), [&](const std::size_t a, const std::size_t b) {
            return rank(a) != rank(b) ? rank(a) < rank(b) : rank(a) == 1 && paths[a] < paths[b];
        });
    }
    const std::string scratch = (cluster::data_dir() / "scratch").string() + "/";
    std::vector<cluster::SessionSpec> specs;
    std::vector<std::string> ids;
    std::set<std::string> neutral;
    std::map<std::string, std::size_t> at;
    for (const std::size_t i: order) {
        specs.push_back(all[i].spec);
        ids.push_back(all[i].spec.id);
        at[all[i].spec.id] = i;
        if (cluster::kind_of(all[i].spec) == cluster::SessionKind::Annex && all[i].spec.cwd.starts_with(scratch)) neutral.insert(all[i].spec.id);
    }
    std::vector<cluster::Snapshot> sorted;
    for (const cluster::TreeRow& row: cluster::tree_rows(cluster::tree_forest(specs), ids, neutral))
        sorted.push_back(std::move(all[at[row.id]])); // moved: a session's entries never copied twice
    return sorted;
}

_cold void cluster::Manager::label(const std::string& id, const std::optional<std::string>& category, const std::optional<std::vector<std::string>>& tags,
    const std::vector<std::string>& add, const std::vector<std::string>& remove)
{
    // set by the global session or the user, kept with the session (the trash, a restore, /clear); no model involved
    std::string found = id;
    try {
        found = this->resolve(id);
    } catch (const utils::exception::IException&) {
        for (const cluster::SessionSpec& spec: this->trash())
            if (spec.id == id || spec.name == id) found = spec.id;
    }
    const std::function<void(std::string&, std::vector<std::string>&)> change = [&](std::string& newCategory, std::vector<std::string>& newTags) {
        if (category) newCategory = cluster::clean_label(*category);
        if (tags) newTags = cluster::clean_tags(*tags);
        for (const std::string& tag: cluster::clean_tags(add))
            if (std::find(newTags.begin(), newTags.end(), tag) == newTags.end()) newTags.push_back(tag);
        for (const std::string& tag: cluster::clean_tags(remove))
            std::erase(newTags, tag);
        newTags = cluster::clean_tags(newTags);
    };
    std::shared_ptr<cluster::Session> session;
    bool done = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (auto it = this->_sessions.find(found); it != this->_sessions.end()) {
            session = it->second;
        } else {
            for (cluster::SessionSpec& spec: this->_trash)
                if (spec.id == found) {
                    change(spec.category, spec.tags);
                    spec.labelsAuto = false;
                    done = true;
                }
        }
    }
    if (session) {
        const cluster::SessionSpec spec = session->snapshot().spec;
        std::string newCategory = spec.category;
        std::vector<std::string> newTags = spec.tags;
        change(newCategory, newTags);
        session->label(newCategory, newTags);
        done = true;
    }
    if (!done) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + id);
    this->save();
    ++this->_version;
}

_cold bool cluster::Manager::describe_(const std::string& id, const std::string& text, const bool given)
{
    // a live session or one of the trash; one written by xcluster never replaces one given
    std::shared_ptr<cluster::Session> session;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (auto it = this->_sessions.find(id); it != this->_sessions.end()) {
            session = it->second;
        } else {
            for (cluster::SessionSpec& spec: this->_trash) {
                if (spec.id != id) continue;
                found = true;
                if (!given && !spec.summaryAuto) break;
                spec.summary = text;
                spec.summaryAuto = !given || text.empty();
                spec.summaryTurns = spec.turns;
            }
        }
    }
    if (session) {
        session->describe(text, given);
        found = true;
    }
    if (!found) return false;
    this->save();
    ++this->_version;
    return true;
}

_cold void cluster::Manager::describeAuto_(const std::string& id)
{
    // written in a thread of its own, one at a time (a model process each): the title of Claude Code when it made one, else a few
    // words of a small model ([sessions] describe = "model"), else its first prompt
    if (this->config().describe == "off") return;
    std::lock_guard<std::mutex> lock(this->_describer->mutex);
    std::deque<std::string>& queue = this->_describer->queue;
    if (!this->_describer->alive || std::find(queue.begin(), queue.end(), id) != queue.end()) return;
    queue.push_back(id);
    if (this->_describer->running) return;
    this->_describer->running = true;
    cluster::guarded([this, describer = this->_describer]() {
        for (;;) {
            std::string id;
            std::string claudeId;
            std::string mode;
            OneShot command;                    // the model that writes it (none: its first prompt)
            Source source;
            {
                // what it needs read while xcluster runs (it quits: nothing more touched)
                std::lock_guard<std::mutex> hold(describer->mutex);
                if (!describer->alive || describer->queue.empty()) {
                    describer->running = false;
                    return;
                }
                id = describer->queue.front();
                describer->queue.pop_front();
                mode = this->config().describe;
                std::string backend;
                if (const std::optional<cluster::Snapshot> snap = this->snapshot(id)) {
                    claudeId = snap->spec.claudeId;
                    backend = snap->spec.backend;
                } else {
                    for (const cluster::SessionSpec& spec: this->trash())
                        if (spec.id == id) {
                            claudeId = spec.claudeId;
                            backend = spec.backend;
                        }
                }
                source = source_(id);
                // the provider set for it ([sessions] describe_model), else the one of the session
                if (mode == "model" && !source.first.empty())
                    try {
                        command = one_shot_(this->config(), this->_auth, model_spec_(this->_auth, this->config().describeModel, backend),
                            "Write a short description, 12 words at most, of what this conversation with a coding agent works on or holds, to find "
                            "it again in a list of sessions. Write it in the language of the user's messages. Answer with the description only: "
                            "no quotes, no final period.\n\n" + source.text, cluster::data_dir() / ("describe-" + id + ".txt"), this->config().describeModel.empty());
                    } catch (const utils::exception::IException&) {} // an unknown provider: its first prompt
            }
            if (source.first.empty()) continue; // nothing said yet
            std::string text = mode == "prompt" ? std::string() : ai_title_(claudeId);
            // its program installed, else its first prompt
            if (text.empty() && !command.args.empty() && cluster::has_command(command.args.front()))
                text = written_(command, cluster::data_dir() / ("describe-" + id + ".txt"));
            if (text.empty()) text = cluster::summary_of(source.first, 90);
            std::lock_guard<std::mutex> hold(describer->mutex);
            if (!describer->alive) {
                describer->running = false;
                return;
            }
            (void)this->describe_(id, text, false);
        }
    }).detach();
}

_cold void cluster::Manager::turnCounted_(const std::string& id, const bool failed)
{
    // a turn finished: counted; its description written after its 1st, 3rd, 9th, 27th... turn (it says more of it)
    std::shared_ptr<cluster::Session> session;
    try {
        session = this->get_(id);
    } catch (const utils::exception::IException&) {
        return;
    }
    const std::int64_t turns = session->countTurn();
    if (failed) return;
    const cluster::SessionSpec spec = session->spec();
    if (spec.summaryAuto && (spec.summary.empty() || turns >= std::max<std::int64_t>(3, spec.summaryTurns * 3))) this->describeAuto_(id);
}

_cold void cluster::Manager::describeMissing_(void)
{
    // the sessions without one (from before, the trash): written once, a few a start
    std::vector<std::string> ids;
    for (const cluster::Snapshot& snap: this->list(false))
        if (!snap.spec.global && snap.spec.summary.empty()) ids.push_back(snap.spec.id);
    for (const cluster::SessionSpec& spec: this->trash())
        if (spec.summary.empty()) ids.push_back(spec.id);
    for (std::size_t i = 0; i < ids.size() && i < 12; ++i)
        this->describeAuto_(ids[i]);
}

/* "Chat about this" */
_cold static std::string asker_(const cluster::Ask& ask, const cluster::Snapshot& snap)
{
    // who asks: core-q a question of xcluster itself on a session (a costly model or effort, a change of the work method, asked by the global
    // session and held by the user's settings); core-ask an agent through the ask tool of xcluster; else AskUserQuestion of the agent
    const std::string where = cluster::short_path(snap.spec.cwd) + " (session " + snap.spec.name + ")";
    if (ask.requestId.starts_with("core-q"))
        return "xcluster itself (not an agent) asks the user this question about the session working in " + where + ": the global session asked for a "
            "change the user's settings make ask first (a costly model or thinking effort: Settings > Model policy; or a change of the work method). "
            "Allow applies it (the conversation of the session goes on), Deny keeps things as they are and tells the global session. The question";
    return "An agent working in " + where + " asks the user these questions before going on";
}

_cold void cluster::Manager::chatAbout(const cluster::Ask& ask)
{
    if (ask.requestId.starts_with("showcase-")) { // the showcase: a fixed answer, nothing spent (the questions core-* of xcluster have a real chat)
        std::string label; // "fill" asked: its first question filled with its second option, like a model would (the permission asked first)
        if (!ask.questions.empty() && ask.questions[0].contains("options") && ask.questions[0]["options"].size() > 1)
            label = ask.questions[0]["options"][1].value("label", std::string());
        const std::string said = ask.chat.empty() ? std::string() : ask.chat.back().second;
        std::string lowered = said;
        std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
        const bool filling = !label.empty() && (lowered.find("fill") != std::string::npos || lowered.find("rempli") != std::string::npos);
        cluster::guarded([this, describer = this->_describer, requestId = ask.requestId, turn = ask.chatTurn, said, filling, label]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(1200));
            std::lock_guard<std::mutex> hold(describer->mutex);
            if (!describer->alive) return;
            if (filling) {
                this->asking().chatAnswer(requestId, turn, "Showcase: question 1 filled with \"" + label + "\" (a real chat chooses from what you ask). <fill>"
                    + cluster::Json({{"answers", cluster::Json::array({{{"question", 1}, {"pick", cluster::Json::array({label})}}})}, {"show", 1}}).dump() + "</fill>");
                ++this->_version;
                return;
            }
            this->asking().chatAnswer(requestId, turn, "This is the chat about the questions (showcase: answered by xcluster, not a model). With a real "
                "question, a small model answers here ([sessions] chat_model) - it sees the questions and the last messages of the session, the agent sees "
                "none of this chat. You wrote: \"" + cluster::one_line(said, 120) + "\". It scrolls when it grows (PgUp / PgDn, the wheel), Esc goes back to the options.");
            ++this->_version;
        }).detach();
        return;
    }
    // a small model asked once per message ([sessions] chat_model: empty the small one of the provider, haiku for Anthropic; session the model of
    // the session; else <provider>/<model>): the questions, the last messages of the session and the end of this chat as context, never the whole
    // conversation; the conversation of the agent never touched (no fork, no resume), a few tokens a message
    const std::optional<cluster::Snapshot> snap = this->snapshot(ask.session);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + ask.session);
    std::string context;
    std::size_t kept = 0;
    for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && kept < 8; ++it) {
        if ((it->kind != cluster::EntryKind::User && it->kind != cluster::EntryKind::Assistant) || it->origin == "warm") continue; // never a keep-warm wake-up
        context = std::string(it->kind == cluster::EntryKind::User ? "user: " : "agent: ") + cluster::one_line(it->text, 900) + "\n" + context;
        ++kept;
    }
    std::string chat; // its last 12 messages: the last one whole (8000 characters at most), the ones before cut; the lines of xcluster (/model...) left out
    std::size_t told = 0;
    for (auto it = ask.chat.rbegin(); it != ask.chat.rend() && told < 12; ++it) {
        if (it->first == "xcluster") continue;
        const std::string who = it->first == "user" ? "user: " : it->first == "told" ? "user, to the agent (Alt+R): " : it->first == "session" ? "the agent: " : "you: ";
        chat = who + (told == 0 ? cluster::head_utf8(it->second, 8000) : cluster::one_line(it->second, 1500)) + "\n" + chat;
        ++told;
    }
    const std::string prompt = asker_(ask, *snap) + ": " + cluster::ask_grouped(ask.questions).dump(-1, ' ', false, cluster::JSON_LENIENT) + "\n\nThe popup now:\n"
        + cluster::ask_state(ask) + "\nThe last messages of that session:\n" + context + "\nThe chat so far (answer the last message of the user):\n" + chat;
    const std::filesystem::path file = cluster::data_dir() / ("chat-" + ask.requestId + ".txt");
    const std::string chosen = ask.chatModel.empty() ? this->config().chatModel : ask.chatModel; // /model in the chat: this chat only
    OneShot command = one_shot_(this->config(), this->_auth, model_spec_(this->_auth, chosen, snap->spec.backend), prompt, file, chosen.empty(),
        CHAT_SYSTEM);
    if (command.args.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "its provider can't chat here");
    // claude: its events as they come, its tokens told in the popup (the thinking line of a session); the others: their answer at the end
    const bool streamed = std::find(command.args.begin(), command.args.end(), "--system-prompt") != command.args.end();
    if (streamed) command.args.insert(command.args.end(), {"--output-format", "stream-json", "--verbose", "--include-partial-messages"});
    cluster::guarded([this, describer = this->_describer, command, file, streamed, requestId = ask.requestId, turn = ask.chatTurn, abort = ask.chatAbort]() {
        const std::string text = streamed ? streamed_(command, [this, describer, &requestId, turn](const std::int64_t tokens) {
            std::lock_guard<std::mutex> hold(describer->mutex);
            if (describer->alive) this->asking().chatProgress(requestId, turn, tokens);
        }, nullptr, 120, abort.get()) : answer_(command, file, abort.get());
        std::lock_guard<std::mutex> hold(describer->mutex);
        if (!describer->alive) return; // xcluster quits
        this->asking().chatAnswer(requestId, turn, text.empty() ? "(no answer: the model failed, try again)" : text);
        ++this->_version;
    }).detach();
}

_cold std::string cluster::Manager::sessionAbout(const cluster::Ask& ask)
{
    // a whole session about the questions (Alt+S, the Session button): the model of the asking session and the room it needs (tables, code,
    // pictures, no length); the questions, the last messages of that session and the chat so far in its first prompt. Never a fork: the
    // conversation of the agent untouched, its context not copied; the question left waiting for the user's answer
    const std::optional<cluster::Snapshot> snap = this->snapshot(ask.session);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + ask.session);
    std::string context; // its last 16 messages, 3000 characters each at most
    std::size_t kept = 0;
    for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && kept < 16; ++it) {
        if ((it->kind != cluster::EntryKind::User && it->kind != cluster::EntryKind::Assistant) || it->origin == "warm") continue; // never a keep-warm wake-up
        context = std::string(it->kind == cluster::EntryKind::User ? "user: " : "agent: ") + cluster::head_utf8(cluster::trim(it->text), 3000) + "\n\n" + context;
        ++kept;
    }
    std::string chat; // the chat about the questions so far (Alt+C), 4000 characters a message at most
    for (const auto &[role, said]: ask.chat)
        if (role != "xcluster") // its own commands (/model...) left out
            chat += (role == "user" ? "user: " : role == "told" ? "user, to the agent: " : role == "session" ? "the agent: " : "small model: ") + cluster::head_utf8(said, 4000) + "\n";
    const std::string prompt = "I opened this session to talk about questions another session asks me, before I answer them there. You are not "
        "its agent: never answer its questions yourself (I answer them in its popup), and change no file (read the code when it helps). Help me "
        "choose: explain each option, its consequences and costs, compare them, say what you would pick and why, and answer my other questions. "
        "Take the room it needs: markdown tables, code blocks, diagrams and pictures (a file path as ![title](/absolute/path.png) on its own line) "
        "are all shown.\n\n" + asker_(ask, *snap) + (cluster::ask_categories(ask.questions).empty() ? "" : " (sorted in categories: the user answers them "
        "in the order they like from a menu of them)") + ":\n" + cluster::ask_grouped(ask.questions).dump(2, ' ', false, cluster::JSON_LENIENT) + "\n\nWhere the user "
        "is in its popup:\n" + cluster::ask_state(ask) + "\nThe last messages of that session:\n" + context + (chat.empty() ? std::string() : "The chat about these questions so far (with a small model):\n" + chat + "\n")
        + cluster::ASK_CRITICAL + " Start with the options side by side and what you would pick, briefly; then wait for my questions.";
    cluster::SpawnRequest request;
    request.cwd = snap->spec.cwd;
    request.name = snap->spec.name + "-question";
    request.backend = snap->spec.backend;
    request.effort = snap->spec.effort;
    request.prompt = prompt;
    request.note = "a session about the questions of " + snap->spec.name + " (Alt+S): they still wait for your answer in its popup (" + this->config().keys.at("question")
        + ", the chip in the bar)";
    return this->spawn(request);
}

_cold std::string cluster::Manager::oneShotText(const std::string& model, const std::string& prompt)
{
    // the translated view, a prompt in English: one question to the model named ([language] model), nothing kept
    const std::string backend = model_spec_(this->_auth, model, this->config().backend);
    const std::filesystem::path answer = cluster::data_dir() / ("oneshot-" + std::to_string(cluster::now_ms()) + ".txt");
    const OneShot command = one_shot_(this->config(), this->_auth, backend, prompt, answer, false);
    return command.args.empty() ? std::string() : answer_(command, answer);
}

_cold std::string cluster::Manager::summarize(const std::string& asker, const std::string& text, const std::string& focus, const int words)
{
    // a small model (its own process, no tool, nothing kept) reads the text so that the asker's context gets its gist only
    if (cluster::trim(text).empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "nothing to summarize");
    const std::optional<cluster::Snapshot> snap = this->snapshot(asker.empty() ? std::string(GLOBAL_ID) : asker);
    const std::string backend = snap ? snap->spec.backend : this->config().backend;
    const std::string prompt = "Summarize the text below in at most " + std::to_string(std::clamp(words, 30, 2000)) + " words, in the language of the text. "
        "Keep what someone acting on it needs: facts, decisions, names, numbers, paths, commands, errors, what is left to do. No preamble, no "
        "comment on the text itself." + (cluster::trim(focus).empty() ? std::string() : " Focus on: " + cluster::trim(focus) + ".") + "\n\n<text>\n" + text + "\n</text>";
    const std::filesystem::path file = cluster::data_dir() / ("summary-" + std::to_string(cluster::now_ms()) + ".txt");
    const OneShot command = one_shot_(this->config(), this->_auth, backend, prompt, file, true);
    if (command.args.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "its provider can't summarize here");
    const std::string answer = answer_(command, file);
    if (answer.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the small model gave no summary (try again, or read less: query, count)");
    return answer;
}

/* helper chat */
static const std::string HELPER_SYSTEM = "You are the helper of xcluster, a program that runs many agent sessions (Claude Code and others) for one "
    "user. The user talks to you beside those sessions: no session ever sees this chat. Help them with their question or idea: be critical, "
    "question their choices, point out mistakes, risks and better options, say when you would do otherwise; never agree just to agree. You are "
    "READ ONLY: you cannot send, spawn, close or edit anything, run a command, change a setting or use git, and you have no tool to ask a "
    "question (ask it in your answer). The state of xcluster below is a summary: read what the question needs with your tools (mcp__xcluster__*: "
    "sessions, transcripts, search, settings, tasks, schedules, usage, models policy, skills, docs; Read, Grep, Glob: files), nothing more. "
    "Answer in the language of the question, short, in Markdown.";

_cold static std::string helper_state_(const cluster::Manager& manager, const std::string& focus)
{
    // the cluster in a few lines per session: the details are read by its tools
    const cluster::Config& config = manager.config();
    std::string out = "xcluster " CLUSTER_VERSION "; work method: " + config.workMethod + "; orchestration: " + config.orchestration + "\nSessions:\n";
    for (const cluster::Snapshot& s: manager.listLight(true)) {
        std::string line = "- " + s.spec.id + " " + s.spec.name + (s.spec.global ? " (global)" : s.spec.kind.empty() ? "" : " (" + s.spec.kind + ")")
            + " | " + cluster::state_name(s.state) + " | " + s.spec.backend + (s.spec.effort.empty() ? "" : " " + s.spec.effort) + " | " + s.spec.mode
            + " | " + cluster::short_path(s.spec.cwd);
        if (!s.spec.category.empty()) line += " | category " + s.spec.category;
        if (!s.spec.tags.empty()) line += " | tags " + cluster::join_labels(s.spec.tags);
        if (!s.spec.summary.empty()) line += " | " + cluster::one_line(s.spec.summary, 200);
        if (s.spec.id == focus) line += "  <- the one the user looks at";
        out += line + "\n";
    }
    std::string servers;
    const cluster::Json others = cluster::mcp_servers(config.mcpServers); // named: items() of a temporary reads freed memory
    for (const auto &[name, spec]: others.items())
        servers += (servers.empty() ? "" : ", ") + name;
    if (!servers.empty()) out += "MCP servers of the global session: xcluster, " + servers + "\n";
    out += "Files: settings " + (cluster::config_dir() / "config.toml").string() + ", data " + cluster::data_dir().string() + "\n";
    return out;
}

_cold void cluster::Manager::helperRun(const std::uint64_t turn, const std::vector<cluster::HelperMessage>& told, const std::string& chosen,
    const std::string& focus, const std::shared_ptr<cluster::Abort>& abort)
{
    // one process a question, like the chat about a question (Alt+C), with read tools: claude's Read / Grep / Glob and the MCP of xcluster
    // started as the helper (read tools only, checked by the core too); another driver: the summary only
    std::string chat;
    std::size_t kept = 0;
    for (auto it = told.rbegin(); it != told.rend() && kept < cluster::HELPER_TOLD; ++it) {
        if (it->role == "xcluster") continue;
        chat = (it->role == "user" ? "user: " : "you: ") + (kept == 0 ? cluster::head_utf8(it->text, 20000) : cluster::head_utf8(it->text, 4000)) + "\n" + chat;
        ++kept;
    }
    const std::string prompt = "The state of xcluster now:\n" + helper_state_(*this, focus) + "\nThe conversation (answer the last message of the user):\n" + chat;
    const std::optional<cluster::Snapshot> snap = this->snapshot(focus);
    const std::string session = snap ? snap->spec.backend : this->config().backend;
    const std::string setting = !chosen.empty() ? chosen : !this->config().helperModel.empty() ? this->config().helperModel : this->config().chatModel;
    const std::filesystem::path file = cluster::data_dir() / "helper-answer.txt";
    OneShot command = one_shot_(this->config(), this->_auth, model_spec_(this->_auth, setting, session), prompt, file, setting.empty(), HELPER_SYSTEM);
    if (command.args.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "its provider can't chat here");
    const auto system = std::find(command.args.begin(), command.args.end(), "--system-prompt");
    const bool streamed = system != command.args.end();
    if (streamed) {
        const std::filesystem::path mcp = cluster::data_dir() / "helper-mcp.json";
        cluster::write_json(mcp, {{"mcpServers", {{"xcluster", {{"type", "stdio"}, {"command", cluster::mcp_exe().string()}, {"args", {"mcp"}},
            {"env", {{"XCLUSTER_SOCKET", cluster::socket_path().string()}, {"XCLUSTER_HELPER", "1"}, {"XCLUSTER_SESSION", ""}}}}}}}});
        const auto tools = std::find(command.args.begin(), command.args.end(), "--tools");
        if (tools != command.args.end() && tools + 1 != command.args.end()) *(tools + 1) = "Read,Grep,Glob";
        command.args.insert(command.args.end(), {"--mcp-config", mcp.string(), "--allowedTools", "Read,Grep,Glob,mcp__xcluster",
            "--disallowedTools", "Read(//**/credentials.json)", "--output-format", "stream-json", "--verbose", "--include-partial-messages"});
    }
    cluster::guarded([this, describer = this->_describer, command, file, streamed, turn, abort]() {
        cluster::Json ended;
        std::string text;
        std::string why;
        cluster::Usage usage;
        double usd = 0.0;
        try {
            const Live_ live = [this, describer, turn](const std::int64_t tokens, const std::string& phase, const std::string& partial) {
                std::lock_guard<std::mutex> hold(describer->mutex);
                if (describer->alive) this->helper().progress(turn, tokens, phase, partial);
            };
            text = streamed ? streamed_(command, {}, &ended, 600, abort.get(), live) : answer_(command, file, abort.get());
            if (ended.is_object()) {
                // an error it gave (a plan limit, no network, a login): told in the window, in its words
                if (text.empty() && ended.value("is_error", false)) why = cluster::one_line(cluster::json_field(ended, "result", cluster::Json("")).get<std::string>(), 300);
                const cluster::Json u = cluster::json_field(ended, "usage", cluster::Json::object());
                usage.input = u.value("input_tokens", std::int64_t{0});
                usage.output = u.value("output_tokens", std::int64_t{0});
                usage.cacheRead = u.value("cache_read_input_tokens", std::int64_t{0});
                usage.cacheCreation = u.value("cache_creation_input_tokens", std::int64_t{0});
                usd = ended.value("total_cost_usd", 0.0);
            }
        } catch (const std::exception& e) {
            why = cluster::one_line(e.what(), 300); // never an endless "thinking"
        }
        std::lock_guard<std::mutex> hold(describer->mutex);
        if (!describer->alive) return; // xcluster quits
        if (text.empty()) text = "(no answer: " + (why.empty() ? std::string("the model failed - network, login or plan limit; try again") : why) + ")";
        this->helper().answer(turn, text, usage, usd);
        ++this->_version;
    }).detach();
}

/* improve the prompt */
static const std::string IMPROVE_SYSTEM = "You rewrite a prompt a user is about to send to a coding agent; you never answer it nor do what it asks. "
    "Same meaning, mistakes fixed, in the language of the prompt; the goal, the details already given and the expected result made explicit, "
    "as short as that allows. Never invent a requirement, a fact or a choice. A mark like ⟦1⟧ stands for a part you cannot see nor change (code, "
    "a file, a picture, a pasted text, a mention): every mark kept exactly once, where it fits. Answer with the rewritten prompt only: no "
    "preamble, no quotes, no remark.";
static const std::string IMPROVE_ASK = " Only when a real doubt changes what is asked, answer instead with one block <ask>{\"questions\": "
    "[{\"question\": \"...\", \"header\": \"short\", \"options\": [{\"label\": \"...\"}, {\"label\": \"...\"}]}]}</ask>: 3 questions at most, "
    "2 to 4 options each, in the language of the prompt.";

_cold void cluster::Manager::improveRun(const std::string& id, const cluster::Masked& masked, const std::string& session, const bool translate,
    const cluster::Json& answers, const bool mayAsk)
{
    // like the helper chat: one process, its model ([helper] model), no tool; it reads the prompt and the end of the conversation only
    const std::optional<cluster::Snapshot> snap = this->snapshot(session);
    const std::string target = snap ? session : this->snapshot(GLOBAL_ID) ? std::string(GLOBAL_ID) : std::string();
    const bool ask = mayAsk && !target.empty();
    std::string prompt;
    if (snap)
        if (const std::string context = source_(session).text; !context.empty()) prompt += "End of the conversation (context only, never rewritten):\n" + context + "\n\n";
    if (translate) prompt += "Write the rewritten prompt in English.\n";
    if (answers.is_object() && !answers.empty()) prompt += "The user answered your questions: " + answers.dump() + "\n";
    prompt += "The prompt to rewrite, between the lines:\n<<<PROMPT\n" + masked.text + "\nPROMPT>>>";
    const std::string setting = !this->config().helperModel.empty() ? this->config().helperModel : this->config().chatModel;
    const std::filesystem::path file = cluster::data_dir() / ("improve-" + id + ".txt");
    OneShot command = one_shot_(this->config(), this->_auth, model_spec_(this->_auth, setting, snap ? snap->spec.backend : this->config().backend), prompt, file,
        setting.empty(), ask ? IMPROVE_SYSTEM + IMPROVE_ASK : IMPROVE_SYSTEM);
    if (command.args.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "its provider can't answer here");
    const bool streamed = std::find(command.args.begin(), command.args.end(), "--system-prompt") != command.args.end();
    if (streamed) command.args.insert(command.args.end(), {"--output-format", "stream-json", "--verbose"});
    cluster::guarded([this, describer = this->_describer, command, file, streamed, id, masked, session, translate, target, ask]() {
        cluster::Json ended;
        const std::string text = streamed ? streamed_(command, [](const std::int64_t) {}, &ended, 180) : answer_(command, file);
        std::string cost;
        if (ended.is_object()) {
            const cluster::Json u = ended.value("usage", cluster::Json::object());
            cluster::Usage usage;
            usage.input = u.value("input_tokens", std::int64_t{0});
            usage.output = u.value("output_tokens", std::int64_t{0});
            usage.cacheRead = u.value("cache_read_input_tokens", std::int64_t{0});
            usage.cacheCreation = u.value("cache_creation_input_tokens", std::int64_t{0});
            if (usage.total() > 0) cost = this->costLabel(usage);
            if (const double usd = ended.value("total_cost_usd", 0.0); usd > 0.0) cost += (cost.empty() ? "" : " · ") + cluster::human_cost(usd);
        }
        std::lock_guard<std::mutex> hold(describer->mutex);
        if (!describer->alive) return; // xcluster quits
        const std::optional<cluster::Json> questions = ask ? cluster::improve_questions(text) : std::nullopt;
        if (text.empty()) {
            this->improver().fail(id, "no answer: the model failed, try again");
        } else if (questions) {
            this->improver().asking(id);
            this->askForm(target, "Improve the prompt: a doubt", *questions, [this, id, masked, session, translate](const cluster::Json& given) {
                this->improver().working(id);
                try {
                    this->improveRun(id, masked, session, translate, given.is_null() ? cluster::Json::object() : given, false);
                } catch (const utils::exception::IException& e) {
                    this->improver().fail(id, e.info());
                }
            }, {"notes"}); // its doubts: notes go with the answers, no other control
        } else if (const std::optional<std::string> rewrite = cluster::improve_unmask(text, masked)) {
            this->improver().done(id, *rewrite, cost);
        } else {
            this->improver().fail(id, "the model changed a part kept as it is (code, a mention, a file): nothing replaced, try again");
        }
        ++this->_version;
    }).detach();
}
