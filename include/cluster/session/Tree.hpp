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
##  @file Tree.hpp

File Description:
##  The trees of sessions: their kinds (global, sub-global, sub-session,
##  annex), their parents, the migration of the sessions made before
##  them and the communication policy (who may act on whom)
\**************************************************************/

#ifndef TREE_H
    #define TREE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* project */
    #include "../base/Types.hpp"              // cluster::SessionSpec, cluster::Json

    /* type */
    #include <optional>                       // std::optional
    #include <string>                         // std::string
    #include <vector>                         // std::vector
    #include <map>                            // std::map
    #include <set>                            // std::set

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

enum class SessionKind {Global, SubGlobal, SubSession, Annex};

// who may act on whom, the strictest first (each level adds to the one before)
enum class SessionPolicy {ParentChildStrict, ParentChild, Siblings, AllLevels, CrossTree};

// what an annex may reach besides itself (a policy cross-tree: everything)
enum class AnnexReach {None, Globals, SubGlobals};

// the kind of a call on another session: an action (send, read, spawn, close, set...), a message to its parent of its own, the answer to a
// message it got from it, a report / callback of a child to its parent
enum class TreeCall {Act, Message, Answer, Report};

struct TreeNode {
    std::string id;
    cluster::SessionKind kind = cluster::SessionKind::Annex;
    std::string parent;             // its parent ("": a global - a root - or an annex)
};

using Forest = std::map<std::string, cluster::TreeNode>;

struct TreeVerdict {
    bool ok = true;
    std::string why;                // refused: why, the policy named
};

// A row of the lists of the interfaces: a session, the group it is drawn in, how deep in its tree
struct TreeRow {
    std::string id;
    std::string group;              // the global of its tree, "": the annexes (and a session no tree holds)
    int depth = 0;                  // its global: 0, its children: 1...
};

// The view preferences shared by the sessions of one kind (the palette: the sections of the side panel, the pinned item folded): changed on
// one session, every session of its kind follows; the work of a session (model, mode, permissions, folder, keep warm...) stays its own
struct KindView {
    std::set<std::string> panels;   // the sections of the side panel shown
    bool pinFolded = false;         // the pinned item collapsed
};

using KindViews = std::map<std::string, cluster::KindView>;

// How the kind of a session is shown (3.5.0): an icon before its name in the lists, a badge in the header of the session; one table for every
// interface (terminal, window, web / phone), its colours never the ones of the status dots (ok / warn / error / busy) nor of the origins
struct KindStyle {
    std::string icon;               // one cell
    std::string label;              // root | global | sub-global | sub-session | annex
    int r = 0;                      // its colour
    int g = 0;
    int b = 0;
};   // by kind name (global, sub-global, sub-session, annex)

//----------------------------------------------------------------//
/* FUNCTION */

/* names */
_cold _nodiscard std::string kind_name(const cluster::SessionKind kind);                   // global | sub-global | sub-session | annex
_cold _nodiscard std::optional<cluster::SessionKind> kind_parse(const std::string& text);    // also "session" / "neutral": annex
_cold _nodiscard std::string policy_name(const cluster::SessionPolicy policy);
_cold _nodiscard std::optional<cluster::SessionPolicy> policy_parse(const std::string& text);
_cold _nodiscard std::string annex_reach_name(const cluster::AnnexReach reach);             // none | globals | sub-globals
_cold _nodiscard std::optional<cluster::AnnexReach> annex_reach_parse(const std::string& text);

/* the forest */
_cold _nodiscard cluster::SessionKind kind_of(const cluster::SessionSpec& spec);            // its kind (an old spec: from global / lead)
_cold _nodiscard cluster::KindStyle kind_style(const cluster::SessionSpec& spec);           // its icon, label, colour (root: the primary global)
_cold _nodiscard cluster::Json kind_style_json(const cluster::SessionSpec& spec);           // {icon, label, color: "#rrggbb"} for the web
_cold _nodiscard cluster::Forest tree_forest(const std::vector<cluster::SessionSpec>& specs);
_cold _nodiscard std::string tree_root(const cluster::Forest& forest, const std::string& id);    // the global of its tree ("": an annex, unknown)
_cold _nodiscard int tree_depth(const cluster::Forest& forest, const std::string& id);           // a global: 0, its children: 1...
_cold _nodiscard std::vector<std::string> tree_children(const cluster::Forest& forest, const std::string& id);
_cold _nodiscard bool tree_under(const cluster::Forest& forest, const std::string& id, const std::string& ancestor); // a descendant of it
_nodiscard inline bool kind_has_children(const cluster::SessionKind kind) {return kind == cluster::SessionKind::Global || kind == cluster::SessionKind::SubGlobal;};

// the order of the lists: each tree (the globals in the order given, the primary first when it comes first: the global, then its sessions
// depth first, the order given kept between siblings), then the annexes, the neutral ones (in neutral: their scratch folder) last
_cold _nodiscard std::vector<cluster::TreeRow> tree_rows(const cluster::Forest& forest, const std::vector<std::string>& order,
    const std::set<std::string>& neutral = {});

// a kind under a parent: "" allowed, else why not (self: the session moved, never under itself or its own descendants)
_cold _nodiscard std::string tree_parent_error(const cluster::Forest& forest, const cluster::SessionKind kind, const std::string& parent,
    const std::string& self = "");

// may the session caller do a call on the session target under the policy (the user: never asked here, always allowed)
_cold _nodiscard cluster::TreeVerdict tree_allows(const cluster::Forest& forest, const cluster::SessionPolicy policy, const cluster::AnnexReach reach,
    const std::string& caller, const std::string& target, const cluster::TreeCall call = cluster::TreeCall::Act);

// the sessions made before the trees (no kind): a global stays one, a lead a sub-global of the primary global, one spawned by a known
// session its child (a session that has no children: the parent of it), the others sub-sessions of the primary (no primary: annexes);
// spawners: session -> the session that spawned it (its tasks). Returns how many were placed
_cold std::size_t tree_migrate(std::vector<cluster::SessionSpec>& specs, const std::map<std::string, std::string>& spawners, const std::string& primary);

/* the view of each kind */
// a state before 3.1.0 (a view per session): for each kind, the view of its most recently used session (its last use, then its last
// request, then the newest made; the first one given on a tie)
_cold _nodiscard cluster::KindViews kind_views_migrate(const std::vector<cluster::SessionSpec>& specs);
// the specs given the view of their kind (a kind without one: kept as they are); returns how many changed
_cold std::size_t kind_views_apply(std::vector<cluster::SessionSpec>& specs, const cluster::KindViews& views);
_cold _nodiscard cluster::Json kind_views_json(const cluster::KindViews& views);   // state.json: {kind: {panels, pin_folded}}
_cold _nodiscard cluster::KindViews kind_views_parse(const cluster::Json& json);   // an item of another shape left out

} // namespace end
#endif /* TREE_H */
