/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Refs.cpp

File Description:
##  Actions of the front-ends: the ::names of sessions, their cards, the groups
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/app/StartMenu.hpp"
#include "cluster/session/External.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <ctime>
#include <cctype>
#include <regex>
#include <chrono>
#include <mutex>
#include <set>
#include "cluster/ui/actions/ActionsShared.hpp"

namespace cluster::actions_detail { // namespace start

_cold std::string session_name_(cluster::Manager& manager, const std::string& session)
{
    if (session.empty()) return "xcluster";
    const std::optional<cluster::Snapshot> snap = manager.snapshot(session);
    return snap ? snap->spec.name + " (" + session + ")" : session;
}

} // namespace end

_cold std::map<std::string, std::size_t> cluster::category_counts(const cluster::Taxonomy& taxonomy, const std::vector<cluster::SessionSpec>& specs)
{
    std::map<std::string, std::size_t> counts;
    std::set<std::string> tags;
    for (const cluster::SessionSpec& spec: specs) {
        tags.insert(spec.tags.begin(), spec.tags.end());
        if (spec.category.empty()) continue;
        for (const std::string& node: taxonomy.path(spec.category)) // itself and each node above it
            ++counts[node];
    }
    for (const std::string& node: taxonomy.nodes())
        if (!tags.contains(node)) counts.try_emplace(node, 0);
    return counts;
}

_cold std::map<std::string, std::size_t> cluster::category_counts(cluster::Manager& manager)
{
    std::vector<cluster::SessionSpec> specs;
    for (const cluster::Snapshot& s: manager.listLight(false))
        specs.push_back(s.spec);
    return cluster::category_counts(manager.taxonomy(), specs);
}

_cold std::map<std::string, std::size_t> cluster::label_counts(cluster::Manager& manager)
{
    // the categories and tags of the open sessions (how many have each) and the nodes of the taxonomy (0 when no session has it)
    std::map<std::string, std::size_t> counts;
    for (const std::string& node: manager.taxonomy().nodes())
        counts.try_emplace(node, 0);
    for (const cluster::Snapshot& s: manager.listLight(false)) {
        std::set<std::string> labels(s.spec.tags.begin(), s.spec.tags.end());
        if (!s.spec.category.empty()) labels.insert(s.spec.category);
        for (const std::string& label: labels)
            ++counts[label];
    }
    return counts;
}

