/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Actions.hpp

File Description:
##  Actions of the command palette and of the shortcuts, shared by
##  the terminal and the window front-ends
\**************************************************************/

#ifndef CLUSTER_ACTIONS_H
    #define CLUSTER_ACTIONS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>             // _cold, _nodiscard
    #include "../manager/Manager.hpp"      // cluster::Manager
    #include "../voice/Voice.hpp"          // cluster::Voice
    #include "Editor.hpp"                  // cluster::CompletionProvider
    #include <utility>                     // std::pair
    #include <string>                      // std::string
    #include <vector>                      // std::vector
    #include <set>                         // std::set
    #include <map>                         // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct Action {
    std::string id;         // "new_session", "style:nord", "mode:plan"...
    std::string title;
    std::string input;      // label of the text asked before running it (empty: none)
    std::string fill;       // default value of the input
    bool ui = false;        // handled by the front-end (layout, style, focus, quit...)
};

// The model and the effort of a session, and the choices of its backend
struct ModelInfo {
    std::string driver;
    std::string model;      // the one asked (empty: the default of the provider), else the one answering
    std::string effort;     // empty / default: the one of the agent
    std::string defaultModel;   // the model a new session starts on (the policy, else the provider's)
    std::string defaultEffort;  // the thinking a new session starts on (the policy, else [agent] effort; empty: the agent's)
    std::vector<std::pair<std::string, std::string>> models;    // <model, description>
    std::vector<std::string> efforts;                           // empty: the driver has none
};

struct SlashEntry {
    std::string name;       // as typed, without the "/"
    std::string source;     // local | built-in | a plugin | the slug of an imported link
    std::string description;
    bool command = false;   // a local command of xcluster (never a skill: only at the start of the prompt)
    std::string id;         // which one among those of the same name: c (xcluster), a (the agent's own), s (a skill), p (a plugin), l (an
                            // imported link), a number after it for the same kind again; hidden in the prompt (slash_tag)
    bool shared = false;    // another entry has the same name: the completion writes its id after it
    std::string cost;       // what picking it costs (cluster::slash_cost): local, agent or tokens
    bool startOnly = false; // it acts only as the first word of a prompt (cluster::slash_start_only): greyed anywhere else
};

// A ::name written in a text (a prompt, an answer): bytes [start, end) hold "::name", its " (s12)" after it included (cluster::session_refs)
struct SessionRef {
    std::size_t start = 0;
    std::size_t end = 0;
    std::string name;
};

// What xcluster knows of the session a ::name points at, open or closed, read from the core without asking its agent: the preview of its link
struct SessionCard {
    std::string id;
    std::string name;
    std::string state;          // working, idle, waiting... or closed
    bool closed = false;
    std::string category;
    std::vector<std::string> tags;
    std::string summary;        // its short description
    std::int64_t active = 0;    // its last activity (closed: when), unix seconds
    std::string cwd;
    std::string model;
    std::int64_t turns = 0;
};

// The Markdown of a short text (a question, its options, a reply in a popup): a piece of a line and its look (cluster::md_spans)
enum class MdSpanKind {
    Text,
    Bold,       // **x**, __x__
    Italic,     // *x*, _x_
    Code,       // `x`
    Link,       // [x](http...), a bare http(s) address: target the address
    Session,    // ::name: target the name as written (a link when a session has it)
    Path,       // a file or a folder that exists: target "<line>:<absolute path>" (0: no line)
};

struct MdSpan {
    cluster::MdSpanKind kind = cluster::MdSpanKind::Text;
    std::string text;       // as shown, its marks out
    std::string target;     // a link: its address; a session: its name
};

enum class MdBlockKind {
    Paragraph,  // a line of text (an empty one: a blank line)
    Bullet,     // - x, * x, + x, 1. x
    Heading,    // # x
    Code,       // ```lang ... ```
    Table,      // | a | b | then | --- | --- |
    Rule,       // ---
};

