/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file voice_logic.cpp

File Description:
##  Unit test of the decisions of the voice and of the interrupt
##  key (cluster/voice/VoiceLogic.hpp): noise, send / cancel words,
##  target of a transcription, Ctrl+C, muted microphone (with a
##  fake wpctl). No framework: exit code 0 = ok.
\**************************************************************/

#define _Attribute

#include <utils/utils.hpp>
#include "cluster/voice/VoiceLogic.hpp"
#include <filesystem>
#include <functional>
#include <unistd.h>
#include <iostream>
#include <fstream>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <string>
#include <vector>
#include <map>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL line " << line << ": " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static const std::vector<std::pair<std::string, std::vector<std::string>>> words = {
    {"cancel", {"annule", "annuler", "stop", "laisse tomber", "oublie", "cancel", "abort", "never mind"}},
    {"send", {"envoie", "envoyer", "envoie le", "valide", "valider", "vas-y", "go", "send", "send it"}}};

static void test_noise(void)
{
    for (const char* noise: {"", " ", ". ...", "…", "?!", "♪", " - ", "« » !", "🎙."})
        check(cluster::voice_noise(noise), std::string("noise: ") + noise, __LINE__);
    for (const char* text: {"é", "a", "3", "ok.", "... oui", "ça", "Ω"})
        check(!cluster::voice_noise(text), std::string("text: ") + text, __LINE__);
}

static void test_words(void)
{
    const std::map<std::string, std::string> hits = {{"envoie", "send"}, {"Envoie.", "send"}, {"envoi", "send"}, {"envoit", "send"},
        {"envoyez", "send"}, {"on voit", "send"}, {"On voit", "send"}, {"en voie", "send"}, {"en voix", "send"}, {"vas y", "send"},
        {"vasy", "send"}, {"vas-y", "send"}, {"Envoyer !", "send"}, {"enovie", "send"}, {"sende", "send"}, {"go", "send"},
        {"annule", "cancel"}, {"anule", "cancel"}, {"a nul", "cancel"}, {"A nul.", "cancel"}, {"annuler", "cancel"}, {"annulez", "cancel"},
        {"annulé", "cancel"}, {"cancle", "cancel"}, {"stpo", "cancel"}, {"laisse tomber", "cancel"}};
    for (const auto &[said, action]: hits)
        check(cluster::voice_match(said, words, true).action == action, "hit: " + said, __LINE__);
    for (const char* said: {"bon", "oui", "non", "stock", "vois", "vas", "no", "ok", "on va", "on voit bien", "envoie un mail à Paul",
            "Essaye", "essaie", "send me", "merci", "ensuite", "salut", "voila", ". ...", "step", "Shop.", "annuel", "envie",
            "sens", "sent", "valise", "vase", "abord", "cancer"})
        check(cluster::voice_match(said, words, true).action.empty(), std::string("no hit: ") + said, __LINE__);
    CHECK(cluster::voice_match("step", {{"cancel", {"step"}}}, true).action == "cancel"); // a listed word stays one
    // nothing waits: the exact words only
    for (const char* said: {"on voit", "envoi", "anule", "stpo"})
        check(cluster::voice_match(said, words, false).action.empty(), std::string("strict: ") + said, __LINE__);
    CHECK(cluster::voice_match("Envoie", words, false).action == "send");
    CHECK(cluster::voice_match("vas y", words, false).action == "send");
    // told when it was only close
    CHECK(cluster::voice_match("envoie", words, true).exact);
    CHECK(!cluster::voice_match("on voit", words, true).exact);
    // as close to both: neither, the sentence stays a text
    const std::vector<std::pair<std::string, std::vector<std::string>>> close = {{"cancel", {"porte"}}, {"send", {"perte"}}};
    CHECK(cluster::voice_match("parte", {{"cancel", {"porte"}}, {"send", {"carte"}}}, true).action.empty());
    CHECK(cluster::voice_match("porte", close, true).action == "cancel");
}

static void test_target(void)
{
    const std::function<std::pair<std::string, std::string>(const std::string&)> lookup = [](const std::string& word) -> std::pair<std::string, std::string> {
        if (word == "s2" || word == "api") return {"s2", "api"};
        if (word == "ap") return {"s2", "api"}; // a prefix resolved: not a "<name>:"
        return {};
    };
    // setting current: no target until sent; global: fixed
    CHECK(cluster::voice_route("fix the tests", "", lookup).target.empty());
    CHECK(cluster::voice_route("fix the tests", "g", lookup).target == "g");
    // a session named wins, fixed
    const cluster::VoiceRoute named = cluster::voice_route("Api: fix the tests", "", lookup);
    CHECK(named.target == "s2" && named.text == "fix the tests" && named.named);
    CHECK(cluster::voice_route("session api, fix the tests", "g", lookup).target == "s2");
    CHECK(cluster::voice_route("ap: hello", "", lookup).target.empty());
    CHECK(cluster::voice_route("note: hello", "", lookup).text == "note: hello");

    const std::int64_t now = 1000000;
    std::map<std::string, cluster::Front> fronts;
    CHECK(cluster::front_session(fronts, now).empty());                     // no front-end
    fronts["tty"] = {"s1", 1, now - 5000, now};
    CHECK(cluster::front_session(fronts, now) == "s1");
    fronts["tty"].session = "s3";                                           // switched before it is sent
    CHECK(cluster::front_session(fronts, now) == "s3");
    fronts["web:a"] = {"s4", 1, now - 1000, now};                           // the latest input wins
    CHECK(cluster::front_session(fronts, now) == "s4");
    fronts["web:a"].focused = 0;                                            // not in front
    CHECK(cluster::front_session(fronts, now) == "s3");
    fronts["web:a"] = {"s4", 1, now - 1000, now - 60000};                   // gone silent
    CHECK(cluster::front_session(fronts, now) == "s3");
    fronts["tty"].focused = 0;
    CHECK(cluster::front_session(fronts, now).empty());                     // none focused
    fronts = {{"", {"s5", -1, 0, now - 600000}}};                           // the interface of the core: never stale
    CHECK(cluster::front_session(fronts, now) == "s5");
}

