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

#include "cluster/Manager.hpp"
#include "cluster/Vision.hpp"
#include "cluster/Tools.hpp"
#include <filesystem>
#include <algorithm>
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
        list.push_back({{"name", std::filesystem::path(root).filename().string()}, {"root", root}, {"first", p.first}, {"last", p.last}, {"working", p.working},
            {"done", p.done}, {"total", p.total}, {"percent", p.total > 0 ? static_cast<int>(p.done * 100 / p.total) : -1}, {"summary", summary},
            {"sessions", p.sessions}});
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
        out += "│ " + cut_(p.value("summary", std::string()).empty() ? std::string("(no summary yet)") : p.value("summary", std::string()), static_cast<std::size_t>(card - 4)) + "\n";
        out += "│ sessions " + dots + " · " + cluster::short_path(p.value("root", std::string())) + "\n";
        out += "└\n";
    }
    return out;
}