struct MdBlock {
    cluster::MdBlockKind kind = cluster::MdBlockKind::Paragraph;
    std::vector<cluster::MdSpan> spans;     // a paragraph, a bullet, a heading
    std::string marker;                     // a bullet: "•" or its number ("2.")
    int depth = 0;                          // a bullet: its level (2 spaces of indent each)
    std::string language;                   // a code block
    std::vector<std::string> lines;         // a code block: its lines as they are
    std::vector<std::vector<std::vector<cluster::MdSpan>>> rows;  // a table: its rows of cells, the header first (the separator out)
    std::size_t more = 0;                   // a table: the rows left out (past maxRows)
    std::vector<char> align;                // a table: the alignment asked per column ('l', 'c', 'r', 0: none)
};

enum class MarkKind {
    File,       // @path
    Session,    // ::name
    Slash,      // a /command or a skill that exists
    Unknown,    // a /word at the start of the prompt that does not exist
    Tag,        // #label (a category or a tag) or $category of the sessions that exists
    Code,       // `inline code`
};

struct PromptMark {
    std::size_t start;      // bytes of the text
    std::size_t end;
    cluster::MarkKind kind;
};

struct SentPart {
    std::size_t start = 0;  // its label in the text shown, [start, end) in bytes
    std::size_t end = 0;
    std::string label;      // [Image #N], [Pasted text #N +L lines]
    std::string path;       // a picture: its file
    std::string text;       // a paste: what was pasted
};

struct SentShown {
    std::string text;                   // the prompt as it was written: its pictures and long pastes as their labels, its [voice] mark left out
    std::vector<std::uint8_t> marks;    // a mark per byte of text, as sent_marks() (a label: 1)
    std::vector<cluster::SentPart> parts; // its labels, in order (clicked: opened, the mouse on one: previewed)
};

// The modes of the prompt, read from how its text starts: one table (Slash.cpp, PROMPT_MODES; the same rows in web.html) for every interface
enum class PromptModeKind {
    None,
    Shell,      // !<command>
    Ex,         // :<command>
    Command,    // a /command read only at the start (cluster::slash_start_only), or one being written
};

enum class PromptInk { Accent, Warn, Ok };   // the colour of a mode, by its name in the theme of each interface

struct PromptCommand {          // a /command read only at the start of the prompt
    std::string name;
    std::string id;             // SlashEntry::id
    std::string cost;
    std::string hint;           // its arguments, from its description ("": none)
};

struct PromptCommands {
    std::vector<cluster::PromptCommand> start;
    std::set<std::string> others;   // the names usable anywhere (skills, plugins...): typed in full, no mode
};

struct PromptMode {
    cluster::PromptModeKind kind = cluster::PromptModeKind::None;
    std::string sign;           // "$", ":", "/"
    cluster::PromptInk ink = cluster::PromptInk::Accent;
    std::string label;          // "shell", "command" (the interface adds the folder, ":help"), an exact /command: its cost
    std::size_t name = 0;       // Command: the bytes of "/name" at the start of the text
    std::string hint;           // Command: the arguments of an exact one, none typed yet
};

struct ActionResult {
    std::string message;    // shown to the user
    bool error = false;
    std::string focus;      // session to show after the action
    std::string ui;         // front-end action to run after (settings, restore_menu, fill: fill in the prompt, quit, search:<text>)
    std::string fill{};     // ui fill: the text put in the prompt (a :s of the last prompt, a :r)
    cluster::Json data{};   // ui vision: the projects, their drawn timeline (svg), gists and thumbnails (the window, the web page)
};

struct ActionPopup {            // what the popup of an action says: the same words in every interface
    std::string title;          // the verb and the item
    std::string effect;         // what will happen, in one line ("" not said)
    std::string label;          // what the field asks ("" with no field)
    std::string placeholder;    // grey in the empty field
    std::string receiver;       // who gets the reason ("" not shown)
    std::string enter;          // what Enter does
    std::string escape;         // and Escape: the opposite
    bool field = true;          // false: a confirmation, nothing to type
    bool danger = false;        // cancel, delete, kill...: in the warning colour
    std::string error{};        // why the value typed was refused: the popup stays, the value kept
};

