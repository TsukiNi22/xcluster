/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Data.cpp

File Description:
##  The background work of a session as data: each item of its kind, the agents as their tree, the order of what matters
\**************************************************************/

#include "cluster/ui/Background.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Field.hpp"
#include <algorithm>
#include <regex>

//----------------------------------------------------------------//
/* DEFINE */

constexpr int RANK_ATTENTION = 0;   // failed, waiting for the user
constexpr int RANK_RUNNING = 1;
constexpr int RANK_OVER = 2;        // done, stopped: folded

//----------------------------------------------------------------//
/* FUNCTION */

// 8s, 2m 14s, 1h 05m
_cold static std::string span_(const std::int64_t seconds)
{
    const std::int64_t s = std::max<std::int64_t>(0, seconds);
    if (s < 60) return std::to_string(s) + "s";
    const std::int64_t rest = s < 3600 ? s % 60 : s % 3600 / 60;
    return std::to_string(s < 3600 ? s / 60 : s / 3600) + (s < 3600 ? "m " : "h ") + (rest < 10 ? "0" : "") + std::to_string(rest) + (s < 3600 ? "s" : "m");
}

_cold static std::string joined_(const std::vector<std::string>& parts)
{
    std::string out;
    for (const std::string& part: parts)
        if (!part.empty()) out += (out.empty() ? "" : " · ") + part;
    return out;
}

_cold static std::string last_line_(const std::string& text)
{
    const std::string shown = cluster::trim(cluster::clean_utf8(text));
    const std::size_t at = shown.rfind('\n');
    return cluster::one_line(at == std::string::npos ? shown : shown.substr(at + 1), 300);
}

// the state as shown: its mark, its word, its colour and its place
_cold static void state_(cluster::Json& item, const std::string& state)
{
    cluster::VisionMark m = cluster::vision_mark(state);
    int rank = RANK_RUNNING;
    if (state == "waiting") m.word = "waiting for permission", rank = RANK_ATTENTION;
    else if (state == "error") m = {"x", "failed", cluster::VisionTone::Error}, rank = RANK_ATTENTION;
    else if (state == "working") m.word = "running";
    else if (state == "stopping") m = {"■", "stopping…", cluster::VisionTone::Warn};
    else if (state == "stopped") m = {"■", "stopped", cluster::VisionTone::Warn}, rank = RANK_OVER;
    else if (state == "queued") m = {"…", "queued", cluster::VisionTone::Muted};
    else if (state == "paused") m = {"‖", "paused", cluster::VisionTone::Muted};
    else if (state == "scheduled") m = {"◴", "scheduled", cluster::VisionTone::Muted};
    else if (state == "done") rank = RANK_OVER;
    item["state"] = state;
    item["mark"] = m.mark;
    item["word"] = m.word;
    item["tone"] = cluster::tone_name(m.tone);
    item["rank"] = rank;
}

_cold static std::string task_state_(const cluster::SubAgent& a)
{
    if (a.status == "running") return a.stopping ? "stopping" : "working";
    return a.status == "failed" ? "error" : a.status == "done" ? "done" : "stopped";
}

