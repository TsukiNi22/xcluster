/**************************************************************\
Edition:
##  @date 07/12/2026 by @author Tsukini

File Name:
##  @file session_tree.cpp

File Description:
##  Unit test of the session trees (cluster::tree_*: the kinds, the
##  parents, the communication policies, the migration of a state
##  before 3.0.0). No framework: exit code 0 = ok.
\**************************************************************/

#define _Attribute

#include <utils/utils.hpp>
#include "cluster/session/Tree.hpp"
#include <functional>
#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <set>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL line " << line << ": " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static cluster::SessionSpec spec(const std::string& id, const std::string& kind, const std::string& parent)
{
    cluster::SessionSpec s;
    s.id = id;
    s.kind = kind;
    s.parent = parent;
    return s;
}

int main(void)
{
    using cluster::SessionKind;
    using cluster::SessionPolicy;
    using cluster::AnnexReach;
    using cluster::TreeCall;
    {
        // the names, read back; the old words
        for (const SessionKind kind: {SessionKind::Global, SessionKind::SubGlobal, SessionKind::SubSession, SessionKind::Annex})
            CHECK(cluster::kind_parse(cluster::kind_name(kind)) == kind);
        CHECK(cluster::kind_parse("session") == SessionKind::Annex);
        CHECK(cluster::kind_parse("neutral") == SessionKind::Annex);
        CHECK(!cluster::kind_parse("boss"));
        for (const SessionPolicy policy: {SessionPolicy::ParentChildStrict, SessionPolicy::ParentChild, SessionPolicy::Siblings, SessionPolicy::AllLevels, SessionPolicy::CrossTree})
            CHECK(cluster::policy_parse(cluster::policy_name(policy)) == policy);
        CHECK(cluster::policy_name(SessionPolicy::ParentChild) == "parent-child");
        CHECK(!cluster::policy_parse("anything"));
        for (const AnnexReach reach: {AnnexReach::None, AnnexReach::Globals, AnnexReach::SubGlobals})
            CHECK(cluster::annex_reach_parse(cluster::annex_reach_name(reach)) == reach);
        // an old spec: its kind from global / lead
        cluster::SessionSpec old;
        old.global = true;
        CHECK(cluster::kind_of(old) == SessionKind::Global);
        old.global = false;
        old.lead = "web";
        CHECK(cluster::kind_of(old) == SessionKind::SubGlobal);
        old.lead.clear();
        CHECK(cluster::kind_of(old) == SessionKind::SubSession);
    }
    // two trees and two annexes: g > l1 > (l2 > w3), w1, w2; g > w4; h > w5; a1, a2
    const std::vector<cluster::SessionSpec> specs = {spec("g", "global", ""), spec("l1", "sub-global", "g"), spec("l2", "sub-global", "l1"), spec("w1", "sub-session", "l1"),
        spec("w2", "sub-session", "l1"), spec("w3", "sub-session", "l2"), spec("w4", "sub-session", "g"), spec("h", "global", ""), spec("w5", "sub-session", "h"),
        spec("a1", "annex", ""), spec("a2", "annex", "")};
    const cluster::Forest forest = cluster::tree_forest(specs);
    {
        CHECK(cluster::tree_root(forest, "w3") == "g");
        CHECK(cluster::tree_root(forest, "w5") == "h");
        CHECK(cluster::tree_root(forest, "a1").empty());
        CHECK(cluster::tree_depth(forest, "g") == 0);
        CHECK(cluster::tree_depth(forest, "w1") == 2);
        CHECK(cluster::tree_depth(forest, "w4") == 1);
        CHECK(cluster::tree_depth(forest, "w3") == 3);
        CHECK(cluster::tree_children(forest, "l1") == std::vector<std::string>({"l2", "w1", "w2"}));
        CHECK(cluster::tree_under(forest, "w3", "g"));
        CHECK(!cluster::tree_under(forest, "w5", "g"));
        // the parents a kind may have
        CHECK(cluster::tree_parent_error(forest, SessionKind::SubSession, "l1").empty());
        CHECK(cluster::tree_parent_error(forest, SessionKind::SubGlobal, "g").empty());
        CHECK(!cluster::tree_parent_error(forest, SessionKind::SubSession, "w1").empty());     // a sub-session has no children
        CHECK(!cluster::tree_parent_error(forest, SessionKind::SubSession, "a1").empty());     // nor an annex
        CHECK(!cluster::tree_parent_error(forest, SessionKind::SubSession, "").empty());       // needs one
        CHECK(!cluster::tree_parent_error(forest, SessionKind::SubGlobal, "nobody").empty());
        CHECK(!cluster::tree_parent_error(forest, SessionKind::Global, "g").empty());          // a root
        CHECK(!cluster::tree_parent_error(forest, SessionKind::Annex, "g").empty());
        CHECK(!cluster::tree_parent_error(forest, SessionKind::SubGlobal, "l2", "l1").empty()); // never under its own child
        CHECK(!cluster::tree_parent_error(forest, SessionKind::SubGlobal, "l1", "l1").empty());
    }
    {
        // the policy matrix: every pair of the forest, every policy, every call, against the rules written once more here
        const std::vector<SessionPolicy> policies = {SessionPolicy::ParentChildStrict, SessionPolicy::ParentChild, SessionPolicy::Siblings, SessionPolicy::AllLevels,
            SessionPolicy::CrossTree};
        const std::vector<TreeCall> calls = {TreeCall::Act, TreeCall::Message, TreeCall::Answer, TreeCall::Report};
        const std::function<bool(SessionPolicy, AnnexReach, const std::string&, const std::string&, TreeCall)> expected = [&](SessionPolicy policy, AnnexReach reach,
            const std::string& from, const std::string& to, TreeCall call) {
            if (from == to || policy == SessionPolicy::CrossTree) return true;
            const cluster::TreeNode& a = forest.at(from);
            const cluster::TreeNode& b = forest.at(to);
            if (a.kind == SessionKind::Annex)
                return (reach == AnnexReach::Globals && b.kind == SessionKind::Global) || (reach == AnnexReach::SubGlobals && (b.kind == SessionKind::Global || b.kind == SessionKind::SubGlobal));
            if (b.kind == SessionKind::Annex || cluster::tree_root(forest, from) != cluster::tree_root(forest, to)) return false;
            if (b.parent == from) return true;
            if (a.parent == to && call != TreeCall::Act) return call != TreeCall::Message || policy != SessionPolicy::ParentChildStrict;
            if (policy == SessionPolicy::AllLevels) return true;
            return policy == SessionPolicy::Siblings && cluster::tree_depth(forest, from) == cluster::tree_depth(forest, to);
        };
        std::size_t cases = 0;
        for (const SessionPolicy policy: policies)
            for (const AnnexReach reach: {AnnexReach::None, AnnexReach::Globals, AnnexReach::SubGlobals})
                for (const cluster::SessionSpec& from: specs)
                    for (const cluster::SessionSpec& to: specs)
                        for (const TreeCall call: calls) {
                            const cluster::TreeVerdict verdict = cluster::tree_allows(forest, policy, reach, from.id, to.id, call);
                            const bool wanted = expected(policy, reach, from.id, to.id, call);
                            ++cases;
                            check(verdict.ok == wanted, cluster::policy_name(policy) + " " + cluster::annex_reach_name(reach) + " " + from.id + " -> " + to.id + " call "
                                + std::to_string(static_cast<int>(call)) + (verdict.ok ? " allowed" : " refused: " + verdict.why), __LINE__);
                            if (!verdict.ok) check(verdict.why.find(cluster::policy_name(policy)) != std::string::npos, "the refusal names the policy: " + verdict.why, __LINE__);
                        }
        CHECK(cases == 5 * 3 * 11 * 11 * 4);
        // a few of them by name, as the spec says them
        CHECK(cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "l1", "w1").ok);                       // parent -> child
        CHECK(!cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "w1", "l1").ok);                      // child -> parent: an action, no
        CHECK(cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "w1", "l1", TreeCall::Message).ok);    // its message: yes
        CHECK(!cluster::tree_allows(forest, SessionPolicy::ParentChildStrict, AnnexReach::None, "w1", "l1", TreeCall::Message).ok); // strict: never first
        CHECK(cluster::tree_allows(forest, SessionPolicy::ParentChildStrict, AnnexReach::None, "w1", "l1", TreeCall::Answer).ok);
        CHECK(cluster::tree_allows(forest, SessionPolicy::ParentChildStrict, AnnexReach::None, "w1", "l1", TreeCall::Report).ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "g", "w1").ok);                       // a grandchild: not at this level
        CHECK(!cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "w1", "w2").ok);
        CHECK(cluster::tree_allows(forest, SessionPolicy::Siblings, AnnexReach::None, "w1", "w2").ok);                          // siblings
        CHECK(cluster::tree_allows(forest, SessionPolicy::Siblings, AnnexReach::None, "w4", "l1").ok);                          // same depth, other parent: cousins
        CHECK(!cluster::tree_allows(forest, SessionPolicy::Siblings, AnnexReach::None, "w1", "w5").ok);                         // another tree
        CHECK(!cluster::tree_allows(forest, SessionPolicy::Siblings, AnnexReach::None, "w1", "w3").ok);
        CHECK(cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::None, "w3", "g").ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::None, "g", "h").ok);                          // trees isolated
        CHECK(cluster::tree_allows(forest, SessionPolicy::CrossTree, AnnexReach::None, "g", "h").ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::None, "a1", "g").ok);                         // an annex: none
        CHECK(cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::Globals, "a1", "h").ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::Globals, "a1", "l1").ok);
        CHECK(cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::SubGlobals, "a1", "l2").ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::SubGlobals, "a1", "w1").ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::SubGlobals, "a1", "a2").ok);
        CHECK(!cluster::tree_allows(forest, SessionPolicy::AllLevels, AnnexReach::None, "g", "a1").ok);                         // nobody acts on an annex
        CHECK(!cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "g", "ghost").ok);
        CHECK(cluster::tree_allows(forest, SessionPolicy::ParentChild, AnnexReach::None, "w1", "w1").ok);                       // itself
    }
    {
        // the migration of a state before 3.0.0: the globals, the leads under the primary, the spawned under their spawner, the rest under the primary
        cluster::SessionSpec g = spec("g", "", "");
        g.global = true;
        cluster::SessionSpec lead = spec("s1", "", "");
        lead.lead = "web";
        std::vector<cluster::SessionSpec> old = {g, lead, spec("s2", "", ""), spec("s3", "", ""), spec("s4", "", ""), spec("s5", "", ""), spec("s6", "sub-session", "s1")};
        const std::map<std::string, std::string> spawners = {{"s3", "s1"}, {"s4", "s2"}, {"s5", "gone"}};
        CHECK(cluster::tree_migrate(old, spawners, "g") == 6);    // s6 placed already
        const cluster::Forest placed = cluster::tree_forest(old);
        CHECK(old[0].kind == "global" && old[0].parent.empty());
        CHECK(old[1].kind == "sub-global" && old[1].parent == "g");
        CHECK(old[2].kind == "sub-session" && old[2].parent == "g");
        CHECK(old[3].kind == "sub-session" && old[3].parent == "s1");      // spawned by the lead: its child
        CHECK(old[4].kind == "sub-session" && old[4].parent == "g");       // spawned by a sub-session: under that one's parent
        CHECK(old[5].kind == "sub-session" && old[5].parent == "g");       // its spawner gone
        CHECK(old[6].kind == "sub-session" && old[6].parent == "s1");      // kept
        for (const cluster::SessionSpec& s: old)
            CHECK(cluster::tree_parent_error(placed, cluster::kind_of(s), s.parent, s.id).empty());
        CHECK(cluster::tree_migrate(old, spawners, "g") == 0);    // run again: nothing to do
        // a parent lost (closed while xcluster was off): put right under the primary
        old[3].parent = "nobody";
        CHECK(cluster::tree_migrate(old, spawners, "g") == 1 && old[3].parent == "g");
        // no primary at all: annexes
        std::vector<cluster::SessionSpec> lonely = {spec("s1", "", ""), lead};
        lonely[1].id = "s2";
        (void)cluster::tree_migrate(lonely, {}, "g");
        CHECK(lonely[0].kind == "annex" && lonely[0].parent.empty());
        CHECK(lonely[1].kind == "annex" && lonely[1].parent.empty());
        // a cycle written by hand: broken
        std::vector<cluster::SessionSpec> cycle = {g, spec("s1", "sub-global", "s2"), spec("s2", "sub-global", "s1")};
        (void)cluster::tree_migrate(cycle, {}, "g");
        const cluster::Forest fixed = cluster::tree_forest(cycle);
        for (const cluster::SessionSpec& s: cycle)
            CHECK(cluster::tree_parent_error(fixed, cluster::kind_of(s), s.parent, s.id).empty());
        CHECK(cluster::tree_root(fixed, "s1") == "g" && cluster::tree_root(fixed, "s2") == "g");
    }
    {
        // the order of the lists: each tree depth first (the order given kept between siblings), the annexes last, the neutral ones at the end
        const std::vector<cluster::SessionSpec> listed = {spec("g", "global", ""), spec("a1", "annex", ""), spec("s1", "sub-global", "g"), spec("n1", "annex", ""),
            spec("s2", "sub-session", "s1"), spec("h", "global", ""), spec("s3", "sub-session", "g"), spec("s4", "sub-session", "h"), spec("a2", "annex", ""),
            spec("o1", "sub-session", "gone")};
        std::vector<std::string> order;
        for (const cluster::SessionSpec& s: listed)
            order.push_back(s.id);
        const std::vector<cluster::TreeRow> rows = cluster::tree_rows(cluster::tree_forest(listed), order, {"n1"});
        std::string got;
        for (const cluster::TreeRow& row: rows)
            got += row.id + "/" + row.group + "/" + std::to_string(row.depth) + " ";
        CHECK(got == "g/g/0 s1/g/1 s2/g/2 s3/g/1 h/h/0 s4/h/1 a1//0 a2//0 o1//0 n1//0 ");
        CHECK(rows.size() == listed.size());
        // no global: the annexes only, nothing lost
        CHECK(cluster::tree_rows(cluster::tree_forest({spec("a1", "annex", "")}), {"a1", "unknown"}).size() == 2);
    }
    {
        // the view of each kind: a state before 3.1.0 takes the one of the session of each kind used last (its use, then its last request,
        // then the newest), then every session of a kind gets it; a kind without a view keeps its sessions as they are
        const std::function<cluster::SessionSpec(const std::string&, const std::string&, const std::set<std::string>&, const std::int64_t,
            const std::int64_t, const std::int64_t)> used = [](const std::string& id, const std::string& kind, const std::set<std::string>& panels,
            const std::int64_t usedAt, const std::int64_t cachedAt, const std::int64_t created) {
            cluster::SessionSpec s = spec(id, kind, kind == "global" || kind == "annex" ? "" : "g");
            s.panels = panels;
            s.usedAt = usedAt;
            s.cachedAt = cachedAt;
            s.created = created;
            return s;
        };
        std::vector<cluster::SessionSpec> kinds = {used("g", "global", {"tokens"}, 5, 0, 1), used("s1", "sub-session", {"git"}, 10, 0, 1),
            used("s2", "sub-session", {"cost", "diff"}, 20, 0, 1), used("s3", "sub-session", {"files"}, 20, 0, 0), used("s4", "sub-global", {"tools"}, 0, 7, 1),
            used("s5", "sub-global", {"skills"}, 0, 3, 9), used("a1", "annex", {}, 0, 0, 2), used("a2", "annex", {"usage"}, 0, 0, 1)};
        kinds[0].pinFolded = true;
        cluster::KindViews views = cluster::kind_views_migrate(kinds);
        CHECK(views.size() == 4);
        CHECK(views["global"].panels == std::set<std::string>({"tokens"}) && views["global"].pinFolded);
        CHECK(views["sub-session"].panels == std::set<std::string>({"cost", "diff"}));    // s2: used last (s3 as late, made before it)
        CHECK(views["sub-global"].panels == std::set<std::string>({"tools"}));            // nothing used: its last request
        CHECK(views["annex"].panels.empty() && !views["annex"].pinFolded);                 // the newest made
        CHECK(cluster::kind_views_apply(kinds, views) == 4);                                // s1, s3, s5, a2
        CHECK(kinds[1].panels == kinds[2].panels && kinds[3].panels == kinds[2].panels && kinds[5].panels == std::set<std::string>({"tools"}));
        CHECK(kinds[0].panels == std::set<std::string>({"tokens"}) && kinds[0].pinFolded && !kinds[1].pinFolded);   // the other kinds untouched
        CHECK(cluster::kind_views_apply(kinds, views) == 0);                                // nothing more to do
        // a change on one kind reaches its sessions only
        views["sub-session"].panels.insert("git");
        views["sub-session"].pinFolded = true;
        CHECK(cluster::kind_views_apply(kinds, views) == 3);
        CHECK(kinds[1].panels.contains("git") && kinds[2].pinFolded && kinds[3].pinFolded && !kinds[4].panels.contains("git") && !kinds[6].pinFolded);
        // a kind without a view: its sessions kept
        std::vector<cluster::SessionSpec> lone = {used("x", "annex", {"files"}, 0, 0, 1)};
        CHECK(cluster::kind_views_apply(lone, {{"global", {{"tokens"}, true}}}) == 0 && lone[0].panels == std::set<std::string>({"files"}));
        // state.json: written and read back, an item of another shape left out
        const cluster::Json json = cluster::kind_views_json(views);
        const cluster::KindViews back = cluster::kind_views_parse(json);
        CHECK(back.size() == 4 && back.at("sub-session").panels == views["sub-session"].panels && back.at("sub-session").pinFolded && back.at("global").pinFolded);
        cluster::Json odd = json;
        odd["nonsense"] = {{"panels", {"git"}}};
        odd["annex"] = "not an object";
        odd["global"]["pin_folded"] = "yes";
        odd["global"]["panels"] = {"tokens", 3};
        const cluster::KindViews kept = cluster::kind_views_parse(odd);
        CHECK(kept.size() == 3 && !kept.contains("annex") && !kept.at("global").pinFolded && kept.at("global").panels == std::set<std::string>({"tokens"}));
        CHECK(cluster::kind_views_parse(cluster::Json::array()).empty());
        CHECK(cluster::kind_views_migrate({}).empty());
    }
    {
        // the kind shown (3.5.0): one icon, label and colour per kind, root for the global session of xcluster, all distinct
        const std::vector<cluster::SessionSpec> kinds = {spec("g", "global", ""), spec("g2", "global", ""), spec("l", "sub-global", "g"), spec("w", "sub-session", "l"),
            spec("a", "annex", "")};
        const std::vector<std::string> labels = {"root", "global", "sub-global", "sub-session", "annex"};
        std::set<std::string> icons;
        std::set<std::string> colors;
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            const cluster::Json style = cluster::kind_style_json(kinds[i]);
            CHECK(style.value("label", std::string()) == labels[i]);
            CHECK(style.value("color", std::string()).size() == 7 && style.value("color", std::string())[0] == '#');
            icons.insert(style.value("icon", std::string()));
            colors.insert(style.value("color", std::string()));
        }
        CHECK(icons.size() == kinds.size() && colors.size() == kinds.size());
    }
    if (failures == 0) std::cout << "session_tree: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
