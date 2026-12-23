/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Marks.cpp

File Description:
##  Actions of the front-ends: the marks of prompts and answers, the recent pictures
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/app/StartMenu.hpp"
#include "cluster/session/External.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/session/Context.hpp"      // cluster::context_cap, context_text
#include "cluster/desktop/Machine.hpp"
#include "cluster/tools/Plugins.hpp"
#include "cluster/agent/Models.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/base/Match.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/ui/Vision.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/base/Cron.hpp"
#include "cluster/web/Web.hpp"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <ctime>
#include <cctype>
#include <regex>
#include <chrono>
#include <mutex>
#include <set>
#include "cluster/ui/actions/ActionsShared.hpp"

namespace cluster::actions_detail { // namespace start

_cold std::string path_target_(const cluster::PathLink& link)
{
    // "<line>:<absolute path>" (0: no line)
    return std::to_string(link.line) + ":" + link.path;
}

} // namespace end

_cold std::vector<cluster::PromptMark> cluster::prompt_marks(const std::string& text, const std::set<std::string>& known)
{
    // @path and ::name after a space / a line start; /word: coloured when it exists, flagged when it is the first word of the prompt and unknown
    // (elsewhere an unknown /word may be a path: left alone); #label / $category that exists ("#" / "$" + it in known); `code` on one line
    // (its backticks in, nothing else marked inside it; ``` fences left alone)
    std::vector<cluster::PromptMark> marks;
    for (std::size_t at = text.find('`'); at != std::string::npos;) {
        const std::size_t open = std::min(text.find_first_not_of('`', at), text.size());
        const std::size_t ticks = open - at;
        std::size_t close = std::string::npos;
        for (std::size_t c = text.find('`', open); c != std::string::npos && ticks < 3;) { // the next run of as many backticks
            const std::size_t after = std::min(text.find_first_not_of('`', c), text.size());
            if (after - c == ticks) {
                close = c;
                break;
            }
            c = text.find('`', after);
        }
        const std::size_t line = text.find('\n', open);
        if (close == std::string::npos || close == open || (line != std::string::npos && line < close)) {
            at = text.find('`', open);
            continue;
        }
        marks.push_back({at, close + ticks, cluster::MarkKind::Code});
        at = text.find('`', close + ticks);
    }
    const std::size_t codes = marks.size();
    const std::function<const cluster::PromptMark*(std::size_t)> inCode = [&marks, codes](const std::size_t at) -> const cluster::PromptMark* {
        for (std::size_t i = 0; i < codes; ++i)
            if (marks[i].start <= at && at < marks[i].end) return &marks[i];
        return nullptr;
    };
    const std::function<bool(const unsigned char)> labelChar = [](const unsigned char c) {return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80;};
    const std::size_t first = text.find_first_not_of(" \n");
    for (std::size_t at = 0; at < text.size();) {
        if (const cluster::PromptMark* code = inCode(at)) {
            at = code->end;
            continue;
        }
        if (at != 0 && text[at - 1] != ' ' && text[at - 1] != '\n') {
            ++at;
            continue;
        }
        std::size_t end = std::min(text.find_first_of(" \n", at), text.size());
        if (text[at] == '@') // a path: "\ " is a space of its name (Rail\ Empire/), the mark goes on
            while (end < text.size() && text[end] == ' ' && text[end - 1] == '\\')
                end = std::min(text.find_first_of(" \n", end + 1), text.size());
        for (std::size_t i = 0; i < codes; ++i) // a word runs into a `code`: cut there
            if (marks[i].start > at && marks[i].start < end) end = marks[i].start;
        if (text[at] == '@') marks.push_back({at, end, cluster::MarkKind::File});
        else if (text.compare(at, 2, "::") == 0) { // its punctuation after left out, as its link in the transcript
            // its " (s12)" after it in the same mark (cluster::session_refs): a few bytes past the word
            const std::vector<cluster::SessionRef> refs = cluster::session_refs(text.substr(at, std::min(text.size(), end + 12) - at));
            if (!refs.empty() && refs.front().start == 0) marks.push_back({at, at + refs.front().end, cluster::MarkKind::Session});
        } else if (text[at] == '/' && end - at > 1) {
            const std::string word = cluster::slash_untag(text.substr(at + 1, end - at - 1)); // its hidden id (several of that name) left out
            if (known.contains(word)) marks.push_back({at, end, cluster::MarkKind::Slash});
            else if (at == first && word.find('/') == std::string::npos) marks.push_back({at, end, cluster::MarkKind::Unknown});
        } else if (text[at] == '#' && end - at > 1) { // its punctuation after left out ("#bug," "#bug.")
            std::size_t stop = at + 1;
            while (stop < end && labelChar(static_cast<unsigned char>(text[stop])))
                ++stop;
            while (stop > at + 1 && text[stop - 1] == '.')
                --stop;
            if (stop > at + 1 && known.contains("#" + cluster::lower(text.substr(at + 1, stop - at - 1)))) marks.push_back({at, stop, cluster::MarkKind::Tag});
        } else if (text[at] == '$' && !text.starts_with("!")) { // a session category, coloured like a tag
            const std::size_t stop = cluster::category_word(text, at);
            if (stop > at && stop <= end && known.contains("$" + cluster::lower(text.substr(at + 1, stop - at - 1)))) marks.push_back({at, stop, cluster::MarkKind::Tag});
        }
        at = std::max(end, at + 1);
    }
    std::sort(marks.begin(), marks.end(), [](const cluster::PromptMark& a, const cluster::PromptMark& b) {return a.start < b.start;});
    return marks;
}

