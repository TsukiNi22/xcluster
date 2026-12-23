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
##  The data of the vision view: the projects of the sessions, grouped by what needs the user, their gists and translations
\**************************************************************/

#include "cluster/voice/Translate.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Vision.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <set>
#include <map>

//----------------------------------------------------------------//
/* DEFINE */

constexpr int VISION_GISTS_DAY = 30;         // the small model asked that many times a day at most
constexpr int VISION_GIST_VERSION = 2;       // the shape of what a gist says: an older one is not shown
constexpr std::size_t VISION_FILES = 20;     // the last files of a project kept

//----------------------------------------------------------------//
/* FUNCTION */

_cold static std::string root_of_(const std::string& cwd)
{
    // a project: the git repository holding the folder, else the folder itself
    std::error_code error;
    std::filesystem::path path = cluster::expand_home(cwd);
    for (std::filesystem::path at = path; !at.empty(); at = at.parent_path()) {
        if (std::filesystem::exists(at / ".git", error)) return at.string();
        if (at == at.parent_path()) break;
    }
    return path.string();
}

_cold static std::string last_image_(const std::string& root, const std::int64_t since)
{
    // the picture last made in the project (a png, jpg, webp, gif or svg modified after its first session), 3 folders deep at most, the build
    // outputs, dependencies and hidden folders left out; 4000 entries looked at at most (a big tree costs little)
    static const std::set<std::string> kinds = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".svg"};
    static const std::set<std::string> skipped = {"build", "node_modules", "_deps", "target", "dist", "out", "venv", "__pycache__"};
    std::error_code error;
    std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error);
    std::string best;
    std::filesystem::file_time_type bestAt{};
    long seen = 0;
    for (; !error && it != std::filesystem::recursive_directory_iterator() && ++seen < 4000; it.increment(error)) {
        const std::string name = it->path().filename().string();
        if (it->is_directory(error)) {
            if (name.starts_with(".") || skipped.contains(name) || it.depth() >= 2) it.disable_recursion_pending();
            continue;
        }
        const std::string ext = cluster::lower(it->path().extension().string());
        if (!kinds.contains(ext)) continue;
        const std::filesystem::file_time_type at = it->last_write_time(error);
        if (error) continue;
        if (best.empty() || at > bestAt) {
            best = it->path().string();
            bestAt = at;
        }
    }
    if (best.empty()) return "";
    const std::int64_t made = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::clock_cast<std::chrono::system_clock>(bestAt).time_since_epoch()).count();
    return made >= since ? best : "";
}

_cold static std::string session_state_(const cluster::Snapshot& s, const cluster::TodoCount& todos)
{
    if (!s.permissions.empty() || s.state == cluster::State::Waiting) return "waiting";
    if (s.state == cluster::State::Error) return "error";
    if (s.state == cluster::State::Working) return "working";
    if (cluster::background_busy(s)) return "background";
    return todos.total > 0 && todos.done >= todos.total ? "done" : "idle";
}

_cold static std::size_t group_rank_(const std::string& group)
{
    std::size_t rank = 0;
    for (const cluster::VisionGroup& known: cluster::VISION_GROUPS) {
        if (group == known.id) break;
        ++rank;
    }
    return rank;
}

// the state of a project or a session as shown, for the views that only draw the data
_cold static void shown_(cluster::Json& item, const std::string& state)
{
    static const char* const TONES[] = {"text", "muted", "accent", "ok", "warn", "error", "busy"};
    const cluster::VisionMark m = cluster::vision_mark(state);
    item["mark"] = m.mark;
    item["word"] = m.word;
    item["tone"] = TONES[static_cast<std::size_t>(m.tone)];
}

_cold static std::string request_(const cluster::Snapshot& s)
{
    // what waits for the user: the question of a popup, else the tool asked and what for
    if (s.permissions.empty()) return "";
    const cluster::Permission& p = s.permissions.front();
    if (p.input.is_object() && p.input.contains("questions") && p.input["questions"].is_array() && !p.input["questions"].empty()) {
        const cluster::Json& question = p.input["questions"].front();
        if (question.is_object() && question.contains("question") && question["question"].is_string())
            return cluster::one_line(question["question"].get<std::string>(), 200);
    }
    return cluster::one_line(p.description.empty() ? p.tool : p.tool + ": " + p.description, 200);
}

