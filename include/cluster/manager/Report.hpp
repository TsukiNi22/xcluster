/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Report.hpp

File Description:
##  What of the turns of a session reaches the session that started it
\**************************************************************/

#ifndef REPORT_H
    #define REPORT_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* used */
    #define _Attribute
    #include <utils/utils.hpp> // _nodiscard
    #include <algorithm>       // std::min
    #include <string>          // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

// what a subscription asks of a session
constexpr unsigned REPORT_STEPS = 1;
constexpr unsigned REPORT_ERRORS = 2;
constexpr unsigned REPORT_ENDS = 4;

//----------------------------------------------------------------//
/* TYPE */

struct ReportTurn {             // the end of a turn of a session, as its followers are concerned
    bool owed = false;          // the answer to a prompt of the one who asked
    bool exited = false;        // its agent stopped by itself
    bool error = false;
    bool interrupted = false;
    bool spontaneous = false;   // a turn no prompt started: its background woke it
    bool waiting = false;       // its background still runs
    bool asked = false;         // the session asked to send this turn up (report_status next)
};

//----------------------------------------------------------------//
/* FUNCTION */

// none < end < session < all; -1: not a rule
_nodiscard inline int report_rank(const std::string& rule)
{
    if (rule == "none") return 0;
    if (rule == "end") return 1;
    if (rule == "session") return 2;
    if (rule == "all") return 3;
    return -1;
}

// the rule that applies to a session: its own (preset when it has none), never above the highest allowed; everything: all of every session
_nodiscard inline std::string report_effective(const std::string& rule, const std::string& preset, const std::string& highest, const bool everything)
{
    if (everything) return "all";
    const std::string wanted = cluster::report_rank(rule) >= 0 ? rule : cluster::report_rank(preset) >= 0 ? preset : std::string("session");
    return cluster::report_rank(highest) >= 0 && cluster::report_rank(highest) < cluster::report_rank(wanted) ? highest : wanted;
}

// the turn is told to the one who started the session. Always: an answer owed, a stop, an error or an interruption of a turn of its background;
// a turn the user typed: never
_nodiscard inline bool report_parent(const std::string& rule, const cluster::ReportTurn& turn)
{
    if (turn.owed || turn.exited) return true;
    if (!turn.spontaneous) return false;
    if (turn.error || turn.interrupted || turn.asked) return true;
    return turn.waiting ? rule == "all" : rule != "none";
}

// the turn is told to a session that subscribed to this one (whatever the rule)
_nodiscard inline bool report_subscriber(const unsigned mask, const cluster::ReportTurn& turn)
{
    if (turn.exited) return (mask & cluster::REPORT_ERRORS) != 0;
    if (!turn.spontaneous) return false;
    if (turn.error || turn.interrupted) return (mask & cluster::REPORT_ERRORS) != 0;
    return (mask & (turn.waiting ? cluster::REPORT_STEPS : cluster::REPORT_ENDS)) != 0;
}

// "steps,errors,ends", "all", "none": the mask of a subscription; -1: a word not known
_nodiscard inline int report_mask(const std::string& words)
{
    int mask = 0;
    std::string word;
    for (std::size_t i = 0; i <= words.size(); ++i) {
        if (i < words.size() && words[i] != ',' && words[i] != ' ') {
            word += words[i];
            continue;
        }
        if (word == "steps") mask |= static_cast<int>(cluster::REPORT_STEPS);
        else if (word == "errors") mask |= static_cast<int>(cluster::REPORT_ERRORS);
        else if (word == "ends") mask |= static_cast<int>(cluster::REPORT_ENDS);
        else if (word == "all") mask = static_cast<int>(cluster::REPORT_STEPS | cluster::REPORT_ERRORS | cluster::REPORT_ENDS);
        else if (!word.empty() && word != "none") return -1;
        word.clear();
    }
    return mask;
}
} // namespace end

#endif /* REPORT_H */
