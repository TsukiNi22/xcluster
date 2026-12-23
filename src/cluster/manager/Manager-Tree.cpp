/**************************************************************\
Edition:
##  @date 07/12/2026 by @author Tsukini

File Name:
##  @file Manager-Tree.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/Manager.hpp"
#include "cluster/base/Tools.hpp"
#include <algorithm>

/* the places of the sessions changed (session_promote / demote / reparent / split), the splits suggested to the parents (readme/sub-sessions.md) */
namespace {

constexpr std::size_t SPLIT_PARTS = 8;                          // the parts of one split at most
constexpr std::int64_t SPLIT_CONTEXT = 70;                      // a sub-session its context this full (% of its window): a split suggested
constexpr std::int64_t SPLIT_TURN_MS = 45LL * 60 * 1000;        // or its turn this long
constexpr std::size_t SPLIT_TASKS = 4;                          // or this many tasks queued for it
constexpr std::int64_t SPLIT_AGAIN_MS = 6LL * 60 * 60 * 1000;   // once in this time per session
constexpr int SPLIT_EVERY = 30;                                 // the ticks (seconds) between two looks

_cold std::string an_(const cluster::SessionKind kind)
{
    const std::string name = cluster::kind_name(kind);
    return (kind == cluster::SessionKind::Annex ? "an " : "a ") + name;
}

// the kind a session takes when moved without one asked: a root (no parent) a global (it had children) or an annex, a root put under one: a
// sub-global (it has children) or a sub-session
_cold cluster::SessionKind moved_kind_(const cluster::SessionKind kind, const std::string& parent)
{
    if (parent.empty()) return cluster::kind_has_children(kind) ? cluster::SessionKind::Global : cluster::SessionKind::Annex;
    if (kind == cluster::SessionKind::Global) return cluster::SessionKind::SubGlobal;
    if (kind == cluster::SessionKind::Annex) return cluster::SessionKind::SubSession;
    return kind;
}

_cold std::string leads_full_(const cluster::Forest& forest, const cluster::Config& config)
{
    // a new sub-global: [global] leads not off, max_leads not reached
    if (config.globalLeads == "off") return "the sub-globals are off ([global] leads = off in the settings)";
    const std::size_t alive = static_cast<std::size_t>(std::count_if(forest.begin(), forest.end(), [](const std::pair<const std::string, cluster::TreeNode>& node) {
        return node.second.kind == cluster::SessionKind::SubGlobal;
    }));
    if (alive >= static_cast<std::size_t>(config.maxLeads))
        return std::to_string(alive) + " sub-globals run already ([global] max_leads " + std::to_string(config.maxLeads) + "): demote or close one first";
    return "";
}

_cold std::string check_(const cluster::Forest& forest, const cluster::TreeChange& change, const cluster::Config& config)
{
    // why the change can't be done ("": it can)
    const auto at = forest.find(change.id);
    if (at == forest.end()) return "no session " + change.id;
    const cluster::SessionKind kind = at->second.kind;
    const std::string is = change.id + " is " + an_(kind);
    if (change.action == "split") {
        if (kind == cluster::SessionKind::Annex) return "split: " + is + ", outside every tree (no session under it): session_reparent it into a tree first";
        if (change.parts.empty() || change.parts.size() > SPLIT_PARTS) return "split: 1 to " + std::to_string(SPLIT_PARTS) + " parts, each {name, prompt}";
        for (const cluster::TreeSplitPart& part: change.parts)
            if (cluster::trim(part.name).empty() || cluster::trim(part.prompt).empty())
                return "split: each part needs a name and a prompt (its brief: the work it takes, the files to read)";
        return kind == cluster::SessionKind::SubSession ? leads_full_(forest, config) : "";
    }
    if (change.id == GLOBAL_ID) return "the primary global session keeps its place";
    if (change.action == "promote") {
        if (kind != cluster::SessionKind::SubSession) return "promote: a sub-session only (" + is + ")";
        return leads_full_(forest, config);
    }
    if (change.action == "demote") {
        if (kind != cluster::SessionKind::SubGlobal) return "demote: a sub-global only (" + is + ")";
        if (change.children != "reattach" && change.children != "close") return "children: reattach (to its parent) or close";
        return "";
    }
    if (change.action != "reparent") return "action: promote, demote, reparent or split";
    const std::optional<cluster::SessionKind> asked = change.kind.empty() ? std::nullopt : cluster::kind_parse(change.kind);
    if (!change.kind.empty() && !asked) return "kind: global, sub-global, sub-session or annex (not " + change.kind + ")";
    const cluster::SessionKind next = asked ? *asked : moved_kind_(kind, change.parent);
    const std::string parent = next == cluster::SessionKind::Global || next == cluster::SessionKind::Annex ? std::string() : change.parent;
    if (!cluster::kind_has_children(next) && !cluster::tree_children(forest, change.id).empty())
        return "reparent: " + change.id + " has sessions under it and " + an_(next) + " has none: session_demote it (its children reattached or closed) first";
    if (next == kind && parent == at->second.parent) return "reparent: " + change.id + " is there already";
    if (next == cluster::SessionKind::SubGlobal && kind != cluster::SessionKind::SubGlobal)
        if (const std::string full = leads_full_(forest, config); !full.empty()) return full;
    return cluster::tree_parent_error(forest, next, parent, change.id);
}

_cold std::string policy_line_(const cluster::Config& config)
{
    const cluster::SessionPolicy policy = cluster::policy_parse(config.sessionPolicy).value_or(cluster::SessionPolicy::ParentChild);
    const std::string head = "session policy " + cluster::policy_name(policy) + ": ";
    switch (policy) {
        case cluster::SessionPolicy::ParentChildStrict:
            return head + "a session acts on its children only; to its parent it answers the messages it got and reports (report_status), never writes first";
        case cluster::SessionPolicy::ParentChild:
            return head + "a session acts on its children only; to its parent it answers, reports (report_status) and may write";
        case cluster::SessionPolicy::Siblings:
            return head + "a session acts on its children and the sessions of its depth in its tree; to its parent it answers, reports and may write";
        case cluster::SessionPolicy::AllLevels:
            return head + "a session acts on every session of its tree, never another tree";
        case cluster::SessionPolicy::CrossTree:
            return head + "a session acts on every session, every tree";
    }
    return head;
}

_cold std::string rights_(const cluster::SessionKind kind, const cluster::Config& config)
{
    switch (kind) {
        case cluster::SessionKind::Global:
            return "you drive your tree: spawn, send to, read and close the sessions under you; session_promote / session_demote / session_split / "
                "session_reparent move them";
        case cluster::SessionKind::SubGlobal:
            return "you drive the sessions under you (session_list, session_send, session_read, session_wait, session_close, their tasks and schedules) and "
                "move them (session_split / session_promote / session_demote / session_reparent); your answers and report_status go to your parent";
        case cluster::SessionKind::SubSession:
            return "you work on your part, no session under you; your answers and report_status go to your parent; the work too big for one session: "
                "session_request_split (your parent decides)";
        case cluster::SessionKind::Annex: {
            const cluster::AnnexReach reach = cluster::annex_reach_parse(config.annexToGlobal).value_or(cluster::AnnexReach::None);
            return "you are on your own, outside every tree, no session under you; you reach " + std::string(reach == cluster::AnnexReach::None ? "no other session"
                : reach == cluster::AnnexReach::Globals ? "the global sessions only" : "the global and sub-global sessions only") + " ([sessions] annex_to_global)";
        }
    }
    return "";
}

} // namespace

