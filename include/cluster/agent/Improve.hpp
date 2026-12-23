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
##  @file Improve.hpp

File Description:
##  Improve the prompt being written: a small model rewrites it (never sends it), what must stay as it is (code, mentions,
##  files, pictures, pasted blocks, a leading command) put aside before and back after
\**************************************************************/

#ifndef IMPROVE_H
    #define IMPROVE_H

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
    #include <string>                         // std::string
    #include <vector>                         // std::vector
    #include <deque>                          // std::deque

    /* thread */
    #include <atomic>                         // std::atomic
    #include <mutex>                          // std::mutex

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

class Manager;

inline constexpr std::size_t IMPROVE_KEPT = 8;          // the last rewrites kept
inline constexpr std::size_t IMPROVE_MAX = 40000;       // a longer prompt is refused (its cost, and nothing to make clearer)

// a prompt cut in what the model may rewrite and what it never sees: each kept part a mark ⟦n⟧ in text
struct Masked {
    std::string head;                       // kept in front: a leading /command or ?
    std::string text;                       // given to the model
    std::vector<std::string> parts;         // ⟦1⟧ is parts[0]
};

struct ImproveJob {
    std::string id;
    std::string session;                    // the one whose conversation is its context ("": none)
    std::string before;                     // the prompt as written: revert gives it back exactly
    std::string after;                      // its rewrite ("" until done)
    std::string state = "working";          // working | asking | done | failed
    std::string note;                       // failed: why
    std::string cost;
    bool translate = false;
};

//----------------------------------------------------------------//
/* FUNCTION */

// why this prompt is never rewritten ("": it may be)
_cold _nodiscard std::string improve_refusal(const std::string& text);
_cold _nodiscard cluster::Masked improve_mask(const std::string& text);
// the rewrite with its kept parts back; nullopt: the model lost, doubled or made up a mark
_cold _nodiscard std::optional<std::string> improve_unmask(const std::string& answer, const cluster::Masked& masked);
// the questions of an <ask>{"questions": [...]}</ask> answer (its doubt), nullopt: a rewrite
_cold _nodiscard std::optional<cluster::Json> improve_questions(const std::string& answer);

//----------------------------------------------------------------//
/* CLASS */

class Improver {
    private:
        cluster::Manager& _manager;
        mutable std::mutex _mutex;
        std::deque<cluster::ImproveJob> _jobs;
        std::uint64_t _next = 0;
        std::atomic<std::uint64_t> _version{1};

    public:
        inline explicit Improver(cluster::Manager& manager): _manager(manager) {};

        // the id of the rewrite started; throws when the prompt is never rewritten or no model may answer
        _cold std::string start(const std::string& text, const std::string& session, const bool translate);
        _cold void asking(const std::string& id);
        _cold void working(const std::string& id);
        _cold void done(const std::string& id, const std::string& after, const std::string& cost);
        _cold void fail(const std::string& id, const std::string& why);
        _cold _nodiscard cluster::Json json(const std::string& id);     // {id, state, before, after, note, cost, translate}, null: gone
        _cold _nodiscard cluster::Json all(void);                       // {id: job} of the ones kept (the interfaces)
        _cold _nodiscard inline std::uint64_t version(void) const {return this->_version.load();};
};

} // namespace end

#endif /* IMPROVE_H */