_cold static std::string without_(const std::string& summary, const std::string& name, const std::string& root)
{
    // a summary starting by the name or the path of its project says it twice on its card: that head (and its punctuation) left out
    const std::vector<std::string> heads = {"Project " + name, name, "(" + root + ")", "(" + cluster::short_path(root) + ")", root, cluster::short_path(root)};
    const std::vector<std::string> ends = {":", " - ", " — ", " – ", " (", ", "};
    std::string text = cluster::trim(summary);
    bool cut = false;
    for (bool again = true; again;) {
        again = false;
        for (const std::string& head: heads) {
            if (head.empty() || !cluster::lower(text).starts_with(cluster::lower(head))) continue;
            const std::string rest = text.substr(head.size());
            if (!rest.empty() && std::none_of(ends.begin(), ends.end(), [&rest](const std::string& end) {return rest.starts_with(end);})) continue;
            text = rest;
            for (bool more = true; more;) {
                more = false;
                for (const std::string& punctuation: {std::string(" "), std::string(":"), std::string("-"), std::string("—"), std::string("–"), std::string(",")}) {
                    if (!text.starts_with(punctuation)) continue;
                    text.erase(0, punctuation.size());
                    more = true;
                }
            }
            again = cut = true;
            break;
        }
    }
    if (cut && !text.empty() && text.front() >= 'a' && text.front() <= 'z') text.front() = static_cast<char>(text.front() - 'a' + 'A');
    return text;
}