_cold std::vector<std::uint8_t> cluster::answer_marks(const std::string& text, const std::set<std::string>& known)
{
    // the answers of a question in the transcript ("question" = "answer (note: ...)".): their tokens marked like a prompt sent, the quotes taken
    // as spaces (the same bytes: the marks stay in place)
    std::string spaced = text;
    std::replace(spaced.begin(), spaced.end(), '"', ' ');
    return cluster::sent_marks(spaced, "", known);
}

_cold static std::vector<std::pair<std::size_t, std::size_t>> paste_ranges_(const std::string& pastes, const std::size_t size)
{
    // the bytes pasted of a prompt sent, as its session keeps them ("paste:a-b,c-d"), inside its text
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    if (!pastes.starts_with("paste:")) return ranges;
    for (const std::string& range: cluster::split(pastes.substr(6), ',')) {
        const std::size_t dash = range.find('-');
        if (dash == std::string::npos) continue;
        try {
            const std::size_t from = std::stoul(range.substr(0, dash));
            const std::size_t to = std::min<std::size_t>(std::stoul(range.substr(dash + 1)), size);
            if (from < to) ranges.emplace_back(from, to);
        } catch (const std::exception&) {} // a range of another shape: none
    }
    return ranges;
}

_cold std::vector<std::uint8_t> cluster::sent_marks(const std::string& text, const std::string& pastes, const std::set<std::string>& known)
{
    // a prompt sent, a mark per byte: 2 what was pasted (its ranges kept by the session: "paste:a-b,c-d"), 1 a token - a /skill or /command
    // that exists, an @file, a ::session, a #label, a `code`, an [Image ...] / [Pasted text ...]
    std::vector<std::uint8_t> marks(text.size(), 0);
    for (const auto &[from, to]: paste_ranges_(pastes, text.size()))
        for (std::size_t i = from; i < to; ++i)
            marks[i] = 2;
    for (const cluster::PromptMark& mark: cluster::prompt_marks(text, known)) {
        if (mark.kind == cluster::MarkKind::Unknown) continue;
        for (std::size_t i = mark.start; i < mark.end && i < text.size(); ++i)
            marks[i] = 1;
    }
    for (const std::string open: {"[Image", "[Pasted text"}) {
        for (std::size_t at = text.find(open); at != std::string::npos; at = text.find(open, at + 1)) {
            const std::size_t close = text.find(']', at);
            if (close == std::string::npos || text.find('\n', at) < close) continue;
            for (std::size_t i = at; i <= close; ++i)
                marks[i] = 1;
        }
    }
    return marks;
}

