/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file VoiceLogic.cpp

File Description:
##  Decisions of the voice and of the interrupt key, without
##  state of the cluster: noise heard, command words, state of
##  the microphone, session on screen, what Ctrl+C does next
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/voice/VoiceLogic.hpp"
#include "cluster/voice/Vocabulary.hpp"
#include "cluster/base/Tools.hpp"
#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <array>
#include <regex>

static constexpr std::int64_t FRONT_STALE_MS = 40000;    // an interface silent this long is gone (it syncs every 10 s)
static constexpr std::int64_t QUIT_AGAIN_MS = 2000;

/* noise */
_cold static bool letter_(const std::uint32_t c)
{
    // the alphabets and syllabaries, never punctuation, symbols nor emoji
    if (c < 0x80) return std::isalnum(static_cast<int>(c)) != 0;
    if (c == 0xAA || c == 0xB5 || c == 0xBA) return true;
    if (c >= 0xC0 && c <= 0x24F) return c != 0xD7 && c != 0xF7;
    return (c >= 0x370 && c <= 0x1FFF) || (c >= 0x2C00 && c <= 0x2DFF) || (c >= 0x3040 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFDFF)
        || (c >= 0xFE70 && c <= 0xFEFF) || (c >= 0xFF10 && c <= 0xFF5A) || (c >= 0x20000 && c <= 0x3FFFF);
}

_cold bool cluster::voice_noise(const std::string& text)
{
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        const std::size_t size = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
        std::uint32_t code = size == 1 ? lead : lead & (0x3F >> (size - 1));
        for (std::size_t k = 1; k < size && i + k < text.size(); ++k)
            code = (code << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        if (letter_(code)) return false;
        i += size;
    }
    return true;
}

/* command words */
_cold static std::string collapsed_(const std::string& key)
{
    std::string out;
    for (const char c: key)
        if (out.empty() || out.back() != c) out += c;
    return out;
}

_cold static std::string sound_(const std::string& key)
{
    // roughly how it sounds in French: double letters, nasals (en / an / on -> N) and silent endings told apart no more
    std::string in = collapsed_(key);
    std::replace(in.begin(), in.end(), 'y', 'i');
    const std::string vowels = "aeiou";
    std::string out;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const bool nasal = (in[i] == 'a' || in[i] == 'e' || in[i] == 'o') && i + 1 < in.size() && (in[i + 1] == 'n' || in[i + 1] == 'm')
            && (i + 2 == in.size() || vowels.find(in[i + 2]) == std::string::npos);
        out += nasal ? 'N' : in[i];
        if (nasal) ++i;
    }
    if (out.size() >= 5 && (out.ends_with("ez") || out.ends_with("er") || out.ends_with("es"))) out.resize(out.size() - 2);
    else if (out.size() >= 4 && std::string("estx").find(out.back()) != std::string::npos) out.pop_back();
    return collapsed_(out);
}

_cold static std::size_t edits_(const std::string& a, const std::string& b)
{
    // letters added, removed, changed, or two neighbours swapped: one each
    std::vector<std::vector<std::size_t>> d(a.size() + 1, std::vector<std::size_t>(b.size() + 1, 0));
    for (std::size_t i = 0; i <= a.size(); ++i)
        d[i][0] = i;
    for (std::size_t j = 0; j <= b.size(); ++j)
        d[0][j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i)
        for (std::size_t j = 1; j <= b.size(); ++j) {
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
        }
    return d[a.size()][b.size()];
}

_cold static int distance_rank_(const std::string& said, const std::string& word)
{
    // 0 exact, 1 same sound, 2 one edit, 4 two edits, -1 too far
    if (said == word) return 0;
    const std::size_t shortest = std::min(said.size(), word.size());
    if (shortest <= 3) return -1; // "bon", "oui", "go": told apart by one letter only
    const std::string sound = sound_(said);
    if (sound.size() >= 4 && sound == sound_(word)) return 1;
    const std::size_t allowed = shortest >= 8 ? 2 : 1;
    if (std::max(said.size(), word.size()) - shortest > allowed) return -1;
    const std::size_t edits = edits_(said, word);
    return edits > allowed ? -1 : edits == 1 ? 2 : 4;
}

_cold static bool ordinary_(const std::string& key)
{
    // real words one letter away from a command word: a text, never a command unless listed as one
    static const std::array<std::string_view, 10> ordinary = {"step", "shop", "annuel", "envie", "sens", "sent", "valise", "vase", "abord", "cancer"};
    return std::find(ordinary.begin(), ordinary.end(), key) != ordinary.end();
}

_cold cluster::VoiceMatch cluster::voice_match(const std::string& said, const std::vector<std::pair<std::string, std::vector<std::string>>>& actions, const bool tolerant)
{
    const std::string key = cluster::vocabulary_key(said);
    cluster::VoiceMatch best;
    int rank = -1;
    bool tie = false;
    if (key.empty()) return best;
    for (const std::pair<std::string, std::vector<std::string>>& action: actions)
        for (const std::string& word: action.second) {
            const std::string other = cluster::vocabulary_key(word);
            const int found = other.empty() ? -1 : tolerant ? distance_rank_(key, other) : key == other ? 0 : -1;
            if (found < 0 || (rank >= 0 && found > rank) || (found > 0 && ordinary_(key))) continue;
            if (found == rank) {
                tie = tie || (action.first != best.action && found > 0); // exact in two lists: the first one
                continue;
            }
            best = {action.first, word, found == 0};
            rank = found;
            tie = false;
        }
    return tie ? cluster::VoiceMatch{} : best;
}

