/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 07/12/2026 by @author Tsukini

File Name:
##  @file Tree.cpp

File Description:
##  The trees of sessions and the communication policy (see Tree.hpp)
\**************************************************************/

#include "cluster/session/Tree.hpp"
#include <functional>
#include <algorithm>
#include <cctype>
#include <tuple>
#include <cstdio>

//----------------------------------------------------------------//
/* TOOLS */

_cold static std::string clean_(const std::string& text)
{
    // lower case, trimmed, "_" / " " read as "-" (parent_child, Sub Global)
    std::string out;
    for (const char c: text) {
        if (c == ' ' || c == '\t') {
            if (!out.empty()) out += '-';
            continue;
        }
        out += c == '_' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    return out;
}

_cold static const cluster::TreeNode* node_(const cluster::Forest& forest, const std::string& id)
{
    const auto found = forest.find(id);
    return found == forest.end() ? nullptr : &found->second;
}

//----------------------------------------------------------------//
/* NAMES */

_cold std::string cluster::kind_name(const cluster::SessionKind kind)
{
    switch (kind) {
        case cluster::SessionKind::Global: return "global";
        case cluster::SessionKind::SubGlobal: return "sub-global";
        case cluster::SessionKind::SubSession: return "sub-session";
        default: return "annex";
    }
}

_cold std::optional<cluster::SessionKind> cluster::kind_parse(const std::string& text)
{
    const std::string name = clean_(text);
    if (name == "global") return cluster::SessionKind::Global;
    if (name == "sub-global" || name == "subglobal" || name == "lead") return cluster::SessionKind::SubGlobal;
    if (name == "sub-session" || name == "subsession" || name == "sub" || name == "worker") return cluster::SessionKind::SubSession;
    if (name == "annex" || name == "session" || name == "neutral") return cluster::SessionKind::Annex;
    return std::nullopt;
}

_cold std::string cluster::policy_name(const cluster::SessionPolicy policy)
{
    switch (policy) {
        case cluster::SessionPolicy::ParentChildStrict: return "parent-child-strict";
        case cluster::SessionPolicy::Siblings: return "siblings";
        case cluster::SessionPolicy::AllLevels: return "all-levels";
        case cluster::SessionPolicy::CrossTree: return "cross-tree";
        default: return "parent-child";
    }
}

_cold std::optional<cluster::SessionPolicy> cluster::policy_parse(const std::string& text)
{
    const std::string name = clean_(text);
    if (name == "parent-child-strict" || name == "strict") return cluster::SessionPolicy::ParentChildStrict;
    if (name == "parent-child") return cluster::SessionPolicy::ParentChild;
    if (name == "siblings") return cluster::SessionPolicy::Siblings;
    if (name == "all-levels" || name == "tree") return cluster::SessionPolicy::AllLevels;
    if (name == "cross-tree" || name == "all") return cluster::SessionPolicy::CrossTree;
    return std::nullopt;
}

_cold std::string cluster::annex_reach_name(const cluster::AnnexReach reach)
{
    switch (reach) {
        case cluster::AnnexReach::Globals: return "globals";
        case cluster::AnnexReach::SubGlobals: return "sub-globals";
        default: return "none";
    }
}

_cold std::optional<cluster::AnnexReach> cluster::annex_reach_parse(const std::string& text)
{
    const std::string name = clean_(text);
    if (name == "none" || name == "off") return cluster::AnnexReach::None;
    if (name == "globals" || name == "global") return cluster::AnnexReach::Globals;
    if (name == "sub-globals" || name == "globals-+-sub-globals" || name == "globals+sub-globals") return cluster::AnnexReach::SubGlobals;
    return std::nullopt;
}

//----------------------------------------------------------------//
/* FOREST */

_cold cluster::SessionKind cluster::kind_of(const cluster::SessionSpec& spec)
{
    if (const std::optional<cluster::SessionKind> kind = cluster::kind_parse(spec.kind)) return *kind;
    if (spec.global) return cluster::SessionKind::Global;
    return spec.lead.empty() ? cluster::SessionKind::SubSession : cluster::SessionKind::SubGlobal;
}

_cold cluster::KindStyle cluster::kind_style(const cluster::SessionSpec& spec)
{
    // root: the global session of xcluster (id "g"); a global of another tree, the kinds under it, an annex
    if (spec.id == "g") return {"◆", "root", 229, 192, 123};
    switch (cluster::kind_of(spec)) {
        case cluster::SessionKind::Global: return {"◈", "global", 86, 182, 194};
        case cluster::SessionKind::SubGlobal: return {"◇", "sub-global", 97, 175, 239};
        case cluster::SessionKind::SubSession: return {"▹", "sub-session", 150, 160, 180};
        default: return {"◌", "annex", 205, 160, 110};
    }
}

_cold cluster::Json cluster::kind_style_json(const cluster::SessionSpec& spec)
{
    const cluster::KindStyle style = cluster::kind_style(spec);
    char color[8] = {};
    (void)std::snprintf(color, sizeof(color), "#%02x%02x%02x", style.r & 0xff, style.g & 0xff, style.b & 0xff);
    return {{"icon", style.icon}, {"label", style.label}, {"color", color}};
}

_cold cluster::Forest cluster::tree_forest(const std::vector<cluster::SessionSpec>& specs)
{
    cluster::Forest forest;
    for (const cluster::SessionSpec& spec: specs)
        forest[spec.id] = {spec.id, cluster::kind_of(spec), spec.parent};
    return forest;
}

_cold std::string cluster::tree_root(const cluster::Forest& forest, const std::string& id)
{
    const cluster::TreeNode* at = node_(forest, id);
    for (int step = 0; at != nullptr && step < 256; ++step) { // a loop in a broken state: never followed forever
        if (at->kind == cluster::SessionKind::Global) return at->id;
        if (at->kind == cluster::SessionKind::Annex || at->parent.empty()) return "";
        at = node_(forest, at->parent);
    }
    return "";
}

_cold int cluster::tree_depth(const cluster::Forest& forest, const std::string& id)
{
    int depth = 0;
    const cluster::TreeNode* at = node_(forest, id);
    for (; at != nullptr && !at->parent.empty() && depth < 256; ++depth)
        at = node_(forest, at->parent);
    return depth;
}

_cold std::vector<std::string> cluster::tree_children(const cluster::Forest& forest, const std::string& id)
{
    std::vector<std::string> out;
    for (const auto &[child, node]: forest)
        if (node.parent == id && !id.empty()) out.push_back(child);
    return out;
}

_cold std::vector<cluster::TreeRow> cluster::tree_rows(const cluster::Forest& forest, const std::vector<std::string>& order, const std::set<std::string>& neutral)
{
    std::vector<cluster::TreeRow> rows;
    std::set<std::string> placed;
    std::map<std::string, std::vector<std::string>> kids; // a parent -> its children, in the order given
    for (const std::string& id: order)
        if (const cluster::TreeNode* at = node_(forest, id); at != nullptr && !at->parent.empty()) kids[at->parent].push_back(id);
    const std::function<void(const std::string&, const std::string&, const int)> walk = [&](const std::string& id, const std::string& group, const int depth) {
        if (depth > 256 || !placed.insert(id).second) return;
        rows.push_back({id, group, depth});
        for (const std::string& kid: kids[id])
            walk(kid, group, depth + 1);
    };
    for (const std::string& id: order)
        if (const cluster::TreeNode* at = node_(forest, id); at != nullptr && at->kind == cluster::SessionKind::Global) walk(id, id, 0);
    for (const bool last: {false, true}) // the annexes (with a session whose tree is gone), the neutral ones at the end
        for (const std::string& id: order)
            if (neutral.contains(id) == last && placed.insert(id).second) rows.push_back({id, "", 0});
    return rows;
}

_cold bool cluster::tree_under(const cluster::Forest& forest, const std::string& id, const std::string& ancestor)
{
    const cluster::TreeNode* at = node_(forest, id);
    for (int step = 0; at != nullptr && !at->parent.empty() && step < 256; ++step) {
        if (at->parent == ancestor) return true;
        at = node_(forest, at->parent);
    }
    return false;
}

_cold std::string cluster::tree_parent_error(const cluster::Forest& forest, const cluster::SessionKind kind, const std::string& parent, const std::string& self)
{
    if (kind == cluster::SessionKind::Global) return parent.empty() ? "" : "a global session is the root of its tree: it has no parent";
    if (kind == cluster::SessionKind::Annex) return parent.empty() ? "" : "an annex session is independent: it has no parent";
    const std::string what = cluster::kind_name(kind);
    if (parent.empty()) return "a " + what + " needs a parent (a global or a sub-global)";
    const cluster::TreeNode* above = node_(forest, parent);
    if (above == nullptr) return "no session " + parent + " to be the parent of a " + what;
    if (!cluster::kind_has_children(above->kind)) return parent + " is a " + cluster::kind_name(above->kind) + ": only a global or a sub-global has children";
    if (!self.empty() && (parent == self || cluster::tree_under(forest, parent, self))) return "a session is never put under itself or its own children";
    return "";
}

_cold cluster::TreeVerdict cluster::tree_allows(const cluster::Forest& forest, const cluster::SessionPolicy policy, const cluster::AnnexReach reach,
    const std::string& caller, const std::string& target, const cluster::TreeCall call)
{
    const std::string named = " (session policy " + cluster::policy_name(policy) + ": [sessions] session_policy in the settings)";
    if (caller == target) return {};
    const cluster::TreeNode* from = node_(forest, caller);
    const cluster::TreeNode* to = node_(forest, target);
    if (from == nullptr) return {false, "no session " + caller};
    if (to == nullptr) return {false, "no session " + target};
    if (policy == cluster::SessionPolicy::CrossTree) return {};
    if (from->kind == cluster::SessionKind::Annex) { // an annex: what annex_to_global opens, nothing else
        const bool global = to->kind == cluster::SessionKind::Global;
        const bool lead = to->kind == cluster::SessionKind::SubGlobal;
        if ((reach == cluster::AnnexReach::Globals && global) || (reach == cluster::AnnexReach::SubGlobals && (global || lead))) return {};
        return {false, "not allowed: the annex session " + caller + " reaches " + (reach == cluster::AnnexReach::None ? std::string("no other session")
            : reach == cluster::AnnexReach::Globals ? std::string("the global sessions only") : std::string("the global and sub-global sessions only"))
            + " ([sessions] annex_to_global: " + cluster::annex_reach_name(reach) + ")" + named};
    }
    if (to->kind == cluster::SessionKind::Annex) return {false, "not allowed: " + target + " is an annex session, outside every tree" + named};
    if (cluster::tree_root(forest, caller) != cluster::tree_root(forest, target))
        return {false, "not allowed: " + target + " is in another tree (" + (cluster::tree_root(forest, target).empty() ? "none" : cluster::tree_root(forest, target)) + ")" + named};
    if (to->parent == caller) return {}; // a parent on its child: every policy
    if (from->parent == target && call != cluster::TreeCall::Act) { // a child to its parent: its answers and reports always; a message of its own except strict
        if (call != cluster::TreeCall::Message || policy != cluster::SessionPolicy::ParentChildStrict) return {};
        return {false, "not allowed: " + caller + " answers its parent " + target + " (a message received, its reports) but never writes to it first" + named};
    }
    if (policy == cluster::SessionPolicy::AllLevels) return {};
    if (policy == cluster::SessionPolicy::Siblings && cluster::tree_depth(forest, caller) == cluster::tree_depth(forest, target)) return {};
    const std::string scope = policy == cluster::SessionPolicy::Siblings ? "its own children and the sessions of its depth in its tree" : "its own children";
    return {false, "not allowed: " + caller + " acts on " + scope + " only, " + target + " is not one of them" + named};
}

_cold std::size_t cluster::tree_migrate(std::vector<cluster::SessionSpec>& specs, const std::map<std::string, std::string>& spawners, const std::string& primary)
{
    std::size_t placed = 0;
    const bool hasPrimary = !primary.empty() && std::any_of(specs.begin(), specs.end(), [&primary](const cluster::SessionSpec& s) {return s.id == primary;});
    const std::function<cluster::SessionSpec*(const std::string&)> find = [&specs](const std::string& id) -> cluster::SessionSpec* {
        const auto found = std::find_if(specs.begin(), specs.end(), [&id](const cluster::SessionSpec& s) {return s.id == id;});
        return found == specs.end() ? nullptr : &*found;
    };
    const std::function<void(cluster::SessionSpec&, cluster::SessionKind, const std::string&)> place = [&placed](cluster::SessionSpec& spec,
        const cluster::SessionKind kind, const std::string& parent) {
        spec.kind = cluster::kind_name(kind);
        spec.parent = parent;
        ++placed;
    };
    // the globals and the leads first: the others go under them
    for (cluster::SessionSpec& spec: specs) {
        if (!spec.kind.empty() && cluster::kind_parse(spec.kind)) continue;
        if (spec.global || spec.id == primary) place(spec, cluster::SessionKind::Global, "");
        else if (!spec.lead.empty()) {
            if (hasPrimary) place(spec, cluster::SessionKind::SubGlobal, primary);
            else place(spec, cluster::SessionKind::Annex, "");
        }
    }
    const std::function<std::string(const std::string&)> under = [&](const std::string& id) { // the parent of a session spawned by another one
        const auto by = spawners.find(id);
        const cluster::SessionSpec* spawner = by == spawners.end() ? nullptr : find(by->second);
        if (spawner == nullptr || spawner->id == id) return hasPrimary ? primary : std::string();
        const cluster::SessionKind kind = cluster::kind_of(*spawner);
        if (cluster::kind_has_children(kind)) return spawner->id;
        if (!spawner->parent.empty() && find(spawner->parent)) return spawner->parent; // a sub-session has no children: the parent of it
        return hasPrimary ? primary : std::string();
    };
    for (cluster::SessionSpec& spec: specs) {
        if (!spec.kind.empty() && cluster::kind_parse(spec.kind)) continue;
        const std::string parent = under(spec.id);
        if (parent.empty()) place(spec, cluster::SessionKind::Annex, "");
        else place(spec, cluster::SessionKind::SubSession, parent);
    }
    // a parent gone (closed, lost): its children under the primary (none: annexes); a kind against the rules: put right
    for (int pass = 0; pass < 2; ++pass) {
        const cluster::Forest forest = cluster::tree_forest(specs);
        for (cluster::SessionSpec& spec: specs) {
            const cluster::SessionKind kind = cluster::kind_of(spec);
            if (cluster::tree_parent_error(forest, kind, spec.parent, spec.id).empty()) continue;
            if (kind == cluster::SessionKind::Global || kind == cluster::SessionKind::Annex) place(spec, kind, "");
            else if (hasPrimary && spec.id != primary) place(spec, kind, primary);
            else place(spec, cluster::SessionKind::Annex, "");
        }
    }
    return placed;
}

/* the view of each kind */
_cold cluster::KindViews cluster::kind_views_migrate(const std::vector<cluster::SessionSpec>& specs)
{
    cluster::KindViews views;
    std::map<std::string, std::tuple<std::int64_t, std::int64_t, std::int64_t>> newest; // by kind: when the session its view comes from was used
    for (const cluster::SessionSpec& spec: specs) {
        const std::string kind = cluster::kind_name(cluster::kind_of(spec));
        const std::tuple<std::int64_t, std::int64_t, std::int64_t> used = {spec.usedAt, spec.cachedAt, spec.created};
        if (views.contains(kind) && used <= newest[kind]) continue;
        views[kind] = {spec.panels, spec.pinFolded};
        newest[kind] = used;
    }
    return views;
}

_cold std::size_t cluster::kind_views_apply(std::vector<cluster::SessionSpec>& specs, const cluster::KindViews& views)
{
    std::size_t changed = 0;
    for (cluster::SessionSpec& spec: specs) {
        const cluster::KindViews::const_iterator view = views.find(cluster::kind_name(cluster::kind_of(spec)));
        if (view == views.end() || (spec.panels == view->second.panels && spec.pinFolded == view->second.pinFolded)) continue;
        spec.panels = view->second.panels;
        spec.pinFolded = view->second.pinFolded;
        ++changed;
    }
    return changed;
}

_cold cluster::Json cluster::kind_views_json(const cluster::KindViews& views)
{
    cluster::Json json = cluster::Json::object();
    for (const auto &[kind, view]: views)
        json[kind] = {{"panels", view.panels}, {"pin_folded", view.pinFolded}};
    return json;
}

_cold cluster::KindViews cluster::kind_views_parse(const cluster::Json& json)
{
    cluster::KindViews views;
    if (!json.is_object()) return views;
    for (const auto &[kind, view]: json.items()) {
        if (!view.is_object() || !cluster::kind_parse(kind)) continue;
        cluster::KindView parsed;
        if (view.contains("panels") && view["panels"].is_array())
            for (const cluster::Json& panel: view["panels"])
                if (panel.is_string()) parsed.panels.insert(panel.get<std::string>());
        parsed.pinFolded = view.contains("pin_folded") && view["pin_folded"].is_boolean() && view["pin_folded"].get<bool>();
        views[cluster::kind_name(*cluster::kind_parse(kind))] = parsed;
    }
    return views;
}
