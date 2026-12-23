/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file VoiceLogic.hpp

File Description:
##  Decisions of the voice and of the interrupt key, without
##  state of the cluster: noise heard, command words, state of
##  the microphone, session on screen, what Ctrl+C does next
\**************************************************************/

#ifndef VOICELOGIC_H
    #define VOICELOGIC_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>    // _cold, _nodiscard
    #include <functional>         // std::function
    #include <cstdint>            // std::int64_t
    #include <utility>            // std::pair
    #include <string>             // std::string
    #include <vector>             // std::vector
    #include <map>                // std::map

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct VoiceMatch {
    std::string action;             // "cancel", "send"... empty: not a command word
    std::string word;               // the word of the list it was taken as
    bool exact = false;             // false: taken as close to it (told to the user)
};

struct VoiceRoute {
    std::string target;             // "": the session on screen when it is sent
    std::string text;
    bool named = false;             // said in the sentence: fixed
};

struct Microphone {
    bool known = false;             // the tool answered
    bool muted = false;
    bool zero = false;              // volume 0
};

struct Front {
    std::string session;            // the one it shows
    int focused = -1;               // 1: in front, 0: not, -1: not told
    std::int64_t input = 0;         // unix ms of the last key / click of the user there
    std::int64_t seen = 0;          // unix ms of its last word to the core
};

struct InterruptState {
    bool voice = false;             // a transcription waits (never the live text)
    bool selection = false;         // text selected in the prompt
    bool written = false;           // a prompt written
    bool speaking = false;          // an answer read aloud
    bool working = false;           // a turn runs in the session shown
};

struct InterruptMemory {
    std::int64_t dropped = 0;       // unix ms: the last press dropped voice text (0: it did something else)
    std::int64_t asked = 0;         // unix ms: "again to quit" told
};

enum class InterruptStep {DropVoice, Copy, Clear, StopReading, StopTurn, AskQuit, Quit};

//----------------------------------------------------------------//
/* FUNCTION */

// nothing to send: no letter nor digit (". ...", "…", "♪")
_cold _nodiscard bool voice_noise(const std::string& text);

// a sentence said alone against the words of each action: exact, else (tolerant) the closest one by its French sound
// or a few letters; two actions equally close: none
_cold _nodiscard cluster::VoiceMatch voice_match(const std::string& said, const std::vector<std::pair<std::string, std::vector<std::string>>>& actions, const bool tolerant);

// the session named in a sentence ("session <name> ..." / "<name>: ..."), else rest as its target; lookup: the id and the name
// of the session called that way (id empty: none)
_cold _nodiscard cluster::VoiceRoute voice_route(const std::string& text, const std::string& rest, const std::function<std::pair<std::string, std::string>(const std::string&)>& lookup);

// the output of `wpctl get-volume` / of `pactl get-source-mute` + `get-source-volume`
_cold _nodiscard cluster::Microphone microphone_wpctl(const std::string& out);
_cold _nodiscard cluster::Microphone microphone_pactl(const std::string& mute, const std::string& volume);

// the default microphone of this computer: the warning when muted / at volume 0, empty: fine or not known (runs
// wpctl, else pactl: a few seconds at worst, never on the thread of an interface)
_cold _nodiscard std::string microphone_warning(void);

// the session of the interface the user used last (never one not in front, nor one gone silent), empty: none
_cold _nodiscard std::string front_session(const std::map<std::string, cluster::Front>& fronts, const std::int64_t now);

// voice text may be dropped by this press: not right after a press that dropped some (never two eaten in a row,
// 10 s: a press this soon after one that dropped goes further)
_cold _nodiscard inline bool voice_droppable(const cluster::InterruptMemory& memory, const std::int64_t now) {return memory.dropped == 0 || now - memory.dropped >= 10000;};

// what the interrupt key does now, memory updated
_cold _nodiscard cluster::InterruptStep interrupt_step(const cluster::InterruptState& state, cluster::InterruptMemory& memory, const std::int64_t now);

} // namespace end

#endif /* VOICELOGIC_H */