_cold static cluster::Json task_(const cluster::Snapshot& s, const cluster::SubAgent& a, const std::int64_t now_ms, const cluster::BackgroundTail& tail)
{
    const bool shell = a.kind == "shell";
    const bool running = a.status == "running";
    const std::string id = a.taskId.empty() ? a.toolUseId : a.taskId;
    cluster::Json item = {{"key", "a:" + id}, {"id", id}, {"kind", !a.group.empty() ? a.group : a.kind}, {"title", a.description.empty() ? a.type : a.description},
        {"depth", 0}, {"parent", a.parent}, {"started", a.started}, {"stop", running && !a.stopping && !a.taskId.empty() ? "agent" : ""}};
    state_(item, task_state_(a));
    std::string permission;
    for (const cluster::Permission& p: s.permissions)
        if (running && !p.hidden && !p.agent.empty() && (p.agent == a.taskId || p.agent == a.toolUseId)) permission = p.tool + " · " + cluster::one_line(p.description, 300);
    if (!permission.empty()) state_(item, "waiting");
    if (a.started > 0) item["time"] = span_(((a.ended > 0 ? a.ended : now_ms) - a.started) / 1000);

    const std::string run = a.background ? "background" : "foreground";
    const std::string danger = a.label.empty() ? std::string() : a.label == "dangerous" ? "⚠ dangerous" : "safe"; // an update stops a young safe one, waits for the rest
    item["meta"] = shell ? joined_({run, danger}) : joined_({a.type, run, a.model, a.effort.empty() ? std::string() : "think " + a.effort, danger});
    item["stats"] = joined_({a.tokens > 0 ? cluster::human_tokens(a.tokens) + " tok" : std::string(),
        a.toolUses > 0 ? std::to_string(a.toolUses) + (a.toolUses > 1 ? " tools" : " tool") : std::string()});

    if (shell) {
        item["command"] = a.prompt;
        const std::string said = a.error + "\n" + a.summary;
        std::smatch code;
        if (!running && std::regex_search(said, code, std::regex(R"(exit code:? (\d+))"))) item["exit"] = "exit " + code[1].str();
        item["last"] = last_line_(running && !a.outputFile.empty() && tail ? tail(a.outputFile) : a.summary);
    } else if (running) {
        const auto call = std::find_if(a.entries.rbegin(), a.entries.rend(), [](const cluster::Entry& e) {return e.kind == cluster::EntryKind::Tool;});
        if (call == a.entries.rend()) item["action"] = a.lastTool;
        else item["action"] = cluster::one_line(call->text.starts_with(call->tool) ? call->text : call->tool + " · " + call->text, 300);
    } else {
        item["result"] = cluster::one_line(a.summary, 300);
    }
    const std::string why = !permission.empty() ? permission : !a.error.empty() ? a.error : a.status == "failed" ? a.summary : std::string();
    item["reason"] = cluster::one_line(why, 300);
    if (!why.empty()) item.erase("result");
    return item;
}

// the agents as their tree: a parent over its own, each level ordered; a whole tree over: folded
_cold static void tree_(const std::vector<cluster::Json>& agents, cluster::Json& items, cluster::Json& folded)
{
    const std::size_t count = agents.size();
    std::vector<std::vector<std::size_t>> children(count);
    std::vector<std::size_t> roots;
    for (std::size_t i = 0; i < count; ++i) {
        const std::string parent = agents[i].value("parent", std::string());
        std::size_t above = count;
        for (std::size_t j = 0; j < i && !parent.empty(); ++j) // a parent started before: never a loop
            if (agents[j].value("id", std::string()) == parent || agents[j].value("call", std::string()) == parent) above = j;
        if (above < count) children[above].push_back(i);
        else roots.push_back(i);
    }
    std::vector<int> rank(count, RANK_OVER);
    for (std::size_t i = count; i-- > 0;) { // the children come after their parent
        rank[i] = agents[i].value("rank", RANK_OVER);
        for (const std::size_t child: children[i])
            rank[i] = std::min(rank[i], rank[child]);
    }
    const std::function<void(std::vector<std::size_t>&)> order = [&](std::vector<std::size_t>& list) {
        std::stable_sort(list.begin(), list.end(), [&](const std::size_t a, const std::size_t b) {
            return rank[a] != rank[b] ? rank[a] < rank[b] : agents[a].value("started", std::int64_t{0}) > agents[b].value("started", std::int64_t{0});
        });
    };
    const std::function<void(const std::size_t, const int, cluster::Json&)> add = [&](const std::size_t i, const int depth, cluster::Json& into) {
        cluster::Json item = agents[i];
        item["depth"] = depth;
        into.push_back(std::move(item));
        order(children[i]);
        for (const std::size_t child: children[i])
            add(child, depth + 1, into);
    };
    order(roots);
    for (const std::size_t root: roots)
        add(root, 0, rank[root] == RANK_OVER ? folded : items);
}

// the lines of one kind in their order, the ones over folded
_cold static void sorted_(std::vector<cluster::Json> list, cluster::Json& items, cluster::Json& folded)
{
    std::stable_sort(list.begin(), list.end(), [](const cluster::Json& a, const cluster::Json& b) {
        const int left = a.value("rank", RANK_OVER);
        const int right = b.value("rank", RANK_OVER);
        return left != right ? left < right : a.value("started", std::int64_t{0}) > b.value("started", std::int64_t{0});
    });
    for (cluster::Json& item: list)
        (item.value("rank", RANK_OVER) == RANK_OVER ? folded : items).push_back(std::move(item));
}

