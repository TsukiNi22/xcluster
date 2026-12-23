/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Voice.hpp

File Description:
##  Voice of the global session: voice-listen (push-to-talk or
##  automatic, wake word, only the user's voice), confirmation of
##  the transcription, routing to a session, spoken summaries
\**************************************************************/

#ifndef CLUSTER_VOICE_H
    #define CLUSTER_VOICE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>             // _cold, _nodiscard
    #include "../manager/Manager.hpp"      // cluster::Manager
    #include "VoiceLogic.hpp"              // cluster::VoiceMatch
    #include "Vocabulary.hpp"              // cluster::Term
    #include <filesystem>                  // std::filesystem::file_time_type
    #include <atomic>                      // std::atomic
    #include <thread>                      // std::thread
    #include <string>                      // std::string
    #include <vector>                      // std::vector
    #include <mutex>                       // std::mutex

    //----------------------------------------------------------------//
    /* DEFINE */

    #define VOICE_RELEASE_MS 20000 // push mode closed that long: voice-listen stopped, the microphone released

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct Pending {
    std::string text;
    std::string target;             // session id
    std::int64_t deadline = 0;      // unix ms: sent at this time
    bool paused = false;            // the user speaks: its countdown stopped (full again after the new text)
    bool follow = false;            // no session named: the one on screen when it is sent ([voice] target = current)
};

//----------------------------------------------------------------//
/* FUNCTION */

// what is missing for the voice, with the command to fix it (tools, enrollment, voices, speech models, engines, API keys)
_cold _nodiscard std::vector<std::string> voice_missing(const cluster::Config& config);

//----------------------------------------------------------------//
/* CLASS */

class Voice {
    private:
        cluster::Manager& _manager;
        mutable std::mutex _mutex;
        std::recursive_mutex _lifecycle;            // start / stop / toggle: the key, the tick, an action (never the listener)
        std::thread _listener;
        std::atomic<std::thread::id> _listenThread{};  // its thread: an action said aloud never joins itself
        std::atomic<std::int64_t> _idleSince{0};    // unix ms: started or closed (push mode: released after VOICE_RELEASE_MS)
        std::atomic<bool> _listening{false};       // voice-listen runs (its model is loaded once: ~10 s)
        std::atomic<bool> _ready{false};           // its model is loaded ("voice-listen: ready")
        std::int64_t _loadStart = cluster::now();   // voice-listen started: its model loading since
        std::atomic<bool> _open{false};            // push mode: F5 opened the listening
        std::atomic<bool> _paused{false};          // auto / wake modes: listening stopped by the key
        std::atomic<std::int64_t> _graceUntil{0};  // push mode: a sentence ending just after F5 is kept
        std::atomic<std::int64_t> _lastStart{0};
        std::atomic<pid_t> _listenPid{-1};
        std::atomic<pid_t> _sayPid{-1};
        std::vector<cluster::Pending> _pending;
        std::string _partial;
        std::atomic<std::uint64_t> _version{0};
        std::atomic<std::int64_t> _armedUntil{0};  // wake mode: unix ms until which the next sentence is the command
        std::vector<cluster::Term> _fileTerms;      // the vocabulary file and the projects of the map (read again when changed)
        std::filesystem::file_time_type _fileTime{};
        std::filesystem::file_time_type _machineTime{};
        std::string _model;                         // the speech model voice-listen was started on ([voice] listen_model)
        double _endSilence = 0.0;                   // and its end of a sentence ([voice] end_silence)
        std::string _language;                      // and the language spoken ([voice] listen_language)
        std::string _askSpoken;                     // the question of an agent read aloud (request:index)
        std::atomic<std::int64_t> _lastSound{0};    // unix ms of the last "…" / live text: the user speaks (nothing sent)
        std::string _shown;                         // the session a transcription without a name goes to (a change: redrawn)
        std::thread _checker;                       // the microphone asked to wpctl / pactl, never on an interface
        std::atomic<bool> _checking{false};
        std::atomic<bool> _micTell{false};          // the listening just opened by the key: a muted microphone told again
        std::atomic<std::int64_t> _micChecked{0};
        std::string _silent;                        // the microphone muted / at volume 0: the warning (_mutex)