_cold std::string cluster::Manager::treeCheck(const cluster::TreeChange& change) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return check_(this->forest_(), change, this->config());
}

_cold cluster::Json cluster::Manager::treeChange(const cluster::TreeChange& change)
{
    // checked now (its error at once), done once the session is idle: never in the middle of a turn
    if (const std::string why = this->treeCheck(change); !why.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
    if (this->get_(change.id)->busy()) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_treeWaiting.push_back(change);
        return {{"id", change.id}, {"action", change.action}, {"when", "end of turn"},
            {"note", "done once its running turn ends (never interrupted); the sessions moved are told, and you"}};
    }
    cluster::Json done = this->applyTree_(change);
    done["when"] = "now";
    return done;
}

_cold cluster::Json cluster::Manager::applyTree_(const cluster::TreeChange& change)
{
    cluster::Json done = {{"id", change.id}, {"action", change.action}};
    std::vector<std::pair<std::string, std::string>> told;  // session -> what changed for it
    std::vector<std::string> closing;                       // demote, children close: its subtree, the deepest first
    cluster::SessionSpec spec;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const cluster::Forest forest = this->forest_();
        if (const std::string why = check_(forest, change, this->config()); !why.empty())
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
        const std::shared_ptr<cluster::Session> session = this->_sessions.at(change.id);
        const cluster::TreeNode node = forest.at(change.id);
        spec = session->spec();
        const std::function<std::string(const std::string&)> named = [this](const std::string& id) {
            const auto it = this->_sessions.find(id);
            return (it == this->_sessions.end() ? id : it->second->spec().name) + " (" + id + ")";
        };
        if (change.action == "split" && change.id != GLOBAL_ID && this->spawnedBy_(change.id) + change.parts.size() > static_cast<std::size_t>(this->config().subSpawnCap))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "split: " + std::to_string(change.parts.size()) + " parts over the cap of the sessions "
                + change.id + " starts ([agent] sub_spawn_cap " + std::to_string(this->config().subSpawnCap) + ")");
        if (change.action == "promote" || (change.action == "split" && node.kind == cluster::SessionKind::SubSession)) {
            session->setPlace(cluster::kind_name(cluster::SessionKind::SubGlobal), node.parent);
            told.emplace_back(change.id, "you were promoted from a sub-session to a sub-global" + std::string(change.action == "split" ? " to split your work" : ""));
            done["kind"] = "sub-global";
        } else if (change.action == "demote") {
            session->setPlace(cluster::kind_name(cluster::SessionKind::SubSession), node.parent);
            told.emplace_back(change.id, "you were demoted from a sub-global to a sub-session");
            std::vector<std::string> under;
            for (const auto &[id, other]: forest)
                if (cluster::tree_under(forest, id, change.id)) under.push_back(id);
            if (change.children == "close") {
                std::sort(under.begin(), under.end(), [&forest](const std::string& a, const std::string& b) {
                    return cluster::tree_depth(forest, a) > cluster::tree_depth(forest, b);
                });
                closing = under;
            } else {
                for (const std::string& child: cluster::tree_children(forest, change.id)) {
                    this->_sessions.at(child)->setPlace(cluster::kind_name(forest.at(child).kind), node.parent);
                    told.emplace_back(child, "your parent " + named(change.id) + " was demoted: you are now under " + named(node.parent));
                }
            }
            done["children"] = change.children;
            done["moved"] = under;
            done["kind"] = "sub-session";
        } else if (change.action == "reparent") {
            const std::optional<cluster::SessionKind> asked = change.kind.empty() ? std::nullopt : cluster::kind_parse(change.kind);
            const cluster::SessionKind next = asked ? *asked : moved_kind_(node.kind, change.parent);
            const std::string parent = next == cluster::SessionKind::Global || next == cluster::SessionKind::Annex ? std::string() : change.parent;
            session->setPlace(cluster::kind_name(next), parent);
            told.emplace_back(change.id, "you were moved" + (next == node.kind ? std::string() : " (" + cluster::kind_name(node.kind) + " -> " + cluster::kind_name(next) + ")"));
            if (!parent.empty()) told.emplace_back(parent, named(change.id) + " is now under you, " + an_(next));
            done["kind"] = cluster::kind_name(next);
            done["parent"] = parent;
        }
        if (!node.parent.empty() && change.action != "split" && this->_sessions.contains(node.parent) && session->spec().parent != node.parent)
            told.emplace_back(node.parent, named(change.id) + " is no longer under you");
    }
    for (const std::string& id: closing)
        try {
            this->close(id);
        } catch (const utils::exception::IException& e) {
            this->notice_(id, std::string("not closed with its demoted parent: ") + e.info(), true);
        }
    if (change.action == "split") { // its parts: tasks that start their own session under it, their results told to it (the cap of its tasks kept)
        cluster::Json tasks = cluster::Json::array();
        for (const cluster::TreeSplitPart& part: change.parts) {
            const std::string brief = cluster::trim(part.prompt) + "\n\n(You take this part of the work of " + spec.name + " (" + change.id + "), split from it: your answers "
                "go back to it. Its conversation is not shared with you: read what it names.)";
            const cluster::Json options = {{"prompt", brief}, {"spawn", {{"cwd", part.cwd.empty() ? spec.cwd : part.cwd}, {"name", cluster::trim(part.name)},
                {"backend", part.backend.empty() ? spec.backend : part.backend}}}};
            tasks.push_back(this->addTaskJson(options, change.id));
        }
        done["tasks"] = tasks;
        told.emplace_back(change.id, "your work was split in " + std::to_string(change.parts.size()) + " part(s), each a task that starts its own sub-session under you ("
            + tasks.dump() + "): their answers come back to you");
    }
    for (const auto &[id, what]: told)
        this->tellTree_(id, what);
    this->notice_(change.id, spec.name + ": " + change.action + (done.contains("kind") ? " -> " + done["kind"].get<std::string>() : std::string()));
    ++this->_version;
    this->save();
    return done;
}