_cold static cluster::Json wakeup_(const cluster::Schedule& w, const std::int64_t now_ms)
{
    cluster::Json item = {{"key", "s:" + w.id}, {"id", w.id}, {"kind", "wakeup"}, {"title", w.text.empty() ? w.action : w.text}, {"depth", 0}, {"stop", "schedule"},
        {"started", -w.at}}; // the next one first
    state_(item, w.status == "paused" ? "paused" : "scheduled");
    const std::string left = w.status == "paused" ? std::string() : cluster::left_time(w.at);
    item["meta"] = joined_({"wake-up", w.action, !w.cron.empty() ? "cron " + w.cron : w.every > 0 ? "every " + span_(w.every * 60) : std::string(),
        !w.reset.empty() ? "at each " + w.reset + " reset" : std::string(), w.id});
    if (!left.empty() && w.at * 1000 > now_ms) item["time"] = "in " + left;
    item["command"] = w.text;
    item["last"] = w.note;
    return item;
}

_cold static cluster::Json job_(const cluster::Json& j, const std::int64_t now)
{
    const std::string id = j.value("id", std::string());
    const std::string state = j.value("state", std::string());
    const std::int64_t started = j.value("started", std::int64_t{0});
    const std::int64_t ended = j.value("ended", std::int64_t{0});
    cluster::Json item = {{"key", "j:" + id}, {"id", id}, {"kind", "job"}, {"title", j.value("name", std::string())}, {"depth", 0}, {"started", started * 1000},
        {"stop", state == "running" || state == "queued" || state == "stopped" ? "job" : ""}};
    state_(item, state == "running" ? "working" : state == "queued" ? "queued" : state == "stopped" ? "paused" : state == "done" ? "done" : state == "failed" ? "error" : "stopped");
    if (state == "stopped") item["word"] = "stopped";
    const int position = j.value("position", 0);
    item["meta"] = joined_({id, j.value("class", std::string()), state == "queued" && position > 0 ? "position " + std::to_string(position) : std::string(),
        j.value("waiting_for", std::string())});
    if (started > 0) item["time"] = span_((ended > 0 ? ended : now) - started);
    item["command"] = j.value("command", std::string());
    if (state == "failed") item["exit"] = "exit " + std::to_string(j.value("code", 0));
    item["reason"] = state == "failed" || state == "killed" ? cluster::one_line(j.value("reason", std::string()), 300) : std::string();
    item["last"] = cluster::one_line(j.value("message", std::string()), 300);
    return item;
}

// how many in each state, as said over a section
_cold static cluster::Json tally_(const cluster::Json& counts)
{
    const struct {const char* key; const char* word; cluster::VisionTone tone;} said[] = {{"waiting", "waiting for you", cluster::VisionTone::Warn},
        {"failed", "failed", cluster::VisionTone::Error}, {"running", "running", cluster::VisionTone::Ok}, {"queued", "waiting their turn", cluster::VisionTone::Muted},
        {"scheduled", "scheduled", cluster::VisionTone::Muted}, {"paused", "paused", cluster::VisionTone::Muted}, {"done", "done", cluster::VisionTone::Muted}};
    cluster::Json out = cluster::Json::array();
    for (const auto &[key, word, tone]: said)
        if (const int n = counts.value(key, 0); n > 0) out.push_back({{"text", std::to_string(n) + " " + word}, {"tone", cluster::tone_name(tone)}});
    return out;
}

_cold static void section_(cluster::Json& sections, const char* id, const char* title, const char* icon, cluster::Json items, cluster::Json folded)
{
    if (items.empty() && folded.empty()) return;
    cluster::Json counts = {{"running", 0}, {"waiting", 0}, {"failed", 0}, {"queued", 0}, {"scheduled", 0}, {"paused", 0}, {"done", folded.size()}};
    for (const cluster::Json& item: items) {
        const std::string state = item.value("state", std::string());
        const std::string kind = state == "working" || state == "stopping" ? "running" : state == "waiting" ? "waiting" : state == "error" ? "failed"
            : state == "done" || state == "stopped" ? "done" : state; // queued, scheduled, paused
        counts[kind] = counts[kind].get<int>() + 1;
    }
    const cluster::Json tally = tally_(counts);
    sections.push_back({{"id", id}, {"title", title}, {"icon", icon}, {"counts", counts}, {"tally", tally}, {"items", std::move(items)}, {"folded", std::move(folded)}});
}

_cold std::string cluster::background_tail(const std::string& path) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::read_end(path, 4000);
}