/* target */
_cold cluster::VoiceRoute cluster::voice_route(const std::string& text, const std::string& rest, const std::function<std::pair<std::string, std::string>(const std::string&)>& lookup)
{
    static const std::regex keyword(R"(^session\s+([\w.-]+)[\s:,]+(.+)$)", std::regex::icase);
    static const std::regex named(R"(^([\w.-]+)\s*:\s*(.+)$)", std::regex::icase);
    std::smatch match;
    if (std::regex_match(text, match, keyword)) {
        const std::string id = lookup(match[1].str()).first;
        if (!id.empty()) return {id, match[2].str(), true}; // else not a session name: the whole sentence, no name
    } else if (std::regex_match(text, match, named)) {
        // "<name>: ..." only for the exact id / name of a session (a first word of the sentence is not one)
        const std::string word = cluster::lower(match[1].str());
        const auto &[id, name] = lookup(word);
        if (!id.empty() && (id == word || cluster::lower(name) == word)) return {id, match[2].str(), true};
    }
    return {rest, text, false};
}

/* microphone */
_cold cluster::Microphone cluster::microphone_wpctl(const std::string& out)
{
    // "Volume: 0.40 [MUTED]" (a decimal comma with some locales)
    cluster::Microphone microphone;
    const std::size_t at = out.find("Volume:");
    if (at == std::string::npos) return microphone;
    std::string value = cluster::trim(out.substr(at + 7));
    std::replace(value.begin(), value.end(), ',', '.');
    if (value.empty() || !std::isdigit(static_cast<unsigned char>(value.front()))) return microphone;
    microphone.known = true;
    microphone.muted = out.find("[MUTED]") != std::string::npos;
    microphone.zero = value.substr(0, value.find(' ')).find_first_not_of("0.\n") == std::string::npos;
    return microphone;
}

_cold cluster::Microphone cluster::microphone_pactl(const std::string& mute, const std::string& volume)
{
    // "Mute: yes" and "Volume: front-left: 0 /   0% / -inf dB,   front-right: ..."
    cluster::Microphone microphone;
    if (mute.find("Mute:") == std::string::npos) return microphone;
    microphone.known = true;
    microphone.muted = mute.find("Mute: yes") != std::string::npos;
    std::size_t channels = 0;
    std::size_t silent = 0;
    for (std::size_t at = volume.find('%'); at != std::string::npos; at = volume.find('%', at + 1)) {
        std::size_t start = at;
        while (start > 0 && std::isdigit(static_cast<unsigned char>(volume[start - 1])))
            --start;
        if (start == at) continue;
        ++channels;
        if (std::atoi(volume.substr(start, at - start).c_str()) == 0) ++silent;
    }
    microphone.zero = channels > 0 && silent == channels;
    return microphone;
}

_cold static std::string warning_(const cluster::Microphone& microphone, const std::string& unmute, const std::string& louder)
{
    if (!microphone.muted && !microphone.zero) return "";
    return std::string("the microphone is ") + (microphone.muted ? "muted" : "at volume 0") + ", nothing can be heard: "
        + (microphone.muted ? unmute : "") + (microphone.muted && microphone.zero ? " && " : "") + (microphone.zero ? louder : "");
}

_cold std::string cluster::microphone_warning(void)
{
    const std::vector<std::pair<std::string, std::string>> plain = {{"LC_ALL", "C"}}; // their words read as written
    if (cluster::has_command("wpctl")) {
        const cluster::Microphone microphone = cluster::microphone_wpctl(cluster::capture_env({"wpctl", "get-volume", "@DEFAULT_AUDIO_SOURCE@"}, plain, "", 2).out);
        if (microphone.known)
            return warning_(microphone, "wpctl set-mute @DEFAULT_AUDIO_SOURCE@ 0", "wpctl set-volume @DEFAULT_AUDIO_SOURCE@ 1.0");
    }
    if (!cluster::has_command("pactl")) return "";
    return warning_(cluster::microphone_pactl(cluster::capture_env({"pactl", "get-source-mute", "@DEFAULT_SOURCE@"}, plain, "", 2).out,
            cluster::capture_env({"pactl", "get-source-volume", "@DEFAULT_SOURCE@"}, plain, "", 2).out),
        "pactl set-source-mute @DEFAULT_SOURCE@ 0", "pactl set-source-volume @DEFAULT_SOURCE@ 100%");
}

/* the session on screen */
_cold std::string cluster::front_session(const std::map<std::string, cluster::Front>& fronts, const std::int64_t now)
{
    const cluster::Front* best = nullptr;
    for (const auto &[client, front]: fronts) {
        if (front.session.empty() || front.focused == 0) continue;
        if (!client.empty() && now - front.seen > FRONT_STALE_MS) continue; // "": the interface of the core itself
        if (best == nullptr || front.input > best->input || (front.input == best->input && front.focused > best->focused)) best = &front;
    }
    return best == nullptr ? "" : best->session;
}

/* the interrupt key */
_cold cluster::InterruptStep cluster::interrupt_step(const cluster::InterruptState& state, cluster::InterruptMemory& memory, const std::int64_t now)
{
    if (state.voice && cluster::voice_droppable(memory, now)) {
        memory.dropped = now;
        memory.asked = 0;
        return cluster::InterruptStep::DropVoice;
    }
    memory.dropped = 0;
    const bool again = memory.asked != 0 && now - memory.asked < QUIT_AGAIN_MS;
    memory.asked = 0;
    if (state.selection) return cluster::InterruptStep::Copy;
    if (state.written) return cluster::InterruptStep::Clear;
    if (state.speaking && !state.working) return cluster::InterruptStep::StopReading; // read after its turn: stopped like a running one
    if (state.working) return cluster::InterruptStep::StopTurn;
    if (again) return cluster::InterruptStep::Quit;
    memory.asked = now;
    return cluster::InterruptStep::AskQuit;
}