_cold void cluster::Manager::tellTree_(const std::string& id, const std::string& what)
{
    // its place now, what it may do there, the session policy: hidden, with its next prompt (or at a step of its running turn); never a turn of its own
    std::shared_ptr<cluster::Session> session;
    cluster::Forest forest;
    std::map<std::string, std::string> names;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto it = this->_sessions.find(id);
        if (it == this->_sessions.end()) return;
        session = it->second;
        forest = this->forest_();
        for (const auto &[other, s]: this->_sessions)
            names[other] = s->spec().name;
    }
    const cluster::Config& config = this->config();
    const cluster::TreeNode node = forest.at(id);
    const std::function<std::string(const std::string&)> named = [&names](const std::string& other) {
        return (names.contains(other) ? names.at(other) : other) + " (" + other + ")";
    };
    std::string place = "your place now: " + an_(node.kind);
    if (!node.parent.empty()) place += " under " + named(node.parent);
    else if (node.kind == cluster::SessionKind::Global) place += ", the root of its tree";
    std::string text = "<xcluster-tree-change>\n" + what + ".\n" + place + ".\n";
    if (const std::vector<std::string> children = cluster::tree_children(forest, id); !children.empty()) {
        text += "under you: ";
        for (std::size_t i = 0; i < children.size(); ++i)
            text += (i == 0 ? "" : ", ") + named(children[i]);
        text += ".\n";
    }
    text += "what you may do: " + rights_(node.kind, config) + ".\n" + policy_line_(config) + ".\n"
        "Your MCP tools follow your place (their list changes by itself: a tool gone is not yours any more).\n</xcluster-tree-change>";
    session->tellPlace(text, "[tree] " + what, config.changeNotes);
}