_cold cluster::Json cluster::vision_collect(const std::vector<cluster::Snapshot>& sessions, const std::vector<cluster::Task>& tasks,
    const std::int64_t now, const bool images)
{
    struct Project {
        std::int64_t first = 0;
        std::int64_t last = 0;
        long done = 0;
        long total = 0;
        std::vector<const cluster::Snapshot*> members;
        std::vector<const cluster::Task*> queued;
    };
    std::map<std::string, Project> projects;
    std::map<std::string, std::string> projectOf; // session id -> root
    std::map<std::string, int> states;            // state -> sessions
    for (const cluster::Snapshot& s: sessions) {
        if (s.spec.global || s.spec.deleted > 0) continue;
        const std::string root = root_of_(s.spec.cwd);
        Project& p = projects[root];
        projectOf[s.spec.id] = root;
        p.members.push_back(&s);
        if (s.spec.created > 0) p.first = p.first == 0 ? s.spec.created : std::min(p.first, s.spec.created);
        p.last = std::max({p.last, s.spec.usedAt, s.spec.cachedAt, s.spec.created});
    }
    for (const cluster::Task& t: tasks) { // the queue: its tasks count in the project of their session
        if (t.status == "cancelled") continue;
        const auto it = projectOf.find(t.session.empty() ? t.target : t.session);
        if (it != projectOf.end()) projects[it->second].queued.push_back(&t);
    }

    cluster::Json list = cluster::Json::array();
    std::int64_t from = now;
    long stepsDone = 0;
    long stepsTotal = 0;
    for (auto &[root, p]: projects) {
        const std::string name = std::filesystem::path(root).filename().string();
        from = p.first > 0 ? std::min(from, p.first) : from;
        cluster::Json rows = cluster::Json::array();
        cluster::Json steps = cluster::Json::array();
        std::vector<std::string> files;
        std::string current;
        std::string next;
        std::string summary;
        std::string request;
        std::set<std::string> found; // the states of its sessions
        std::string sig;
        // what needs the user first, then what works, then the last used: their steps and summary first
        const std::function<int(const cluster::Snapshot*)> rank = [](const cluster::Snapshot* s) {
            const std::string state = session_state_(*s, cluster::todo_count(*s));
            return state == "waiting" ? 0 : state == "error" ? 1 : state == "working" ? 2 : state == "background" ? 3 : 4;
        };
        std::stable_sort(p.members.begin(), p.members.end(), [&rank](const cluster::Snapshot* a, const cluster::Snapshot* b) {
            const int x = rank(a);
            const int y = rank(b);
            return x != y ? x < y : std::max(a->spec.usedAt, a->spec.cachedAt) > std::max(b->spec.usedAt, b->spec.cachedAt);
        });
        for (const cluster::Snapshot* s: p.members) {
            const cluster::TodoCount todos = cluster::todo_count(*s);
            const std::string state = session_state_(*s, todos);
            const std::string said = without_(s->spec.summary, name, root);
            const std::string shown = s->spec.name.empty() || s->spec.name == s->spec.id ? std::string("unnamed session") : s->spec.name; // never a bare id
            const std::string asked = request_(*s);
            found.insert(state);
            ++states[state];
            p.done += todos.done;
            p.total += todos.total;
            for (const cluster::Todo& todo: s->todos) {
                const bool active = todo.status == "in_progress";
                const std::string text = active && !todo.activeForm.empty() ? todo.activeForm : todo.content;
                if (active && current.empty()) current = cluster::one_line(text, 160);
                if (todo.status == "pending" && next.empty()) next = cluster::one_line(text, 160);
                steps.push_back({{"text", cluster::one_line(text, 160)}, {"status", todo.status}, {"session", shown}});
            }
            for (const std::string& file: s->files)
                if (std::find(files.begin(), files.end(), file) == files.end()) files.push_back(file);
            if (summary.empty()) summary = said;
            if (request.empty()) request = asked;
            sig += "|" + said;
            rows.push_back({{"id", s->spec.id}, {"name", shown}, {"state", state}, {"summary", said}, {"request", asked}});
            shown_(rows.back(), state);
        }
        for (const cluster::Task* t: p.queued) {
            const std::string text = cluster::one_line(t->prompt, 160);
            const std::string status = t->status == "done" ? "completed" : t->status == "running" ? "in_progress" : "pending";
            ++p.total;
            if (status == "completed") ++p.done;
            if (status == "pending" && next.empty()) next = text;
            steps.push_back({{"text", text}, {"status", status}, {"session", "queue"}});
        }
        if (files.size() > VISION_FILES) files.erase(files.begin(), files.end() - static_cast<std::ptrdiff_t>(VISION_FILES));
        const std::string state = found.contains("waiting") ? "waiting" : found.contains("error") ? "error" : found.contains("working") ? "working"
            : found.contains("background") ? "background" : p.total > p.done ? "todo" : p.total > 0 ? "done" : "idle";
        const std::string group = state == "waiting" || state == "error" ? "needs" : state == "working" || state == "background" ? "working" : state;
        stepsDone += p.done;
        stepsTotal += p.total;
        // what the gist is about: it changes when the project moves (its counts, its sessions' summaries, its last activity by the hour)
        sig = std::to_string(p.done) + "/" + std::to_string(p.total) + "/" + std::to_string(p.last / 3600) + "/" + group + sig;
        list.push_back({{"name", name}, {"root", root}, {"path", cluster::short_path(root)}, {"group", group}, {"state", state}, {"first", p.first},
            {"last", p.last}, {"working", group == "working" || group == "needs"}, {"done", p.done}, {"total", p.total},
            {"percent", p.total > 0 ? static_cast<int>(p.done * 100 / p.total) : -1}, {"current", current}, {"next", next}, {"request", request},
            {"steps", steps}, {"summary", summary}, {"sessions", rows}, {"files", files}, {"image", images ? last_image_(root, p.first) : std::string()},
            {"sig", std::to_string(std::hash<std::string>{}(sig))}});
        shown_(list.back(), state);
    }
    std::stable_sort(list.begin(), list.end(), [](const cluster::Json& a, const cluster::Json& b) {
        const std::size_t x = group_rank_(a.value("group", std::string()));
        const std::size_t y = group_rank_(b.value("group", std::string()));
        return x != y ? x < y : a.value("last", std::int64_t{0}) > b.value("last", std::int64_t{0});
    });
    int total = 0;
    for (const auto &[_, count]: states)
        total += count;
    cluster::Json groups = cluster::Json::array();
    for (const cluster::VisionGroup& group: cluster::VISION_GROUPS) {
        groups.push_back({{"id", group.id}, {"title", group.title}});
        shown_(groups.back(), group.state);
    }
    cluster::Json counted = cluster::Json::array(); // the states the header tells, the empty ones left out
    for (const char* state: {"working", "waiting", "error", "idle", "done"}) {
        const int count = std::string(state) == "working" ? states["working"] + states["background"] : states[state];
        if (count == 0) continue;
        counted.push_back({{"count", count}});
        shown_(counted.back(), state);
    }
    return {{"now", now}, {"from", from}, {"projects", list}, {"groups", groups}, {"counted", counted}, {"counts", {{"sessions", total}, {"working", states["working"] + states["background"]},
        {"waiting", states["waiting"]}, {"error", states["error"]}, {"idle", states["idle"]}, {"done", states["done"]}, {"stepsDone", stepsDone},
        {"stepsTotal", stepsTotal}}}};
}

_cold cluster::Json cluster::vision_data(const cluster::Manager& manager, const bool images)
{
    return cluster::vision_collect(manager.listLight(false), manager.tasks(), cluster::now(), images);
}

// the gists of the projects (Haiku, A.a): <data>/vision-gists.json {day, count, items: {root: {v, sig, gist}}}, written by the process that made one
static std::mutex gistLock_;
static std::set<std::string> gistRunning_;

