/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 22/12/2026 by @author Tsukini

File Name:
##  @file Helper.hpp

File Description:
##  The helper chat (a prompt starting with ?): a read only model beside the sessions, one conversation kept
\**************************************************************/

#ifndef HELPER_H
    #define HELPER_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* cluster */
    #include "../base/Types.hpp"              // cluster::Json

    /* type */
    #include <optional>                       // std::optional
    #include <cstdint>                        // std::int64_t, std::uint64_t
    #include <memory>                         // std::shared_ptr
    #include <utility>                        // std::pair
    #include <string>                         // std::string
    #include <vector>                         // std::vector

    /* thread */
    #include <atomic>                         // std::atomic
    #include <mutex>                          // std::mutex

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

class Manager;
struct Abort;

inline constexpr std::size_t HELPER_KEPT = 200;     // messages of the conversation kept (helper.json)
inline constexpr std::size_t HELPER_TOLD = 20;      // the last ones told to the model

// the commands of the helper chat: its own conversation only, never sent to its model nor to a session
inline const std::vector<std::pair<std::string, std::string>> HELPER_COMMANDS = {
    {"clear", "empty this conversation (the helper starts again)"},
    {"model", "the model of this chat: shown, or set (/model sonnet, /model ollama/llama3.2; /model default: [helper] model)"},
    {"help", "the commands of this chat"}};

struct HelperMessage {
    std::string role;       // user | helper | xcluster (a line of a command: never given to the model)
    std::string text;
    std::string cost;       // an answer: its tokens and cost ("12.3k / 0.1% · $0.004")
    std::int64_t at = 0;    // ms
};

//----------------------------------------------------------------//
/* FUNCTION */

// "?question" typed in a prompt: the question ("" the panel only); else nothing
_cold _nodiscard std::optional<std::string> helper_prefix(const std::string& line);
// "\?..." typed: a prompt of the session starting with "?"; else the line unchanged
_cold _nodiscard inline std::string helper_unescape(const std::string& line) {return line.starts_with("\\?") ? line.substr(1) : line;};
// the control commands the helper's own MCP may run (read only)
_cold _nodiscard bool helper_may(const std::string& cmd, const cluster::Json& request);
// the tools its MCP lists
_cold _nodiscard bool helper_tool(const std::string& tool);

//----------------------------------------------------------------//
/* CLASS */

class Helper {
    private:
        cluster::Manager& _manager;
        mutable std::mutex _mutex;
        std::vector<cluster::HelperMessage> _messages;
        std::string _model;                     // /model: the model of this chat
        std::int64_t _total = 0;                // tokens of its answers since the last /clear
        double _usd = 0.0;                      // their cost
        bool _busy = false;
        std::int64_t _since = 0;                // the question asked (ms)
        std::int64_t _tokens = 0;               // of the answer coming
        std::string _phase;                     // what it does now: waiting, thinking, reading X, writing
        std::string _partial;                   // its text as far as written
        std::shared_ptr<cluster::Abort> _abort; // its process, to stop it
        std::uint64_t _turn = 0;                // an answer of an earlier turn (cleared since) dropped
        std::atomic<std::uint64_t> _version{1};
        bool _loaded = false;

        _cold void load_(void);                 // helper.json, once (under _mutex)
        _cold void save_(void) const;           // under _mutex
        _cold void command_(const std::string& name, const std::string& argument); // under _mutex

    public:
        inline explicit Helper(cluster::Manager& manager): _manager(manager) {};

        // a message typed in the panel, or a /command; focus: the session the user looks at. "" or why nothing was sent
        _cold std::string say(const std::string& text, const std::string& focus);
        _cold void progress(const std::uint64_t turn, const std::int64_t tokens, const std::string& phase, const std::string& partial);
        _cold bool stop(void);                  // the answer coming stopped (Esc, Ctrl+C): what it wrote kept; false: none coming
        _cold void answer(const std::uint64_t turn, const std::string& text, const cluster::Usage& usage, const double usd);
        _cold _nodiscard cluster::Json json(void);      // {messages, busy, since, tokens, phase, partial, model, total} (an interface: the core's)
        _cold _nodiscard inline std::uint64_t version(void) const {return this->_version.load();};
};

} // namespace end

#endif /* HELPER_H */
