/**************************************************************\
Edition:
##  @date 17/12/2026 by @author Tsukini

File Name:
##  @file Translate.hpp

File Description:
##  The translated view ([language], task 13): what the sessions
##  write in English shown in the user's language, display only
##  (the models read the originals), tagged; a local engine at
##  once (templates/translate.py), a small model on what is read
\**************************************************************/

#ifndef TRANSLATE_H
    #define TRANSLATE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>      // _cold, _nodiscard
    #include "../base/Types.hpp"    // cluster::Json
    #include <condition_variable>   // std::condition_variable
    #include <filesystem>           // std::filesystem::file_time_type
    #include <optional>             // std::optional
    #include <string>               // std::string
    #include <thread>               // std::thread
    #include <atomic>               // std::atomic
    #include <vector>               // std::vector
    #include <mutex>                // std::mutex
    #include <deque>                // std::deque
    #include <map>                  // std::map
    #include <set>                  // std::set

    //----------------------------------------------------------------//
    /* CLASS */

namespace cluster { // namespace start

class Manager;

// worth translating for this reader: letters, not code alone, not already in their language
_nodiscard bool translatable(const std::string& text, const std::string& target);
// the tag under a translated text: "(translated en→fr)", "(translated en→fr, model)"
_nodiscard inline std::string translated_tag(const std::string& target, const std::string& engine) {return "(translated en→" + target + (engine == "model" ? std::string(", model") : std::string()) + ")";};

class Translator {
    private:
        struct Known {
            std::string text;
            std::string engine;     // local | model
        };

        struct Report {
            std::filesystem::file_time_type changed;
            std::string target;
            std::string out;        // its translation (<data>/translations/<hash>.<target>.md)
            std::size_t glossary = 0; // the list it was made with (_generation)
        };

        cluster::Manager& _manager;
        std::mutex _mutex;
        std::condition_variable _wake;
        std::map<std::string, Known> _known;                // by key (target + text)
        std::deque<std::pair<std::string, std::string>> _queue; // texts to translate, their key when queued
        std::set<std::string> _queued;                      // their keys
        std::set<std::string> _modelDone;                   // the ones the model already did (or tried)
        std::map<std::string, int> _asked;                  // an interface: the texts asked, how many times
        std::map<std::string, Report> _reports;             // the reports translated, by path
        std::vector<std::pair<std::string, std::string>> _glossary; // the merged list: each term flattened, its line
        std::map<std::string, std::string> _keys;           // text -> its key with this list and target
        std::string _keysTarget;
        std::size_t _generation = 0;                        // of the list: one more at each change
        std::mutex _listMutex;                              // one writer of <data>/glossary.txt at a time
        std::atomic<bool> _listed{false};
        std::atomic<bool> _originals{false};                // the originals shown instead (Ctrl+K > Original)
        std::atomic<bool> _stop{false};
        bool _dirty = false;
        std::thread _thread;

        // ---------- Pre-Function -------- //
        _cold void work_(void);                                           // the core: the queue done by batches, the model after the engine
        _cold void fetch_(void);                                          // an interface: what it lacks asked to the core
        _nodiscard std::vector<std::string> local_(const std::vector<std::string>& texts, const std::string& direction); // the engine ("" each: failed)
        _nodiscard std::string model_(const std::string& text, const std::string& target); // the small model ("" failed / capped)
        _nodiscard bool capped_(const double usd);                        // the day's spending of the model would pass its cap (else counted)
        void load_(void);
        void save_(void);
        _cold void list_(const bool names);                                // the glossary: shipped, live names (names), yours; written for the script
        _nodiscard std::string key_(const std::string& text);             // _mutex held: target, text and the entries found in it
        _nodiscard std::optional<cluster::Json> run_(const std::string& python, const std::string& command, const std::string& direction, const cluster::Json& input); // translate.py

    public:
        // ---------- Pre-Function -------- //
        // its translation when known (the core: cached, else queued; an interface: asked to the core, its answer drawn next time)
        _nodiscard std::optional<std::string> get(const std::string& text, const std::string& part = "answers");
        _nodiscard std::string engineOf(const std::string& text);    // the engine of a known translation (local, model): its tag
        _nodiscard cluster::Json lookup(const cluster::Json& texts, const std::string& part); // the core: {text: {text, engine}} known, the others queued
        _nodiscard std::string state(void);                           // "off" | "local bergamot (hybrid) → fr" | "model only: <why the engine is missing>"
        _nodiscard std::string missing(void);                         // why the local engine cannot run ("" ready)
        _nodiscard std::string toEnglish(const std::string& text);   // a prompt in English before the model (blocking; "" failed)
        _nodiscard bool on(const std::string& part = "answers");     // the view on for this part, the originals not asked
        // a report (.md) shown by a session: the path of its translation once whole (its blocks asked meanwhile), else none
        _nodiscard std::optional<std::string> report(const std::string& path);

        // ---------- Function ---------- //
        inline void showOriginals(const bool shown)  {this->_originals = shown;};
        _nodiscard inline bool originals(void) const {return this->_originals.load();};

        // ---------- Constructor -------- //
        _cold explicit Translator(cluster::Manager& manager);

        // ----------- Destructor --------- //
        _cold ~Translator();
};
} // namespace end

#endif /* TRANSLATE_H */
