/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Asking.hpp

File Description:
##  The question of an agent being answered (AskUserQuestion): one
##  for the whole cluster, shown by the interfaces (the one of a
##  sub-session on the global session), driven by the keys, the
##  mouse and the voice alike
\**************************************************************/

#ifndef ASKING_H
    #define ASKING_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>        // _cold, _nodiscard
    #include "../base/Types.hpp"      // cluster::Json
    #include <optional>               // std::optional
    #include <cstdint>                // std::uint64_t
    #include <utility>                // std::pair
    #include <memory>                 // std::shared_ptr
    #include <string>                 // std::string
    #include <atomic>                 // std::atomic
    #include <vector>                 // std::vector
    #include <mutex>                  // std::mutex
    #include <deque>                  // std::deque
    #include <set>                    // std::set
    #include <map>                    // std::map

namespace cluster { // namespace start
class Manager;
//----------------------------------------------------------------//
/* STRUCT */

struct Abort;

struct AskCategory {                // the questions of an agent sorted in categories (the tool ask): each in a run of them
    std::string name;
    std::string about;              // its description
    std::size_t from = 0;           // its questions [from, to)
    std::size_t to = 0;
};

struct Ask {
    std::string session;            // the session of the agent asking
    std::string name;               // its name
    std::string requestId;
    cluster::Json questions;        // [{question, header, options: [{label, description}], multiSelect}]
    std::size_t index = 0;          // the question shown
    int cursor = 0;                 // its option (the last one: other, typed)
    std::set<int> picked;           // multi choice: the options ticked
    std::string other;              // the answer typed
    cluster::Json answers = cluster::Json::object();
    std::vector<std::pair<std::string, std::string>> chat;   // "Chat about this": <user | assistant, text>, the session never touched
    bool touched = false;           // the cursor or the answer of the question shown acted on (voice: a bare "next" needs it)
    bool chatting = false;          // an answer of the chat awaited
    std::int64_t chatSince = 0;     // since when (ms): its line "thinking… 8s · ↓ 120 tokens" while it comes
    std::int64_t chatTokens = 0;    // its tokens so far (counted from its text while it streams, exact once done)
    std::uint64_t chatTurn = 0;     // its message being answered: an answer of an earlier one (before a /clear) dropped
    std::string chatModel;          // /model in the chat: the model of this chat only (empty: [sessions] chat_model)
    std::shared_ptr<cluster::Abort> chatAbort; // the model call of that answer: stopped when cancelled
    bool fillAllowed = false;       // the chat may fill the answers (allowed once for these questions, Alt+Y): never sends them
    cluster::Json fillPending;      // what the chat would fill, waiting for that permission (null: nothing)
    std::string fillSaid;           // the same in words: "Q1 Blue · Q2 Other: a note · shown: the review"
    bool telling = false;           // told to its session (Alt+R): it rewrites the questions, the popup open meanwhile
    bool global = false;            // given to the global session (Ctrl+G): it answers them, the popup open meanwhile (answered here all the same)
    std::int64_t globalSince = 0;   // since when (ms)
    cluster::Json work;             // telling / global: the live turn of the session at it (its step, time, tokens, tools), from the core
    std::set<std::size_t> adapted;  // the questions whose answer was carried over a rewrite and adapted to it (a yellow ⚠): checked by the user
    bool fix = false;               // taken from the review to a question not answered: once answered, back to the review
    bool review = false;            // several questions, all answered: the review (Submit sends, Cancel declines, back edits the last one); categories: the review of
                                    // the category shown (Done: back to the menu), or of every answer with whole
    bool menu = false;              // categories: their menu shown (each answered / partial / empty), the cursor on its rows: the categories, Next, Submit
    bool whole = false;             // categories: the review of every answer, by category (Submit sends them)
    bool confirm = false;           // categories: Submit asked from the menu, sent once confirmed (the cursor: 0 Submit, 1 Cancel)
    struct Given {                  // what was chosen on a question (back shows it again, Enter goes on with it)
        int cursor = 0;
        std::set<int> picked;
        std::string other;
    };
    std::map<std::size_t, Given> given;  // by question index
    std::map<std::size_t, std::string> typed;   // what is written on its Other, by question index, validated or not: never lost by leaving it
    std::map<std::size_t, std::map<int, std::string>> notes; // a note on an option (n), by question index: sent with its answer, "Red (note: ...)"
    std::set<std::string> supports;         // the controls of its popup, declared once by who asks it: chat, tell, session, global, notes
    bool byGlobal = false;                  // a free text read by the global session (else: the session the popup is on)
    std::string reading;                    // the session reading a free text (empty: none)
    std::string readText;                   // the text it reads