//----------------------------------------------------------------//
/* FUNCTION */

// The words of the popup of an action (one that asks a text or a confirmation), never a generic "run"
_cold _nodiscard cluster::ActionPopup action_popup(cluster::Manager& manager, const cluster::Action& action);
_cold _nodiscard cluster::Json popup_json(const cluster::ActionPopup& popup);
_cold _nodiscard std::string action_refusal(const cluster::Action& action, const std::string& input); // why the value typed is refused ("": accepted)

_cold _nodiscard std::vector<cluster::Action> actions(cluster::Manager& manager, const std::string& session);
_cold _nodiscard std::optional<float> action_score(const cluster::Action& action, const std::string& filter); // lower: closer ([ui] matching)
_cold _nodiscard std::vector<cluster::Action> filter_actions(const std::vector<cluster::Action>& actions, const std::string& filter,
    cluster::Manager* manager = nullptr); // ranked; a manager: new: / menu:<id> / delete:<id> made, the settings found too
_cold _nodiscard bool action_matches(const cluster::Action& action, const std::string& filter); // the palette filter ("apply:every": its prefix, then words)
_cold _nodiscard cluster::ActionResult run_action(cluster::Manager& manager, cluster::Voice& voice, const std::string& id,
    const std::string& session, const std::string& input);
_cold _nodiscard std::string key_action(const cluster::Config& config, const std::string& key);   // "Ctrl+K" -> "palette"
// a new session asked in an interface (Ctrl+T): its form {cwd, name, backend, kind, parent} or "folder [backend]" typed; no folder: a neutral
// annex in a scratch folder of its own, a global in the home, a sub-global / sub-session in the folder of its parent
_cold _nodiscard cluster::SpawnRequest new_session_request(cluster::Manager& manager, const std::string& input);
_cold void new_session_folder(cluster::Manager& manager, cluster::SpawnRequest& request);   // the folder of one made without a folder (above)
// the parents a new session may have: the globals and sub-globals, "<id> · <name> (<kind>)", g first
_cold _nodiscard std::vector<std::string> new_session_parents(cluster::Manager& manager);
_cold _nodiscard cluster::Json new_session_kinds(const bool parents);  // the kinds of a new session: a line each (what it is, why not here)
_cold _nodiscard cluster::CompletionProvider completion_provider(cluster::Manager& manager, std::function<std::string(void)> session);
_cold _nodiscard std::optional<cluster::ActionResult> run_slash(cluster::Manager& manager, const std::string& session, const std::string& line);
_cold _nodiscard std::string prompt_refused(const cluster::Config& config, const std::string& tagged, const bool web, const bool global); // why a device of the page / the global session may not run this prompt ("": allowed)
// a model change on scope (here, global, subs, all, a session): the contexts still loaded it reads again (their prompt cache belongs to
// the old model), in tokens, and how many sessions
_cold _nodiscard std::pair<std::int64_t, int> model_reload(cluster::Manager& manager, const std::string& model, const std::string& scope, const std::string& current);
_cold _nodiscard const std::vector<std::pair<std::string, std::string>>& slash_commands(void);  // local /commands <usage, description>
// the /commands and the skills of a session as they are typed, with where each comes from (local: ours or the user's skills, built-in: the agent,
// a plugin name, the slug of an imported link); an imported skill is "<slug>:<skill>" (the plain "/<skill>" works too)
// a session without its entries (spec, state, agents, commands): what is read per key or per drawing, never a copy of its transcript
_cold _nodiscard std::optional<cluster::Snapshot> light_session(const cluster::Manager& manager, const std::string& id);
_cold _nodiscard std::vector<cluster::SlashEntry> slash_entries(cluster::Manager& manager, const std::string& session);
// what picking a /command or a skill costs, from what it does: local (xcluster alone, 0 tokens, the session not woken), agent (the agent answers
// without its model, 0 tokens), tokens (a turn of the model); a command not listed: tokens. The badge of each interface and its legend
_cold _nodiscard std::string slash_cost(const cluster::SlashEntry& entry);
_cold _nodiscard bool slash_start_only(const cluster::SlashEntry& entry);  // a command of xcluster, or one the agent's CLI answers itself
_cold _nodiscard std::string slash_cost_label(const std::string& cost);
_cold _nodiscard const std::string& slash_cost_legend(void);
_cold _nodiscard cluster::PromptCommands prompt_commands(cluster::Manager& manager, const std::string& session);
_cold _nodiscard cluster::PromptMode prompt_mode(const std::string& text, const cluster::PromptCommands& commands);  // commands: read for a "/" only
// the ::names of a text: after a line start, a space or a mark (never inside a word: std::string is not one), a name of letters, digits, - _ .
// (a final . left out: the end of a sentence)
_cold _nodiscard std::vector<cluster::SessionRef> session_refs(const std::string& text);
// the session a ::name points at: its id or its name exactly (any case; "global": the global session), an open one first, else a closed one
// (open / closed: <id, name>); none: not a link. <id, closed>
_cold _nodiscard std::optional<std::pair<std::string, bool>> session_ref_pick(const std::string& name, const std::vector<std::pair<std::string, std::string>>& open,
    const std::vector<std::pair<std::string, std::string>>& closed);