_cold static std::filesystem::path gists_file_(void)
{
    return cluster::data_dir() / "vision-gists.json";
}

// the one language of the view: the translated view's, else the answers' of the user, else english
_cold static std::string language_(cluster::Manager& manager)
{
    const std::string code = manager.translator().on("titles") ? manager.config().languageTarget : manager.config().user.language;
    return code.empty() || code == "en" ? "English" : code == "fr" ? "French" : code;
}

_cold static void ask_gist_(cluster::Manager& manager, const cluster::Json& p, const std::string& sig, const std::string& language)
{
    // the name, the path, the counts and the ids kept out of what it reads: its sentence repeats none of them
    std::string text = "A software project. The sessions working on it:";
    for (const cluster::Json& s: p.value("sessions", cluster::Json::array()))
        text += "\n- " + s.value("name", std::string()) + " (" + s.value("state", std::string()) + "): " + s.value("summary", std::string());
    text += "\nCurrent step: " + p.value("current", std::string()) + "\nNext step: " + p.value("next", std::string());
    const std::string root = p.value("root", std::string());
    const std::string ask = "one sentence in " + language + ": where the work stands and what comes next; no project name, no path, no step counts";
    std::thread([&manager, root, sig, text, ask]() {
        std::string gist;
        try {
            gist = cluster::one_line(manager.summarize("", text, ask, 30), 220);
        } catch (const std::exception&) {} // no gist: asked again at the next open
        std::lock_guard<std::mutex> done(gistLock_);
        gistRunning_.erase(root);
        if (gist.empty()) return;
        cluster::Json file = cluster::read_json(gists_file_()).value_or(cluster::Json::object());
        if (!file.is_object()) file = cluster::Json::object();
        const std::string day = cluster::day_of(cluster::now());
        file["count"] = (file.value("day", std::string()) == day ? file.value("count", 0) : 0) + 1;
        file["day"] = day;
        file["items"][root] = {{"v", VISION_GIST_VERSION}, {"sig", sig}, {"gist", gist}};
        try {
            cluster::write_json(gists_file_(), file);
        } catch (const utils::exception::IException&) {} // not kept: made again at the next open
    }).detach();
}

_cold void cluster::vision_gists(cluster::Manager& manager, cluster::Json& data, const bool open)
{
    // the cached gist of each project put in its card; open (the view shown): the ones changed since asked again in the background, one at a
    // time per project, VISION_GISTS_DAY a day at most - "gist_pending" meanwhile (the card shows a placeholder); closed: nothing asked
    const std::string language = language_(manager);
    std::lock_guard<std::mutex> guard(gistLock_);
    cluster::Json cache = cluster::read_json(gists_file_()).value_or(cluster::Json::object());
    if (!cache.is_object()) cache = cluster::Json::object();
    const std::string today = cluster::day_of(cluster::now());
    const int asked = cache.value("day", std::string()) == today ? cache.value("count", 0) : 0;
    int started = 0;
    for (cluster::Json& p: data["projects"]) {
        const std::string root = p.value("root", std::string());
        const std::string sig = p.value("sig", std::string()) + "/" + language;
        cluster::Json item = cache.contains("items") && cache["items"].contains(root) ? cache["items"][root] : cluster::Json::object();
        if (item.value("v", 0) != VISION_GIST_VERSION) item = cluster::Json::object();
        p["gist"] = item.value("gist", std::string());
        const bool fresh = item.value("sig", std::string()) == sig;
        if (fresh || !open || gistRunning_.contains(root)) {
            p["gist_pending"] = !fresh && gistRunning_.contains(root);
            continue;
        }
        if (asked + started >= VISION_GISTS_DAY) continue; // the cap of the day: the old gist (or the code's summary) stays
        ++started;
        p["gist_pending"] = true;
        gistRunning_.insert(root);
        ask_gist_(manager, p, sig, language);
    }
}

_cold void cluster::vision_translate(cluster::Manager& manager, cluster::Json& data)
{
    if (!manager.translator().on("titles")) return;
    const std::function<void(cluster::Json&, const char*)> turn = [&manager](cluster::Json& at, const char* key) {
        const std::string text = at.value(key, std::string());
        if (text.empty()) return;
        if (const std::optional<std::string> shown = manager.translator().get(text, "titles")) at[key] = *shown;
    };
    for (cluster::Json& p: data["projects"]) {
        turn(p, "summary");
        turn(p, "current");
        turn(p, "next");
        for (cluster::Json& s: p["sessions"])
            turn(s, "summary");
    }
}