    _nodiscard inline bool can(const std::string& control) const {return this->supports.contains(control);};
};

//----------------------------------------------------------------//
/* FUNCTION */

inline const std::set<std::string> ASK_CONTROLS = {"chat", "tell", "session", "global", "notes"}; // every control: the questions of an agent
_cold _nodiscard inline bool ask_other(const cluster::Json& question)       {return question.value("multiSelect", false) || question.value("other", cluster::Json(true)) != cluster::Json(false);}; // its Other row shown ("other": false hides it, a multi choice keeps it)
_cold _nodiscard inline bool ask_interpreted(const cluster::Json& question) {return question.value("other", cluster::Json()) == cluster::Json("interpret");}; // its Other read by an agent ("other": "interpret")
_cold _nodiscard int ask_last(const cluster::Json& question);       // the last row of the cursor (a multi choice: its Next one)
_cold _nodiscard std::string ask_invalid(const cluster::Json& question, const std::string& text); // why a text typed on Other is not taken ("": taken)
_cold _nodiscard inline std::string ask_label(const cluster::Json& option) {return option.value("label", std::string()) + (option.value("default", false) ? "  (default)" : "");}; // as drawn: " (default)" beside the option of the setting
_cold _nodiscard std::string ask_refused(const cluster::Json& questions, const cluster::Json& answers); // why these answers are not taken ("": taken)
_cold _nodiscard std::string chat_thinking(const cluster::Ask& ask); // its answer coming: "thinking… 8s · ↓ 120 tokens", like the line of a session
_cold _nodiscard std::vector<std::string> ask_work(const cluster::Ask& ask); // telling / global: who is at it, its step, time and tokens, its tools (lines)
// the request of the popup under way, the first one Ctrl+C stops: chat | tell | read (a free text) | global, "" none
_cold _nodiscard inline std::string ask_cancellable(const cluster::Ask& ask) {return ask.chatting ? "chat" : ask.telling ? "tell" : !ask.reading.empty() ? "read" : ask.global ? "global" : "";};
_cold _nodiscard cluster::Json answers_noted(const cluster::Ask& ask, const cluster::Json& answers); // the answers as sent: each option chosen with its note
// told (hidden: never shown in the popup) to an agent the user lets answer / fill / discuss the questions (the global, Alt+S, Alt+C)
inline const std::string ASK_CRITICAL = "Be critical: do not validate everything nor take the recommended option by default; question the options and the proposals themselves (what is missing, wrong or risky), add a note where an answer needs one, and write a better answer of your own when none of the options fits.";
_cold _nodiscard std::string ask_state(const cluster::Ask& ask); // where the user is and what each question holds (answered, ticked, typed, empty): told to the chat
_cold _nodiscard std::vector<cluster::AskCategory> ask_categories(const cluster::Json& questions); // their categories, in order (none: a plain set of questions)
_cold _nodiscard std::size_t ask_category(const std::vector<cluster::AskCategory>& categories, const std::size_t index); // the category of a question
_cold _nodiscard std::size_t ask_answered(const cluster::Ask& ask, const cluster::AskCategory& category); // its questions answered
_cold _nodiscard cluster::Json answers_grouped(const cluster::Json& questions, const cluster::Json& answers); // categories: [{category, answers}], the ones left told
_cold _nodiscard std::string answers_text(const cluster::Json& answers); // the answers for the agent: "question" = "answer". (by category: [name] first)
_cold _nodiscard cluster::Json ask_grouped(const cluster::Json& questions); // to read by a model: [{name, description, questions}] with categories, else as they are

// the commands of the chat about a question (/clear...): this chat only, never sent to its model nor to the session
inline const std::vector<std::pair<std::string, std::string>> CHAT_COMMANDS = {
    {"clear", "empty this chat (its model starts again; the questions, your answers and the session untouched)"},
    {"model", "the model of this chat: shown, or set for this chat only (/model sonnet, /model ollama/llama3.2; /model default: [sessions] chat_model)"},
    {"help", "the commands of this chat"}};

// the one command of the line told to the session (Alt+R): the view of the popup only; anything else typed there is told to the session
inline const std::pair<std::string, std::string> TELL_CLEAR = {"clear", "clears this view only (nothing sent to the session)"};

//----------------------------------------------------------------//
/* CLASS */

class Asking {
    private:
        cluster::Manager& _manager;
        mutable std::mutex _mutex;
        std::optional<cluster::Ask> _ask;
        std::set<std::string> _offered;         // the requests opened once (declined or answered: not again)
        std::string _wanted;                    // the one asked to open (from the pending list)
        std::map<std::string, cluster::Json> _kept; // a popup of the last run (asks.json), by request id: as it was when it opens again
        std::pair<std::string, std::string> _toRead; // <session, prompt>: a free text to give to its reader, out of the lock (_mutex)
        std::set<std::string> _cancelled;       // the requests given to the global session then cancelled: its late answers refused
        std::atomic<std::uint64_t> _version{1};

