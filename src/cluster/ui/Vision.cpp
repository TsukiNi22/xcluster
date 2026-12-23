/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 17/12/2026 by @author Tsukini

File Name:
##  @file Vision.cpp

File Description:
##  The vision view: every project at a glance - a common time axis (one row per project) and a card per project
\**************************************************************/

#include "cluster/manager/Manager.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Vision.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <fstream>
#include <chrono>
#include <thread>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <set>
#include <map>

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

_cold static std::size_t columns_(const std::string& text)
{
    return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](const char c) {return (static_cast<unsigned char>(c) & 0xC0) != 0x80;}));
}

_cold static std::string cut_(const std::string& text, const std::size_t columns)
{
    // a text held to columns (utf-8 counted by characters), "…" ending a cut one
    if (columns_(text) <= columns) return text;
    std::string out;
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80 && ++count >= columns) break;
        out += text[i];
    }
    return out + "…";
}

_cold static std::string pad_(const std::string& text, const std::size_t width)
{
    const std::string kept = cut_(text, width);
    const std::size_t used = columns_(kept);
    return kept + std::string(used < width ? width - used : 0, ' ');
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
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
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

// the gists of the projects (Haiku, A.a): <data>/vision-gists.json {day, count, items: {root: {sig, gist}}}, written by the process that made one
static std::mutex gistLock_;
static std::set<std::string> gistRunning_;
constexpr int VISION_GISTS_DAY = 30;     // the small model asked that many times a day at most

_cold static std::filesystem::path gists_file_(void)
{
    return cluster::data_dir() / "vision-gists.json";
}

_cold cluster::Json cluster::vision_data(const cluster::Manager& manager)
{
    struct Project {
        std::string root;
        std::int64_t first = 0;
        std::int64_t last = 0;
        bool working = false;
        long done = 0;
        long total = 0;
        std::vector<std::string> summaries;
        cluster::Json sessions = cluster::Json::array();
    };
    std::map<std::string, Project> projects;
    std::map<std::string, std::string> projectOf; // session id -> root
    for (const cluster::Snapshot& s: manager.listLight(false)) {
        if (s.spec.global || s.spec.deleted > 0) continue;
        const std::string root = root_of_(s.spec.cwd);
        Project& p = projects[root];
        p.root = root;
        projectOf[s.spec.id] = root;
        const std::int64_t last = std::max(s.spec.usedAt, s.spec.cachedAt);
        if (s.spec.created > 0) p.first = p.first == 0 ? s.spec.created : std::min(p.first, s.spec.created);
        p.last = std::max({p.last, last, s.spec.created});
        p.working = p.working || s.state == cluster::State::Working || s.state == cluster::State::Waiting;
        const cluster::TodoCount todos = cluster::todo_count(s);
        p.done += todos.done;
        p.total += todos.total;
        if (!s.spec.summary.empty()) p.summaries.push_back(s.spec.summary);
        p.sessions.push_back({{"id", s.spec.id}, {"name", s.spec.name}, {"state", s.state == cluster::State::Working ? "working"
            : s.state == cluster::State::Waiting ? "waiting" : s.state == cluster::State::Error ? "error" : "idle"}});
    }
    for (const cluster::Task& t: manager.tasks()) { // the queue: its tasks count in the project of their session
        if (t.status == "cancelled") continue;
        const auto it = projectOf.find(t.session.empty() ? t.target : t.session);
        if (it == projectOf.end()) continue;
        Project& p = projects[it->second];
        ++p.total;
        if (t.status == "done") ++p.done;
    }
    const std::int64_t now = cluster::now();
    cluster::Json list = cluster::Json::array();
    std::int64_t from = now;
    for (const auto &[root, p]: projects) {
        from = p.first > 0 ? std::min(from, p.first) : from;
        std::string summary = p.summaries.empty() ? std::string() : p.summaries.front();
        if (p.summaries.size() > 1) summary += " (+" + std::to_string(p.summaries.size() - 1) + " more)";
        // what the gist is about: it changes when the project moves (its counts, its sessions' summaries, its last activity by the hour)
        std::string sig = std::to_string(p.done) + "/" + std::to_string(p.total) + "/" + std::to_string(p.last / 3600) + "/" + (p.working ? "w" : "i");
        for (const std::string& s: p.summaries)
            sig += "|" + s;
        list.push_back({{"name", std::filesystem::path(root).filename().string()}, {"root", root}, {"first", p.first}, {"last", p.last}, {"working", p.working},
            {"done", p.done}, {"total", p.total}, {"percent", p.total > 0 ? static_cast<int>(p.done * 100 / p.total) : -1}, {"summary", summary},
            {"sessions", p.sessions}, {"image", last_image_(root, p.first)}, {"sig", std::to_string(std::hash<std::string>{}(sig))}});
    }
    std::sort(list.begin(), list.end(), [](const cluster::Json& a, const cluster::Json& b) {
        return a.value("working", false) != b.value("working", false) ? a.value("working", false) : a.value("last", std::int64_t{0}) > b.value("last", std::int64_t{0});
    });
    return {{"now", now}, {"from", from}, {"projects", list}};
}

_cold std::string cluster::vision_text(const cluster::Json& data, const int width)
{
    const cluster::Json projects = data.value("projects", cluster::Json::array());
    if (projects.empty()) return "No project yet: the sessions you start appear here, one card per project.";
    const std::int64_t now = data.value("now", cluster::now());
    const std::int64_t from = std::min(data.value("from", now), now - 3600);
    const int name = 14;
    const int axis = std::max(20, width - name - 12);
    const int future = axis / 6;             // the right part: what is still to come
    const int past = axis - future;
    std::string out = "Timeline  ✓ done  ─ worked  ▶ running  ○ to come\n";
    for (const cluster::Json& p: projects) {
        const std::int64_t first = p.value("first", std::int64_t{0}) > 0 ? p.value("first", std::int64_t{0}) : from;
        const std::int64_t last = std::max(p.value("last", std::int64_t{0}), first);
        const int start = static_cast<int>((first - from) * (past - 1) / std::max<std::int64_t>(1, now - from));
        const int end = std::max(start, static_cast<int>((last - from) * (past - 1) / std::max<std::int64_t>(1, now - from)));
        const long done = p.value("done", 0L);
        const long total = p.value("total", 0L);
        const bool working = p.value("working", false);
        std::string row;
        for (int x = 0; x < past; ++x)
            row += x < start ? " " : x < end ? "─" : x == end ? (working ? "▶" : total > 0 && done >= total ? "✓" : "●") : " ";
        if (total > done) row += " ···○" + std::string(std::max(0, future - 5), ' ');
        else row += std::string(static_cast<std::size_t>(future), ' ');
        out += pad_(p.value("name", std::string()), name) + " " + row + "\n";
    }
    out += "\n";
    const int card = std::min(width, 72);
    for (const cluster::Json& p: projects) {
        const int percent = p.value("percent", -1);
        std::string dots;
        for (const cluster::Json& s: p.value("sessions", cluster::Json::array())) {
            const std::string state = s.value("state", std::string());
            dots += state == "working" ? "▶" : state == "waiting" ? "?" : state == "error" ? "✗" : "●";
        }
        const int cells = 20;
        std::string bar = "no list yet";
        if (percent >= 0) {
            bar.clear();
            for (int i = 0; i < cells; ++i)
                bar += i < percent * cells / 100 ? "█" : "░";
            bar += " " + std::to_string(percent) + "% (" + std::to_string(p.value("done", 0L)) + "/" + std::to_string(p.value("total", 0L)) + ")";
        }
        out += "┌ " + pad_(p.value("name", std::string()), static_cast<std::size_t>(card - 4)) + "\n";
        out += "│ " + bar + (p.value("working", false) ? "  ▶ running" : "") + "\n";
        // its gist (the small model, when it changed and the view is open) else the summaries of its sessions; a placeholder while it comes
        const std::string gist = p.value("gist", std::string());
        const std::string said = !gist.empty() ? gist : p.value("summary", std::string()).empty() ? std::string("(no summary yet)") : p.value("summary", std::string());
        out += "│ " + cut_(said + (p.value("gist_pending", false) ? " (summary coming…)" : ""), static_cast<std::size_t>(card - 4)) + "\n";
        if (!p.value("image", std::string()).empty()) out += "│ ▣ " + cut_(cluster::short_path(p.value("image", std::string())), static_cast<std::size_t>(card - 6)) + "\n";
        out += "│ sessions " + dots + " · " + cluster::short_path(p.value("root", std::string())) + "\n";
        out += "└\n";
    }
    return out;
}

_cold void cluster::vision_gists(cluster::Manager& manager, cluster::Json& data, const bool open)
{
    // the cached gist of each project put in its card; open (the view shown): the ones changed since asked again in the background, one at a
    // time per project, VISION_GISTS_DAY a day at most - "gist_pending" meanwhile (the card shows a placeholder); closed: nothing asked
    std::lock_guard<std::mutex> guard(gistLock_);
    cluster::Json cache = cluster::read_json(gists_file_()).value_or(cluster::Json::object());
    if (!cache.is_object()) cache = cluster::Json::object();
    const std::string today = cluster::day_of(cluster::now());
    const int asked = cache.value("day", std::string()) == today ? cache.value("count", 0) : 0;
    int started = 0;
    for (cluster::Json& p: data["projects"]) {
        const std::string root = p.value("root", std::string());
        const cluster::Json item = cache.contains("items") && cache["items"].contains(root) ? cache["items"][root] : cluster::Json::object();
        p["gist"] = item.value("gist", std::string());
        const bool fresh = item.value("sig", std::string()) == p.value("sig", std::string());
        if (fresh || !open || gistRunning_.contains(root)) {
            p["gist_pending"] = !fresh && gistRunning_.contains(root);
            continue;
        }
        if (asked + started >= VISION_GISTS_DAY) continue; // the cap of the day: the old gist (or the code's summary) stays
        ++started;
        p["gist_pending"] = true;
        gistRunning_.insert(root);
        std::string text = "Project " + p.value("name", std::string()) + " (" + root + "): " + std::to_string(p.value("done", 0L)) + " of "
            + std::to_string(p.value("total", 0L)) + " steps done" + (p.value("working", false) ? ", a session working now" : "") + ".\nSessions:";
        for (const cluster::Json& s: p.value("sessions", cluster::Json::array()))
            text += "\n- " + s.value("name", std::string()) + " (" + s.value("state", std::string()) + ")";
        text += "\nTheir summaries: " + p.value("summary", std::string());
        const std::string sig = p.value("sig", std::string());
        std::thread([&manager, root, sig, text]() {
            std::string gist;
            try {
                gist = cluster::one_line(manager.summarize("", text, "one sentence: where the project stands and what comes next", 30), 220);
            } catch (const std::exception&) {} // no gist: asked again at the next open
            std::lock_guard<std::mutex> done(gistLock_);
            gistRunning_.erase(root);
            if (gist.empty()) return;
            cluster::Json file = cluster::read_json(gists_file_()).value_or(cluster::Json::object());
            if (!file.is_object()) file = cluster::Json::object();
            const std::string day = cluster::day_of(cluster::now());
            file["count"] = (file.value("day", std::string()) == day ? file.value("count", 0) : 0) + 1;
            file["day"] = day;
            file["items"][root] = {{"sig", sig}, {"gist", gist}};
            try {
                cluster::write_json(gists_file_(), file);
            } catch (const utils::exception::IException&) {} // not kept: made again at the next open
        }).detach();
    }
}

_cold static std::string esc_(const std::string& text)
{
    std::string out;
    for (const char c: text)
        out += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : c == '"' ? "&quot;" : std::string(1, c);
    return out;
}

_cold std::string cluster::vision_svg(const cluster::Json& data)
{
    // the common time axis drawn (A.a): one row per project, ─ worked from its first to its last activity, ▶ a session running now, ✓ every
    // step done, ··· ○ the steps still to come (as long as their share), dates under the axis; fixed colours readable on light and dark
    const cluster::Json projects = data.value("projects", cluster::Json::array());
    const std::int64_t now = data.value("now", cluster::now());
    const std::int64_t from = std::min(data.value("from", now), now - 3600);
    const int left = 150;
    const int axis = 520;
    const int future = 90;
    const int row = 26;
    const int height = 40 + row * static_cast<int>(std::max<std::size_t>(1, projects.size())) + 24;
    const int width = left + axis + future + 20;
    const std::function<double(const std::int64_t)> x = [&](const std::int64_t t) {
        return left + static_cast<double>(axis) * static_cast<double>(std::clamp(t, from, now) - from) / static_cast<double>(std::max<std::int64_t>(1, now - from));
    };
    char buffer[512];
    std::string out = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + std::to_string(width) + "\" height=\"" + std::to_string(height) + "\" viewBox=\"0 0 "
        + std::to_string(width) + " " + std::to_string(height) + "\" font-family=\"sans-serif\" font-size=\"12\">";
    out += "<text x=\"0\" y=\"16\" fill=\"#8a8f98\">✓ done   ─ worked   ▶ running   ○ to come</text>";
    std::snprintf(buffer, sizeof(buffer), "<line x1=\"%d\" y1=\"30\" x2=\"%d\" y2=\"%d\" stroke=\"#8a8f98\" stroke-dasharray=\"2 3\"/>", left + axis, left + axis,
        height - 20);
    out += buffer;
    int y = 40;
    for (const cluster::Json& p: projects) {
        const std::int64_t first = p.value("first", std::int64_t{0}) > 0 ? p.value("first", std::int64_t{0}) : from;
        const std::int64_t last = std::max(p.value("last", std::int64_t{0}), first);
        const long done = p.value("done", 0L);
        const long total = p.value("total", 0L);
        const bool working = p.value("working", false);
        const double x1 = x(first);
        const double x2 = std::max(x1 + 3.0, x(last));
        const int percent = p.value("percent", -1);
        out += "<text x=\"0\" y=\"" + std::to_string(y + 13) + "\" fill=\"#8a8f98\">" + esc_(cut_(p.value("name", std::string()), 16))
            + (percent >= 0 ? " " + std::to_string(percent) + "%" : std::string()) + "</text>";
        std::snprintf(buffer, sizeof(buffer), "<line x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\" stroke=\"#3b82f6\" stroke-width=\"6\" stroke-linecap=\"round\"/>",
            x1, y + 9, x2, y + 9);
        out += buffer;
        if (total > done) { // to come: dotted, as long as the share left
            const double x3 = left + axis + static_cast<double>(future - 12) * static_cast<double>(total - done) / static_cast<double>(total);
            std::snprintf(buffer, sizeof(buffer), "<line x1=\"%.1f\" y1=\"%d\" x2=\"%.1f\" y2=\"%d\" stroke=\"#8a8f98\" stroke-width=\"2\" stroke-dasharray=\"2 4\"/>"
                "<circle cx=\"%.1f\" cy=\"%d\" r=\"5\" fill=\"none\" stroke=\"#8a8f98\" stroke-width=\"2\"/>", x2 + 4, y + 9, x3, y + 9, x3 + 5, y + 9);
            out += buffer;
        } else if (total > 0) {
            std::snprintf(buffer, sizeof(buffer), "<text x=\"%.1f\" y=\"%d\" fill=\"#16a34a\" font-weight=\"bold\">✓</text>", x2 + 6, y + 14);
            out += buffer;
        }
        if (working) {
            std::snprintf(buffer, sizeof(buffer), "<path d=\"M%.1f %d l10 6 l-10 6 z\" fill=\"#f59e0b\"/>", x(now) - 4, y + 3);
            out += buffer;
        }
        y += row;
    }
    // the dates: the start, the middle, now
    for (const std::int64_t t: {from, from + (now - from) / 2, now}) {
        const std::time_t at = static_cast<std::time_t>(t);
        std::tm tm{};
        ::localtime_r(&at, &tm);
        char date[32];
        std::strftime(date, sizeof(date), now - from > 2 * 86400 ? "%d/%m" : "%H:%M", &tm);
        std::snprintf(buffer, sizeof(buffer), "<text x=\"%.1f\" y=\"%d\" fill=\"#8a8f98\" text-anchor=\"middle\" font-size=\"11\">%s</text>", x(t), height - 6, date);
        out += buffer;
    }
    return out + "</svg>";
}