_cold _nodiscard std::optional<cluster::SessionCard> session_card(cluster::Manager& manager, const std::string& name);
// ::sub-session, ::sub-global, ::root, ::global, ::here, ::annex (relative to the chat `from`: under it or its parent, those it may talk to),
// ::-<group> (the others of that kind), :::<group> (every one of that kind): the ids it means; nullopt: not a group
_cold _nodiscard std::optional<std::vector<std::string>> session_group(const cluster::Forest& forest, const std::string& from, const std::string& group);
_cold _nodiscard std::string session_groups_note(cluster::Manager& manager, const std::string& from, const std::string& text);  // the groups a prompt names, told to its agent
using SessionNames = std::map<std::string, std::pair<std::string, std::string>>;  // an id, a name or a former name (lowercase) -> its id and current name
_cold _nodiscard cluster::SessionNames session_names(cluster::Manager& manager);    // every session, open first, then closed
_cold _nodiscard std::string session_names_text(const std::string& text, const cluster::SessionNames& names);   // s4, ::s4, ::old-name -> ::current-name (s4)
_cold _nodiscard std::string session_card_text(const cluster::SessionCard& card);   // its preview: a few lines (terminal, window)
_cold _nodiscard cluster::Json session_card_json(const cluster::SessionCard& card);  // the same for the web page
// the cards of the ::names of these texts that point at a session (by the name as written, lower case): what the web page links
_cold _nodiscard cluster::Json session_cards_json(cluster::Manager& manager, const std::vector<std::string>& texts);
// the Markdown of the questions, options and replies of a popup, one parser for every interface: the pieces of a line (code first, then
// links, ::names, bold, italic; no nesting), its blocks (fenced code, tables of at most maxRows rows, bullets, headings, rules, lines);
// cwd (the folder of the session): the files and folders that exist are links too; empty: not looked for
_cold _nodiscard std::vector<cluster::MdSpan> md_spans(const std::string& line, const std::string& cwd = "");
_cold _nodiscard std::vector<cluster::MdBlock> md_blocks(const std::string& text, const std::size_t maxRows = 12, const std::string& cwd = "");
_cold _nodiscard std::string md_plain(const std::vector<cluster::MdSpan>& spans);     // its text alone (widths, a tooltip, the voice)
// the same as HTML for the window (Qt rich text) and the tests: escaped, <b> <i> <code>, links <a href> (a ::name: cluster-session:<name>,
// only for the names known when given; a path: cluster-path:<line>:<absolute path>), bullets, small tables, code in <pre>; colours: code text / background, link
_cold _nodiscard std::string md_html(const std::string& text, const std::set<std::string>& sessions, const std::string& codeInk = "", const std::string& codeBg = "",
    const std::string& linkInk = "", const std::string& cwd = "");