static cluster::InterruptStep step(const cluster::InterruptState& state, cluster::InterruptMemory& memory, const std::int64_t now)
{
    return cluster::interrupt_step(state, memory, now);
}

static void test_interrupt(void)
{
    const cluster::InterruptState idle{};
    const cluster::InterruptState busy{false, false, false, false, true};
    const cluster::InterruptState spoken{true, false, false, false, true};   // a transcription waits, a turn runs
    cluster::InterruptMemory memory;
    CHECK(step(busy, memory, 1000) == cluster::InterruptStep::StopTurn);     // noise only: never a waiting text
    // a real transcription: dropped once, then the turn stopped even with new voice text
    memory = {};
    CHECK(step(spoken, memory, 1000) == cluster::InterruptStep::DropVoice);
    CHECK(step(spoken, memory, 2500) == cluster::InterruptStep::StopTurn);
    // no turn: dropped, then again to quit, then quit
    memory = {};
    CHECK(step({true, false, false, false, false}, memory, 1000) == cluster::InterruptStep::DropVoice);
    CHECK(step(idle, memory, 1500) == cluster::InterruptStep::AskQuit);
    CHECK(step(idle, memory, 2000) == cluster::InterruptStep::Quit);
    memory = {};
    CHECK(step(idle, memory, 1000) == cluster::InterruptStep::AskQuit);
    CHECK(step(idle, memory, 9000) == cluster::InterruptStep::AskQuit);      // too late: asked again
    memory = {};
    CHECK(step({false, true, true, false, true}, memory, 1000) == cluster::InterruptStep::Copy);
    CHECK(step({false, false, true, false, true}, memory, 1000) == cluster::InterruptStep::Clear);
    CHECK(step({false, false, false, true, false}, memory, 1000) == cluster::InterruptStep::StopReading);
    CHECK(step({false, false, false, true, true}, memory, 1000) == cluster::InterruptStep::StopTurn);
}

static void test_microphone(void)
{
    CHECK(cluster::microphone_wpctl("Volume: 0.00 [MUTED]\n").muted);
    CHECK(cluster::microphone_wpctl("Volume: 0.00\n").zero);
    CHECK(!cluster::microphone_wpctl("Volume: 0,40\n").zero);
    CHECK(cluster::microphone_wpctl("Volume: 0.40 [MUTED]\n").muted);
    CHECK(!cluster::microphone_wpctl("").known);
    CHECK(cluster::microphone_pactl("Mute: yes\n", "Volume: front-left: 30000 /  46% / -20 dB").muted);
    CHECK(cluster::microphone_pactl("Mute: no\n", "Volume: front-left: 0 /   0% / -inf dB,   front-right: 0 /   0% / -inf dB").zero);
    CHECK(!cluster::microphone_pactl("Mute: no\n", "Volume: mono: 65536 / 100% / 0,00 dB").zero);
    CHECK(!cluster::microphone_pactl("", "").known);

    // the warning with a fake wpctl (never the one of this computer)
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("xcluster-voice-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    const std::function<void(const std::string&)> fake = [&dir](const std::string& answer) {
        std::ofstream(dir / "wpctl") << "#!/bin/sh\necho '" << answer << "'\n";
        std::filesystem::permissions(dir / "wpctl", std::filesystem::perms::owner_all);
    };
    const char* path = std::getenv("PATH");
    const std::string before = path == nullptr ? "" : path;
    (void)::setenv("PATH", (dir.string() + ":/usr/bin:/bin").c_str(), 1);              // the fake first ("sh" still found)
    fake("Volume: 0.40 [MUTED]");
    CHECK(cluster::microphone_warning().starts_with("the microphone is muted"));
    fake("Volume: 0.00");
    CHECK(cluster::microphone_warning().starts_with("the microphone is at volume 0"));
    fake("Volume: 0.40");
    CHECK(cluster::microphone_warning().empty());
    (void)::setenv("PATH", "/nonexistent", 1);
    CHECK(cluster::microphone_warning().empty());                            // no tool: nothing said
    (void)::setenv("PATH", before.c_str(), 1);
    std::filesystem::remove_all(dir);
}

int main(void)
{
    test_noise();
    test_words();
    test_target();
    test_interrupt();
    test_microphone();
    if (failures == 0) std::cout << "ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