_cold std::vector<cluster::SessionRef> cluster::session_refs(const std::string& text)
{
    // a name: letters (any of UTF-8), digits, - _ . ; it starts with a letter, a digit or _
    const std::function<bool(const unsigned char)> part = [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80;};
    std::vector<cluster::SessionRef> refs;
    for (std::size_t at = text.find("::"); at != std::string::npos; at = text.find("::", at + 1)) {
        if (at > 0) {
            const unsigned char before = static_cast<unsigned char>(text[at - 1]);
            if (std::isalnum(before) || before == '_' || before == ':' || before >= 0x80) continue; // inside a word (std::string, a:::b)
        }
        std::size_t end = at + 2;
        if (end >= text.size() || !(std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_' || static_cast<unsigned char>(text[end]) >= 0x80)) continue;
        while (end < text.size() && part(static_cast<unsigned char>(text[end])))
            ++end;
        while (end > at + 2 && (text[end - 1] == '.' || text[end - 1] == '-')) // the end of a sentence
            --end;
        const std::size_t named = end;
        if (text.compare(end, 2, " (") == 0) { // "::name (s12)" / "::name (g)": its id after it, in the same link (the punctuation after it left out)
            std::size_t close = end + 3;
            if (end + 2 < text.size() && text[end + 2] == 's')
                while (close < text.size() && std::isdigit(static_cast<unsigned char>(text[close])))
                    ++close;
            const bool id = end + 2 < text.size() && ((text[end + 2] == 's' && close > end + 3) || (text[end + 2] == 'g' && close == end + 3));
            if (id && close < text.size() && text[close] == ')') end = close + 1;
        }
        refs.push_back({at, end, text.substr(at + 2, named - at - 2)});
        at = end - 1;
    }
    return refs;
}

_cold std::optional<std::pair<std::string, bool>> cluster::session_ref_pick(const std::string& name, const std::vector<std::pair<std::string, std::string>>& open,
    const std::vector<std::pair<std::string, std::string>>& closed)
{
    const std::string wanted = cluster::lower(name);
    if (wanted.empty()) return std::nullopt;
    for (const auto &[id, title]: open)
        if (id == wanted || cluster::lower(title) == wanted || (wanted == "global" && id == GLOBAL_ID)) return std::make_pair(id, false);
    for (const auto &[id, title]: closed)
        if (id == wanted || cluster::lower(title) == wanted) return std::make_pair(id, true);
    return std::nullopt;
}

_cold std::optional<std::vector<std::string>> cluster::session_group(const cluster::Forest& forest, const std::string& from, const std::string& written)
{
    std::string group = cluster::lower(written);
    const bool all = group.starts_with(":");
    const bool others = !all && group.starts_with("-");
    if (all || others) group.erase(0, 1);
    if (group == "annexe" || group == "annexes" || group == "annexs") group = "annex";
    if (group.ends_with("s") && group != "annex") group.pop_back();        // ::sub-sessions, ::globals
    static const std::map<std::string, cluster::SessionKind> kinds = {{"sub-session", cluster::SessionKind::SubSession}, {"sub-global", cluster::SessionKind::SubGlobal},
        {"global", cluster::SessionKind::Global}, {"annex", cluster::SessionKind::Annex}, {"root", cluster::SessionKind::Global}, {"here", cluster::SessionKind::Annex}};
    const auto kind = kinds.find(group);
    if (kind == kinds.end()) return std::nullopt;
    const auto node = forest.find(from);
    const std::string parent = node == forest.end() ? std::string() : node->second.parent;
    const std::string root = cluster::tree_root(forest, from);
    std::vector<std::string> near;   // relative: under the chat or under its parent (those it may talk to)
    std::vector<std::string> every;
    for (const auto& [id, n]: forest) {
        const bool here = group == "here" ? id == from : group == "root" ? (n.kind == cluster::SessionKind::Global && n.parent.empty()) : n.kind == kind->second;
        if (!here) continue;
        every.push_back(id);
        bool close = false;
        if (group == "here") close = true;
        else if (group == "root") close = id == (root.empty() ? std::string(GLOBAL_ID) : root);
        else if (group == "global") close = id == root || id == from || id == parent;
        else if (group == "annex") close = node != forest.end() && node->second.kind == cluster::SessionKind::Global; // a global talks with the annexes
        else close = id != from && ((n.parent == from) || (!parent.empty() && n.parent == parent));
        if (close) near.push_back(id);
    }
    if (all) return every;
    if (!others) return near;
    std::vector<std::string> rest;
    for (const std::string& id: every)
        if (std::find(near.begin(), near.end(), id) == near.end() && id != from) rest.push_back(id);
    return rest;
}

_cold std::string cluster::session_groups_note(cluster::Manager& manager, const std::string& from, const std::string& text)
{
    // "::sub-session" in a prompt: the sessions it means said in a hidden line (their ids and names), the agent never guesses them
    if (text.find("::") == std::string::npos) return "";
    const cluster::Forest forest = manager.forest();
    std::map<std::string, std::string> names;
    for (const cluster::Snapshot& s: manager.listLight(true))
        names[s.spec.id] = s.spec.name;
    std::string note;
    std::set<std::string> seen;
    for (std::size_t at = text.find("::"); at != std::string::npos; at = text.find("::", at + 2)) {
        if (at > 0 && (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == ':')) continue;
        std::size_t end = at + 2;
        if (end < text.size() && (text[end] == ':' || text[end] == '-')) ++end;
        while (end < text.size() && (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '-'))
            ++end;
        const std::string word = text.substr(at + 2, end - at - 2);
        const std::optional<std::vector<std::string>> ids = cluster::session_group(forest, from, word);
        if (!ids || !seen.insert(cluster::lower(word)).second) continue;
        std::string list;
        for (const std::string& id: *ids)
            list += (list.empty() ? "" : ", ") + id + (names.contains(id) ? " (" + names[id] + ")" : std::string());
        note += (note.empty() ? "" : "\n") + std::string("::") + word + " = " + (list.empty() ? std::string("no session") : list);
    }
    return note.empty() ? note : "<xcluster-groups>The groups of sessions named in this message (relative to this chat; ::-x: the others, :::x: all):\n" + note
        + "</xcluster-groups>";
}

_cold cluster::SessionNames cluster::session_names(cluster::Manager& manager)
{
    // ids first, then the current names, then the former ones: an id or a name of now never taken by an old name of another
    cluster::SessionNames names;
    std::vector<cluster::SessionSpec> specs;
    for (const cluster::Snapshot& s: manager.listLight(true))
        specs.push_back(s.spec);
    for (const cluster::SessionSpec& spec: manager.trash())
        specs.push_back(spec);
    for (const cluster::SessionSpec& spec: specs)
        names.try_emplace(cluster::lower(spec.id), spec.id, spec.name);
    for (const cluster::SessionSpec& spec: specs)
        if (!spec.name.empty()) names.try_emplace(cluster::lower(spec.name), spec.id, spec.name);
    for (const cluster::SessionSpec& spec: specs)
        for (const std::string& former: spec.formerNames)
            names.try_emplace(cluster::lower(former), spec.id, spec.name);
    return names;
}

_cold static bool session_id_(const std::string& text, const std::size_t at, const std::size_t end)
{
    // s<digits> alone: not in a word, a path, a version or a flag (s4, s4: s4, s4. but not s4x, a/s4, -s4, v1.s4, s4.txt, s4-b)
    if (end - at < 2 || end - at > 6 || text[at] != 's') return false;
    for (std::size_t i = at + 1; i < end; ++i)
        if (!std::isdigit(static_cast<unsigned char>(text[i]))) return false;
    if (at > 0) {
        const unsigned char before = static_cast<unsigned char>(text[at - 1]);
        if (std::isalnum(before) || before >= 0x80 || std::string_view("_:./-\\@#$%=~").find(static_cast<char>(before)) != std::string_view::npos) return false;
    }
    if (end < text.size()) {
        const unsigned char after = static_cast<unsigned char>(text[end]);
        if (std::isalnum(after) || after >= 0x80 || after == '_' || after == '-' || after == '/' || after == '\\') return false;
        if ((after == '.' || after == ':') && end + 1 < text.size() && std::isalnum(static_cast<unsigned char>(text[end + 1]))) return false;
    }
    return true;
}

_cold std::string cluster::session_names_text(const std::string& text, const cluster::SessionNames& names)
{
    // a session written by its id (s4, ::s4) or by a name it had (::old-name): "::current-name (s4)", which the front-ends link; code
    // (`...`, ``` blocks) left as it is; "(s4)" left as it is (already beside its name)
    if (names.empty()) return text;
    std::string out;
    out.reserve(text.size() + 32);
    bool fenced = false;
    for (std::size_t start = 0; start <= text.size();) {
        const std::size_t stop = std::min(text.find('\n', start), text.size());
        const std::string line = text.substr(start, stop - start);
        if (cluster::trim(line).starts_with("```")) fenced = !fenced;
        if (fenced || cluster::trim(line).starts_with("```") || (line.find("::") == std::string::npos && line.find('s') == std::string::npos)) out += line;
        else {
            bool code = false;
            for (std::size_t i = 0; i < line.size();) {
                if (line[i] == '`') {
                    code = !code;
                    out += line[i++];
                    continue;
                }
                std::size_t from = i;
                const bool ref = !code && line.compare(i, 2, "::") == 0 && (i == 0 || !(std::isalnum(static_cast<unsigned char>(line[i - 1])) || line[i - 1] == ':'));
                if (ref) from = i + 2;
                std::size_t end = from;
                while (end < line.size() && (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '-' || line[end] == '_' || line[end] == '.'
                    || static_cast<unsigned char>(line[end]) >= 0x80))
                    ++end;
                while (end > from && (line[end - 1] == '.' || line[end - 1] == '-'))
                    --end;
                if (code || end == from || (!ref && i > 0 && (std::isalnum(static_cast<unsigned char>(line[i - 1])) || static_cast<unsigned char>(line[i - 1]) >= 0x80))) {
                    out += line[i++];
                    continue;
                }
                const std::string word = line.substr(from, end - from);
                const bool id = session_id_(line, from, end);
                const auto found = (ref || id) ? names.find(cluster::lower(word)) : names.end();
                const bool inParens = !ref && from > 0 && line[from - 1] == '(' && end < line.size() && line[end] == ')';
                if (found == names.end() || inParens || (ref && !id && cluster::lower(word) == cluster::lower(found->second.second))) {
                    out += line.substr(i, end - i);
                    i = end;
                    continue;
                }
                const auto& [sid, name] = found->second;
                const std::string shown = name.empty() || cluster::lower(name) == cluster::lower(sid) ? sid : name;
                out += "::" + shown;
                if (shown != sid && line.compare(end, sid.size() + 3, " (" + sid + ")") != 0) out += " (" + sid + ")";
                i = end;
            }
        }
        out += stop < text.size() ? "\n" : "";
        start = stop + 1;
    }
    return out;
}

_cold std::optional<cluster::SessionCard> cluster::session_card(cluster::Manager& manager, const std::string& name)
{
    // the sessions without their entries (cheap), the closed ones only when no open one has that name
    const std::vector<cluster::Snapshot> sessions = manager.listLight(true);
    std::vector<std::pair<std::string, std::string>> open;
    for (const cluster::Snapshot& s: sessions)
        open.emplace_back(s.spec.id, s.spec.name);
    std::optional<std::pair<std::string, bool>> found = cluster::session_ref_pick(name, open, {});
    std::vector<cluster::SessionSpec> trash;
    if (!found) {
        trash = manager.trash();
        std::vector<std::pair<std::string, std::string>> closed;
        for (const cluster::SessionSpec& spec: trash)
            closed.emplace_back(spec.id, spec.name);
        found = cluster::session_ref_pick(name, {}, closed);
        const std::string wanted = cluster::lower(name);
        for (const cluster::Snapshot& snap: sessions) // a name it had before a rename: still it
            for (const std::string& former: snap.spec.formerNames)
                if (!found && cluster::lower(former) == wanted) found = std::make_pair(snap.spec.id, false);
        for (const cluster::SessionSpec& spec: trash)
            for (const std::string& former: spec.formerNames)
                if (!found && cluster::lower(former) == wanted) found = std::make_pair(spec.id, true);
    }
    if (!found) return std::nullopt;
    const std::function<cluster::SessionCard(const cluster::SessionSpec&)> card = [](const cluster::SessionSpec& spec) {
        cluster::SessionCard c;
        c.id = spec.id;
        c.name = spec.name;
        c.category = spec.category;
        c.tags = spec.tags;
        c.summary = spec.summary;
        c.active = std::max({spec.usedAt, spec.cachedAt, spec.created});
        c.cwd = spec.cwd;
        c.model = spec.model;
        c.turns = spec.turns;
        return c;
    };
    if (found->second) {
        for (const cluster::SessionSpec& spec: trash)
            if (spec.id == found->first) {
                cluster::SessionCard c = card(spec);
                c.closed = true;
                c.state = "closed";
                c.active = spec.deleted;
                return c;
            }
        return std::nullopt;
    }
    for (const cluster::Snapshot& s: sessions)
        if (s.spec.id == found->first) {
            cluster::SessionCard c = card(s.spec);
            c.state = cluster::state_name(s.state);
            if (!s.modelUsed.empty()) c.model = s.modelUsed;
            return c;
        }
    return std::nullopt;
}

_cold std::string cluster::session_card_text(const cluster::SessionCard& card)
{
    std::string text = card.name + " (" + card.id + ") · " + card.state + (card.active > 0 ? (card.closed ? " " : ", active ") + cluster::human_age(card.active) + " ago" : std::string());
    if (!card.category.empty() || !card.tags.empty()) {
        std::string labels = card.category;
        for (const std::string& tag: card.tags)
            labels += (labels.empty() ? "#" : " #") + tag;
        text += "\n" + labels;
    }
    if (!cluster::trim(card.summary).empty()) text += "\n" + cluster::one_line(card.summary, 300);
    text += "\n" + cluster::short_path(card.cwd) + (card.model.empty() ? std::string() : " · " + card.model) + " · " + std::to_string(card.turns) + " turn(s)";
    return text;
}

_cold cluster::Json cluster::session_card_json(const cluster::SessionCard& card)
{
    return {{"id", card.id}, {"name", card.name}, {"state", card.state}, {"closed", card.closed}, {"category", card.category}, {"tags", card.tags},
        {"summary", card.summary}, {"active", card.active}, {"cwd", cluster::short_path(card.cwd)}, {"model", card.model}, {"turns", card.turns},
        {"text", cluster::session_card_text(card)}};
}

_cold cluster::Json cluster::session_cards_json(cluster::Manager& manager, const std::vector<std::string>& texts)
{
    cluster::Json cards = cluster::Json::object();
    std::set<std::string> seen;
    for (const std::string& text: texts)
        for (const cluster::SessionRef& ref: cluster::session_refs(text)) {
            const std::string key = cluster::lower(ref.name);
            if (!seen.insert(key).second) continue;
            if (const std::optional<cluster::SessionCard> card = cluster::session_card(manager, ref.name)) cards[key] = cluster::session_card_json(*card);
        }
    return cards;
}