_cold cluster::Json cluster::background_collect(const cluster::Snapshot& s, const cluster::Json& jobs, const std::vector<cluster::Schedule>& schedules,
    const std::int64_t now_ms, const cluster::BackgroundTail& tail)
{
    std::vector<cluster::Json> agents, shells, watch;
    for (const cluster::SubAgent& a: s.agents) {
        cluster::Json item = task_(s, a, now_ms, tail);
        item["call"] = a.toolUseId;
        (a.group == "monitor" ? watch : a.kind == "shell" ? shells : agents).push_back(std::move(item));
    }
    for (const cluster::Schedule& w: schedules)
        if (w.session == s.spec.id && (w.status == "waiting" || w.status == "paused")) watch.push_back(wakeup_(w, now_ms));
    std::vector<cluster::Json> heavy;
    for (const cluster::Json& j: cluster::json_clean(cluster::json_field(jobs, "jobs", cluster::Json::array()))) {
        const std::string owner = j.value("session", std::string());
        if (!owner.empty() && (owner == s.spec.id || owner == s.spec.name)) heavy.push_back(job_(j, now_ms / 1000));
    }

    cluster::Json sections = cluster::Json::array();
    cluster::Json items = cluster::Json::array(), folded = cluster::Json::array();
    tree_(agents, items, folded);
    section_(sections, "agents", "Agents", "⧉", std::move(items), std::move(folded));
    const struct {const char* id; const char* title; const char* icon; std::vector<cluster::Json>& list;} lines[] = {
        {"shells", "Shells", "$", shells}, {"watch", "Monitors + wake-ups", "◷", watch}, {"jobs", "Heavy jobs", "▤", heavy}};
    for (const auto &[id, title, icon, list]: lines) {
        cluster::Json open = cluster::Json::array(), over = cluster::Json::array();
        sorted_(std::move(list), open, over);
        section_(sections, id, title, icon, std::move(open), std::move(over));
    }
    return {{"session", s.spec.id}, {"owner", s.spec.global ? std::string("the global session") : s.spec.name}, {"sections", sections}};
}

_cold cluster::Json cluster::background_rows(const cluster::Json& data, const std::vector<std::string>& open)
{
    cluster::Json rows = cluster::Json::array();
    for (const cluster::Json& section: cluster::json_field(data, "sections", cluster::Json::array())) {
        const std::string id = section.value("id", std::string());
        const std::function<void(const cluster::Json&)> add = [&rows, &id](const cluster::Json& list) {
            for (cluster::Json row: list) {
                row["section"] = id;
                rows.push_back(std::move(row));
            }
        };
        add(cluster::json_field(section, "items", cluster::Json::array()));
        const cluster::Json folded = cluster::json_field(section, "folded", cluster::Json::array());
        if (folded.empty()) continue;
        const bool shown = std::find(open.begin(), open.end(), id) != open.end();
        rows.push_back({{"key", "f:" + id}, {"section", id}, {"fold", id}, {"count", folded.size()}, {"open", shown}});
        if (shown) add(folded);
    }
    return rows;
}

_cold std::string cluster::background_badge(const cluster::Snapshot& s, const cluster::Json& jobs, const bool words)
{
    struct Count {const char* icon; const char* word; int total; int running;};
    Count counts[] = {{"⧉", "agent", 0, 0}, {"$", "shell", 0, 0}, {"◷", "monitor", 0, 0}, {"▤", "job", 0, 0}};
    for (const cluster::SubAgent& a: s.agents) {
        Count& count = counts[a.group == "monitor" ? 2 : a.kind == "shell" ? 1 : 0];
        ++count.total;
        count.running += a.status == "running" ? 1 : 0;
    }
    for (const cluster::Json& j: cluster::json_clean(cluster::json_field(jobs, "jobs", cluster::Json::array()))) {
        const std::string state = j.value("state", std::string());
        const std::string owner = j.value("session", std::string());
        if ((owner != s.spec.id && owner != s.spec.name) || owner.empty() || (state != "running" && state != "queued")) continue;
        ++counts[3].total; // the live ones only: the orchestrator keeps the old ones
        counts[3].running += state == "running" ? 1 : 0;
    }
    std::string out;
    for (const Count& count: counts) {
        if ((words ? count.total : count.running) == 0) continue;
        if (!words) {
            out += (out.empty() ? "" : " ") + std::string(count.icon) + std::to_string(count.running);
            continue;
        }
        out += (out.empty() ? "" : " · ") + std::string(count.icon) + " " + std::to_string(count.total) + " " + count.word + (count.total > 1 ? "s" : "");
        if (count.running > 0) out += " (" + std::to_string(count.running) + " running)";
    }
    return out;
}