_cold _nodiscard std::vector<cluster::PromptMark> prompt_marks(const std::string& text, const std::set<std::string>& known); // what is coloured in a prompt
// a prompt sent (its entry: its text, its tool "paste:a-b,c-d"), a mark per byte: 2 pasted, 1 a token (a /skill, an @file, a ::session, [Image ...])
_cold _nodiscard std::vector<std::uint8_t> sent_marks(const std::string& text, const std::string& pastes, const std::set<std::string>& known);
// a tool result giving the answers of the user to questions (the tool ask of xcluster, AskUserQuestion)
_nodiscard inline bool answers_result(const std::string& text) {return text.starts_with("The user answered your questions:") || text.starts_with("User has answered your questions:");};
_cold _nodiscard std::vector<std::uint8_t> answer_marks(const std::string& text, const std::set<std::string>& known); // its tokens, like sent_marks
// the same prompt drawn short, as it was in the prompt: [Image #N] for each [Image: path], [Pasted text #N +L lines] for a paste longer than
// ui.paste_lines / paste_chars (0: never), each label a part of it
_cold _nodiscard cluster::SentShown sent_shown(const std::string& text, const std::string& pastes, const std::set<std::string>& known, const int pasteLines,
    const int pasteChars);
_cold _nodiscard std::string source_color(const std::string& source);  // the colour (#rrggbb) of the badge of a source: local, built-in, else one of a palette by its name
_cold _nodiscard std::set<std::string> slash_known(cluster::Manager& manager, const std::string& session);   // every name a /word may be (both forms), "#" + every label
_cold _nodiscard std::map<std::string, std::size_t> label_counts(cluster::Manager& manager);             // every label (category, tag, node of the taxonomy): its open sessions
// the categories of the sessions, the nodes above them (what is below a node counts for it) and the nodes of the taxonomy no session has as a tag
_cold _nodiscard std::map<std::string, std::size_t> category_counts(const cluster::Taxonomy& taxonomy, const std::vector<cluster::SessionSpec>& specs);
_cold _nodiscard std::map<std::string, std::size_t> category_counts(cluster::Manager& manager);        // of the open sessions
// the modes of the prompt (Prompt.cpp): !<command> in the shell of the session, :<command> like vim
_cold _nodiscard cluster::ActionResult tasks_prompt(cluster::Manager& manager, const std::string& line); // the prompt of the Tasks session
_cold _nodiscard std::optional<cluster::ActionResult> run_prompt_mode(cluster::Manager& manager, const std::string& session, const std::string& line);
_cold _nodiscard cluster::ActionResult run_shell(cluster::Manager& manager, const std::string& session, const std::string& command);
_cold _nodiscard const std::vector<std::pair<std::string, std::string>>& ex_commands(void);   // <:command, description>
_cold _nodiscard std::vector<cluster::Candidate> shell_commands(const std::string& prefix);    // the commands of the user's shell
_cold _nodiscard std::string next_mode(const std::string& mode);    // Shift+Tab: auto, acceptEdits, plan, bypassPermissions, manual
_cold _nodiscard std::string help_text(const cluster::Config& config);   // F1: every key
_cold _nodiscard cluster::ModelInfo model_info(cluster::Manager& manager, const std::string& session); // throws: no session

// a grid of cells (the last row may be short): left / right turn inside the row, up / down inside the column
_cold _nodiscard int grid_step(const int index, const int cells, const int columns, const int dx, const int dy);

} // namespace end

#endif /* CLUSTER_ACTIONS_H */