        // an interface: the cursor / ticks / typed text answer at once here, the core told in the background (in order)
        struct Local {
            std::string requestId;
            std::size_t index = 0;
            int cursor = 0;
            std::set<int> picked;
            std::string other;
            std::int64_t at = 0;
        };
        mutable std::mutex _localMutex;
        std::optional<Local> _local;
        std::mutex _postMutex;
        std::deque<cluster::Json> _posts;
        bool _posting = false;

        // ---------- Pre-Function -------- //
        _cold _nodiscard std::string next_(void);    // under the lock
        _cold _nodiscard std::string send_(void);    // under the lock: every answer given sent, the popup closed ("" or why not)
        _cold void settle_(void);                   // under the lock: the options of the settings marked again, a reader gone told
        _cold _nodiscard std::string interpret_(void); // under the lock: the free text of the question given to its reader ("" or why not)
        _cold void read_(void);                     // the prompt waiting sent to its reader
        _cold void readDone_(const std::string& session); // the turn of the reader over: its values put in the popup, never sent
        _cold _nodiscard static cluster::Json state_(const cluster::Ask& ask); // a popup, all of it (kept, restored)
        _cold void flush_(void);                     // an interface: the commands sent in the background are done
        _cold _nodiscard cluster::Json work_(const cluster::Ask& ask) const; // the live turn of the session at it (telling / global)
        _cold void post_(cluster::Json request);     // an interface: sent to the core by a worker, in order
        _cold void local_(const std::function<void(cluster::Ask&)>& change); // an interface: the selection changed here at once
        _cold _nodiscard std::string chatCommand_(const std::string& name, const std::string& argument); // /clear, /model, /help in the chat ("" done)