        // ---------- Pre-Function -------- //
        _cold void listen_(void);
        _cold void heard_(const std::string& text);
        _cold void dispatch_(const cluster::Pending& pending);
        _cold void say_(const std::string& text);
        _cold _nodiscard std::string clickAction_(const std::string& text);    // an action shown, said by its label: clicked (what it did)
        _cold _nodiscard bool command_(const std::string& text);    // cancel / send words said alone: done (true)
        _cold _nodiscard std::string screen_(void) const;           // the session on screen, the global one without any
        _cold void checkMicrophone_(void);                          // muted / volume 0: told and kept (its own thread)
        _cold _nodiscard std::vector<cluster::Term> terms_(void);   // the vocabulary now (file, projects, sessions, user)
        _cold _nodiscard cluster::Json remote_(void) const;         // an interface of the core: the state of its voice (last sync)
        _cold bool forward_(const std::string& action, const std::string& text = "");    // an interface: run by the voice of its core (true)

        // ---------- Function -------- //
        _cold _nodiscard inline bool onListener_(void) const {return std::this_thread::get_id() == this->_listenThread.load();};

    public:
        // ---------- Pre-Function -------- //
        _cold void start(void);             // starts listening (auto / wake modes: always, push mode: key pressed)
        _cold void stop(void);
        _cold void toggle(void);            // push-to-talk key (press: listen, press again: stop)
        _cold void tick(void);              // sends the confirmed transcriptions
        _cold void confirm(void);           // send the pending transcription now
        _cold void cancel(void);            // drop them all
        _cold void cancelLast(void);        // drop the last one
        _cold void edit(const std::string& text);
        _cold void speak(const std::string& text);
        _cold void mute(void);
        // the web access: a sentence recorded by the browser - the voice word it is (cancel / send / none; waiting: a
        // transcription waits there, a close word taken too), where it goes; voice-say and its arguments for a text
        // (engine, voice of its language, Piper fallback)
        _cold _nodiscard cluster::VoiceMatch voiceWord(const std::string& text, const bool waiting) const;
        _cold _nodiscard cluster::VoiceRoute route(const std::string& text) const;
        _cold _nodiscard bool waiting(void) const;          // a transcription waits to be sent (never the live text)
        _nodiscard std::string silent(void) const;          // the warning of a muted microphone, empty: fine
        _cold _nodiscard std::vector<std::string> sayArgs(const std::string& text) const;
        _nodiscard bool armed(void) const;                 // wake mode: the wake phrase was just heard
        _nodiscard std::vector<cluster::Pending> pending(void) const;
        _cold _nodiscard cluster::Json json(void) const;   // its state for the interfaces of the core (their sync)
        // push mode: F5 pressed; other modes: voice-listen runs (an interface: the voice of its core)
        _nodiscard bool listening(void) const;
        _cold void halt(void);          // the quit: nothing listens or speaks any more (the object stays, a request of the page may still ask it)

        // ---------- Function -------- //
        // an interface of the core: the state of the voice of its core
        _nodiscard inline bool ready(void) const            {return this->_manager.replica() ? this->remote_().value("ready", false) : this->_ready.load();};
        _nodiscard inline bool running(void) const          {return this->_manager.replica() ? this->remote_().value("running", false) : this->_listening.load();};
        _nodiscard inline bool speaking(void) const         {return this->_manager.replica() ? this->remote_().value("speaking", false) : this->_sayPid > 0;};
        _nodiscard inline std::uint64_t version(void) const {return this->_manager.replica() ? this->remote_().value("version", std::uint64_t{0}) : this->_version.load();};
        _cold _nodiscard inline std::string correct(const std::string& text) {return cluster::vocabulary_correct(text, this->terms_());}; // the proper names written back
        _cold _nodiscard inline std::vector<std::string> setup(void) const   {return cluster::voice_missing(this->_manager.config());}; // what is missing

        // ---------- Constructor -------- //
        _cold Voice(cluster::Manager& manager);

        // ----------- Destructor --------- //
        _cold ~Voice();
};

} // namespace end

#endif /* CLUSTER_VOICE_H */