_cold cluster::SentShown cluster::sent_shown(const std::string& text, const std::string& pastes, const std::set<std::string>& known, const int pasteLines,
    const int pasteChars)
{
    // the prompt as it was written: each [Image: path] the session put for a picture is its [Image #N] again (one number a file, in the
    // order of the text), a paste longer than the prompt keeps inline its [Pasted text #N +L lines] (its bytes kept by the session), the rest as sent
    const std::vector<std::uint8_t> marks = cluster::sent_marks(text, pastes, known);
    std::vector<cluster::SentPart> found; // in the text sent
    for (const auto &[from, to]: paste_ranges_(pastes, text.size())) {
        const std::size_t size = to - from;
        const std::size_t lines = static_cast<std::size_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(from), text.begin() + static_cast<std::ptrdiff_t>(to), '\n')) + 1;
        const bool lineLimit = pasteLines > 0 && lines > static_cast<std::size_t>(pasteLines);
        const bool charLimit = (pasteChars > 0 && size > static_cast<std::size_t>(pasteChars)) || size > 1024U * 1024U;
        if (lineLimit || charLimit) found.push_back({from, to, lines > 1 ? " +" + std::to_string(lines) + " lines]" : " " + std::to_string(size) + " chars]", "", text.substr(from, size)});
    }
    const std::function<bool(std::size_t)> inside = [&found](const std::size_t at) {
        return std::any_of(found.begin(), found.end(), [at](const cluster::SentPart& p) {return !p.text.empty() && at >= p.start && at < p.end;});
    };
    for (std::size_t at = text.find("[Image: /"); at != std::string::npos; at = text.find("[Image: /", at + 1)) {
        const std::size_t close = text.find(']', at);
        if (close == std::string::npos || text.find('\n', at) < close || inside(at)) continue;
        found.push_back({at, close + 1, "", text.substr(at + 8, close - at - 8), ""});
    }
    std::sort(found.begin(), found.end(), [](const cluster::SentPart& a, const cluster::SentPart& b) {return a.start < b.start;});
    cluster::SentShown out;
    std::vector<std::string> pictures; // a number a file
    int pasted = 0;
    std::size_t at = 0;
    for (cluster::SentPart part: found) {
        if (part.start < at) continue; // inside the one before
        out.text += text.substr(at, part.start - at);
        out.marks.insert(out.marks.end(), marks.begin() + static_cast<std::ptrdiff_t>(at), marks.begin() + static_cast<std::ptrdiff_t>(part.start));
        if (part.path.empty()) {
            part.label = "[Pasted text #" + std::to_string(++pasted) + part.label;
        } else {
            std::vector<std::string>::const_iterator it = std::find(pictures.begin(), pictures.end(), part.path);
            if (it == pictures.end()) it = pictures.insert(pictures.end(), part.path);
            part.label = "[Image #" + std::to_string(it - pictures.begin() + 1) + "]";
        }
        at = part.end;
        part.start = out.text.size();
        out.text += part.label;
        part.end = out.text.size();
        out.marks.insert(out.marks.end(), part.label.size(), 1);
        out.parts.push_back(std::move(part));
    }
    out.text += text.substr(std::min(at, text.size()));
    out.marks.insert(out.marks.end(), marks.begin() + static_cast<std::ptrdiff_t>(std::min(at, marks.size())), marks.end());
    if (out.text.starts_with("[voice] ")) { // the mark is for the agent
        out.text.erase(0, 8);
        out.marks.erase(out.marks.begin(), out.marks.begin() + 8);
        for (cluster::SentPart& part: out.parts) {
            part.start = part.start >= 8 ? part.start - 8 : 0;
            part.end = part.end >= 8 ? part.end - 8 : 0;
        }
    }
    return out;
}

namespace cluster::actions_detail { // namespace start

_cold std::vector<std::filesystem::path> recent_pictures_(void)
{
    // the newest pictures of the folder of the pictures of the user (XDG_PICTURES_DIR, ~/Pictures, ~/Images) and of its folders of
    // screenshots (never its other folders: private ones), read again after 10 s at most
    static std::mutex mutex;
    static std::int64_t readAt = 0;
    static std::vector<std::filesystem::path> kept;
    std::lock_guard<std::mutex> lock(mutex);
    if (cluster::now() - readAt < 10) return kept;
    readAt = cluster::now();
    std::vector<std::filesystem::path> roots;
    std::ifstream dirs(cluster::expand_home("~/.config/user-dirs.dirs"));
    for (std::string line; std::getline(dirs, line);) {
        if (!line.starts_with("XDG_PICTURES_DIR=")) continue;
        std::string value = line.substr(17);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (value.starts_with("$HOME/")) roots.push_back(cluster::expand_home("~") / value.substr(6));
        else roots.emplace_back(value);
    }
    for (const char* name: {"~/Pictures", "~/Images"})
        roots.push_back(cluster::expand_home(name));
    static const std::set<std::string> extensions = {".png", ".jpg", ".jpeg", ".gif", ".webp"};
    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> found;
    std::set<std::filesystem::path> seen;
    const std::function<bool(const std::string&)> shots = [](const std::string& name) {
        const std::string low = cluster::lower(name);
        return low.find("screenshot") != std::string::npos || low.find("capture") != std::string::npos || low.find("screen") != std::string::npos;
    };
    const std::function<void(const std::filesystem::path&, const int)> scan = [&](const std::filesystem::path& dir, const int depth) {
        std::error_code error;
        if (!seen.insert(dir.lexically_normal()).second) return;
        std::size_t looked = 0; // a folder of thousands of files: its first 3000 entries
        for (std::filesystem::directory_iterator it(dir, error), end; !error && it != end && looked < 3000; it.increment(error), ++looked) {
            std::error_code type;
            if (it->is_directory(type) && depth == 0 && shots(it->path().filename().string())) scan(it->path(), 1);
            else if (it->is_regular_file(type) && extensions.contains(cluster::lower(it->path().extension().string())))
                found.emplace_back(it->last_write_time(type), it->path());
        }
    };
    for (const std::filesystem::path& root: roots)
        scan(root, 0);
    std::sort(found.begin(), found.end(), [](const std::pair<std::filesystem::file_time_type, std::filesystem::path>& a, const std::pair<std::filesystem::file_time_type, std::filesystem::path>& b) {return a.first > b.first;});
    kept.clear();
    for (std::size_t i = 0; i < found.size() && i < 8; ++i)
        kept.push_back(found[i].second);
    return kept;
}

} // namespace end