    public:
        // ---------- Pre-Function -------- //
        _cold bool check(void);                 // answered elsewhere: closed; none open: the next one of any session opened (true: a new one)
        _cold _nodiscard std::optional<cluster::Ask> current(void) const;
        _cold void move(const int delta);       // the option above / below
        _cold void choose(const int option);    // an option (multi choice: ticked / unticked); the one after the last: Other
        _cold void reader(void);                // who reads a free text: the session of the popup / the global session
        _cold _nodiscard std::string vet(const std::size_t question, const std::string& text); // a text typed in a window: refused, given to its reader, or ""
        _cold void toggle(void);                // multi choice: the option of the cursor ticked / unticked (recorded at once)
        _cold void type(const std::string& text);       // Other: text added
        _cold void erase(void);                 // Other: its last character
        _cold void setOther(const std::string& text);   // Other: this answer
        _cold _nodiscard std::string next(void);        // the answer recorded: the next question, or all sent ("" or why not)
        _cold void back(void);                  // the previous question
        _cold bool forward(void);               // the next one (answered or not), no answer touched; the only question: sent once answered
        _cold void decline(void);
        _cold void enter(const int category);   // categories: that one shown from the menu (-1: Next - the next one not finished, all answered: the review of all)
        _cold void toMenu(void);                // categories: back to their menu (the category shown, a review, the confirmation)
        _cold _nodiscard std::string submit(const bool now); // categories: Submit from the menu (false: its confirmation; true: every answer sent now)
        _cold void adopt(const std::string& from, const std::string& to); // the same questions asked again (the earlier call dead): its popup goes on under the new one
        _cold _nodiscard std::string toGlobal(void);    // the whole set answered by the global session (what it did, or why not)
        _cold _nodiscard bool givenToGlobal(const std::string& requestId) const; // the user gave these questions to the global session (its answers fill them)
        _cold _nodiscard std::string filledBy(const std::string& requestId, const cluster::Json& answers, const cluster::Json& notes); // the ones given to the global: its answers filled, the review shown, never sent ("": not this popup)
        // the request under way (what: ask_cancellable, "" the first one) stopped or withdrawn, the popup as before: {done ("" nothing under way), what, text: what was typed}
        _cold cluster::Json cancel(const std::string& what = "");
        _cold _nodiscard bool cancelledGlobal(const std::string& requestId) const; // given to the global session then cancelled
        _cold _nodiscard std::string chat(const std::string& text);    // "Chat about this": a message (answered in the background; "" sent)
        _cold _nodiscard std::string sessionAbout(std::string& id);    // a whole session about the questions (Alt+S): what it did, its id ("" none)
        _cold void chatProgress(const std::string& requestId, const std::uint64_t turn, const std::int64_t tokens); // the answer of the chat coming: its tokens so far
        _cold _nodiscard std::string fill(const bool allow);   // what the chat would fill: allowed (done, and remembered for these questions) or ignored
        _cold void note(const int question, const int option, const std::string& text); // a note on an option (n; -1: the question shown), "" removes it
        _cold _nodiscard std::string tell(const std::string& text);    // Alt+R: a message to the session asking (its own conversation): it may rewrite the questions ("" sent)
        _cold void rewrite(const std::string& requestId, const cluster::Json& questions, const cluster::Json& carry, const std::string& reply); // the session rewrote them: the answers carried
        _cold void turnOver(const std::string& session); // a turn of that session ended: what was told to it answered in its conversation; the global: given
                                                         // questions it did not answer back to the user
        _cold void chatAnswer(const std::string& requestId, const std::uint64_t turn, const std::string& text); // its answer to that message (the question still shown)
        _cold _nodiscard std::string spoken(const std::string& sentence); // a sentence of the voice on it: what it did, "" not for it
        _cold _nodiscard cluster::Json json(void) const;  // the question shown (null: none): the web page, the commands
        _nodiscard std::uint64_t version(void) const;      // a replica: the version of its core
        _cold _nodiscard cluster::Json keep(void) const;   // the popup open, all of it (what is chosen, typed, chatted on each question): kept over a restart
        _cold _nodiscard cluster::Json kept(const std::string& requestId) const; // the state of a popup not open, null: none
        // put on later: the popup closed, its state kept (under newId when given), the answers given so far
        _cold _nodiscard cluster::Json later(const std::string& requestId, const std::string& newId = {});
        _cold void open(const std::string& requestId); // one of the pending list: its popup next, the one open kept for after
        _cold void offer(const std::string& requestId); // opened in its turn again (the autonomous mode over)
        _cold void restore(const cluster::Json& state);    // a popup kept: as it was when its question opens again

        // ---------- Constructor -------- //
        _cold explicit Asking(cluster::Manager& manager);

        // ----------- Destructor --------- //
        _cold ~Asking();
};

} // namespace end

#endif /* ASKING_H */