_cold void cluster::Manager::treeTick_(void)
{
    // the changes asked during a turn: done once it ended (in their order), the one who asked told; a session gone: its change dropped
    std::vector<cluster::TreeChange> waiting;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        waiting.swap(this->_treeWaiting);
    }
    std::vector<cluster::TreeChange> later;
    for (const cluster::TreeChange& change: waiting) {
        std::shared_ptr<cluster::Session> session;
        try {
            session = this->get_(change.id);
        } catch (const utils::exception::IException&) {
            this->notice_("", "tree: the " + change.action + " of " + change.id + " dropped (the session closed)");
            continue;
        }
        if (session->busy() || std::any_of(later.begin(), later.end(), [&change](const cluster::TreeChange& c) {return c.id == change.id;})) {
            later.push_back(change);
            continue;
        }
        std::string outcome;
        try {
            const cluster::Json done = this->applyTree_(change);
            outcome = "the " + change.action + " of " + change.id + " asked during its turn is done: " + done.dump();
        } catch (const utils::exception::IException& e) {
            outcome = "the " + change.action + " of " + change.id + " asked during its turn was not done: " + e.info();
            this->notice_(change.id, "tree: " + outcome, true);
        }
        if (!change.by.empty() && change.by != change.id) this->tellTree_(change.by, outcome);
    }
    if (!later.empty()) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_treeWaiting.insert(this->_treeWaiting.begin(), later.begin(), later.end());
    }
    // a sub-session that looks too big for one session: suggested to its parent (hidden, never a turn; no split made by xcluster)
    static int ticks = 0;
    if (++ticks % SPLIT_EVERY != 0) return;
    const cluster::Forest forest = this->forest();
    const std::int64_t now = cluster::now_ms();
    for (const cluster::Snapshot& snap: this->list(false)) {
        const auto at = forest.find(snap.spec.id);
        if (at == forest.end() || at->second.kind != cluster::SessionKind::SubSession || at->second.parent.empty()) continue;
        std::vector<std::string> why;
        if (snap.metrics.contextWindow > 0 && snap.metrics.contextUsed * 100 / snap.metrics.contextWindow >= SPLIT_CONTEXT)
            why.push_back("its context is " + std::to_string(snap.metrics.contextUsed * 100 / snap.metrics.contextWindow) + "% full");
        if (snap.state == cluster::State::Working && snap.turnSince > 0 && now - snap.turnSince >= SPLIT_TURN_MS)
            why.push_back("its turn runs for " + std::to_string((now - snap.turnSince) / 60000) + " min");
        std::size_t queued = 0;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (const cluster::Task& task: this->_tasks)
                if (task.status == "queued" && task.target == snap.spec.id) ++queued;
            if (why.empty() && queued < SPLIT_TASKS) continue;
            if (const auto last = this->_splitSuggested.find(snap.spec.id); last != this->_splitSuggested.end() && now - last->second < SPLIT_AGAIN_MS) continue;
            this->_splitSuggested[snap.spec.id] = now;
        }
        if (queued >= SPLIT_TASKS) why.push_back(std::to_string(queued) + " tasks wait for it");
        std::string reasons;
        for (std::size_t i = 0; i < why.size(); ++i)
            reasons += (i == 0 ? "" : ", ") + why[i];
        const std::string text = "<xcluster-split-suggestion>\n" + snap.spec.name + " (" + snap.spec.id + ") may be too big for one session: " + reasons + ". If its work "
            "splits well, session_split it (its parts become its sub-sessions, it a sub-global; the user is asked first unless [global] orchestration is ultra); "
            "else ignore this. Not told again for 6 h.\n</xcluster-split-suggestion>";
        try {
            this->get_(at->second.parent)->tellPlace(text, "[tree] a split of " + snap.spec.name + " suggested (" + reasons + ")", this->config().changeNotes);
        } catch (const utils::exception::IException&) {}
    }
}

_cold std::vector<std::string> cluster::Manager::shownHeads(const std::vector<cluster::Snapshot>& shown) const
{
    // a group = a tree (the global of each session) or the annexes; the bars only when the list holds more than one group
    std::vector<cluster::SessionSpec> specs;
    for (const cluster::Snapshot& snap: shown)
        specs.push_back(snap.spec);
    const cluster::Forest forest = cluster::tree_forest(specs);
    std::vector<std::string> groups;
    for (const cluster::Snapshot& snap: shown)
        groups.push_back(cluster::kind_of(snap.spec) == cluster::SessionKind::Annex ? std::string() : cluster::tree_root(forest, snap.spec.id));
    std::vector<std::string> heads(shown.size());
    if (std::set<std::string>(groups.begin(), groups.end()).size() < 2) return heads;
    for (std::size_t i = 0; i < shown.size(); ++i) {
        if (i > 0 && groups[i] == groups[i - 1]) continue;
        const auto root = std::find_if(shown.begin(), shown.end(), [&](const cluster::Snapshot& s) {return s.spec.id == groups[i];});
        heads[i] = groups[i].empty() ? std::string("Annexes") : root == shown.end() ? groups[i] : root->spec.global ? std::string("global") : root->spec.name;
    }
    return heads;
}
