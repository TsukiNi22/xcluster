/**************************************************************\
Edition:
##  @date 21/10/2026 by @author Tsukini

File Name:
##  @file line_editor.cpp

File Description:
##  Unit test of the line editor of the terminal front-end
##  (cluster::Editor cells / kill ring / words, cluster::LineEditor
##  keys, scrolling and drawing). No framework: exit code 0 = ok.
##  Build: cmake -S . -B /tmp/xcluster-test -DCLUSTER_TESTS=ON, then
##  cmake --build /tmp/xcluster-test --target line_editor_test
##  and run /tmp/xcluster-test/line_editor_test
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/tty/LineEditor.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/agent/Improve.hpp"
#include "cluster/usage/Usage.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Actions.hpp"
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>
#include <functional>
#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <set>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL line " << line << ": " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

int vision_checks(void); // the vision view: vision_view.cpp
int burn_checks(void); // the burn rate and run-out: usage/burn.cpp
int shares_checks(void); // who spent what of a window: usage/shares.cpp
int background_checks(void); // the background work of a session: background_view.cpp
int change_cost_checks(void); // what a pending change costs: session/change_cost.cpp
int pictures_checks(void); // the pictures of a prompt: session/pictures.cpp
int aliases_checks(void);  // the alias registry: tools/aliases.cpp
int table_checks(void); // the markdown tables, every front-end: markdown_tables.cpp
int field_checks(void); // data with nulls, read and drawn: json_field.cpp

static ftxui::Event key(const std::string& input)
{
    return ftxui::Event::Special(input);
}

static std::string drawn(const cluster::LineEditor& editor, const int width, const int rows)
{
    ftxui::Screen screen(width, rows);
    ftxui::Render(screen, editor.render(width, rows, cluster::LineColors{}, true));
    return screen.ToString();
}

int main(void)
{
    // cells: an emoji, a combining accent and a wide character move as one
    {
        cluster::Editor editor;
        editor.insert("a" "e\xCC\x81" "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD" "b");    // a, e + acute, thumbs up + skin tone, b
        CHECK(editor.cursor() == editor.text().size());
        editor.left(false);
        editor.left(false);
        CHECK(editor.text().substr(editor.cursor()) == "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD" "b");    // on the emoji (its skin tone included)
        editor.left(false);
        CHECK(editor.text().substr(editor.cursor(), 3) == "e\xCC\x81");                             // on the accented letter
        editor.erase();
        CHECK(editor.text() == "a" "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD" "b");                      // erased as one cell
        editor.right(false);
        editor.backspace();
        CHECK(editor.text() == "ab");
    }
    // a /word: at the start every command; after a word, a new line or a paste the ones which act only first are greyed, never taken by Enter alone
    {
        cluster::Editor editor;
        editor.setProvider([](const cluster::CompletionKind kind, const std::string&) {
            const bool inert = kind == cluster::CompletionKind::Skill;
            return std::vector<cluster::Candidate>{{"clear", "clear", "", false, "local", "", inert}};
        });
        editor.insert("/cl");
        CHECK(editor.kind() == cluster::CompletionKind::Command && editor.enterTakes());
        for (const char* before: {"hello ", "hello\n", "a long\ntext pasted\n"}) {
            cluster::Editor other;
            other.setProvider([](const cluster::CompletionKind kind, const std::string&) {
                const bool inert = kind == cluster::CompletionKind::Skill;
                return std::vector<cluster::Candidate>{{"clear", "clear", "", false, "local", "", inert}};
            });
            other.insert(before);
            other.insert("/cl");
            CHECK(other.kind() == cluster::CompletionKind::Skill && other.completing() && !other.enterTakes());
            const std::string written = other.text();
            other.accept();
            CHECK(other.text() == written && !other.completing());
        }
        cluster::Editor picked;
        picked.setProvider([](const cluster::CompletionKind, const std::string&) {
            return std::vector<cluster::Candidate>{{"clarify", "clarify", "", false, "local", ""}, {"clear", "clear", "", false, "local", "", true}};
        });
        picked.insert("go /cl");
        CHECK(picked.enterTakes());     // the first useful one
        picked.select(1);
        CHECK(picked.enterTakes());     // a greyed one chosen by hand
        cluster::SlashEntry entry{"clear", "local", "", true, "c", false, ""};
        CHECK(cluster::slash_start_only(entry));
        entry = {"clarify", "local", "", false, "s", false, ""};
        CHECK(!cluster::slash_start_only(entry));
        entry = {"compact", "built-in", "", false, "a", false, ""};
        CHECK(cluster::slash_start_only(entry));
    }
    // words across lines: a line break is a stop - at the end of a line, the start of the next one (not after its first word); at the
    // start of a line, the end of the one before (not before its last word); the selection made so stops there too
    {
        cluster::Editor editor;
        editor.insert("one two\nthree four");
        editor.place(8, false);                 // the start of "three four"
        CHECK(editor.text().substr(editor.cursor()) == "three four");
        editor.wordLeft(true);
        CHECK(editor.cursor() == 7);            // the end of "one two", the line break selected only
        editor.wordLeft(true);
        CHECK(editor.cursor() == 4);            // "two"
        editor.place(7, false);                 // the end of the first line
        editor.wordRight(true);
        CHECK(editor.cursor() == 8);            // the start of "three four", not after "three"
        editor.wordRight(true);
        CHECK(editor.cursor() == 13);           // after "three"
    }
    // a kill or a selection that took nothing (Ctrl+U / Ctrl+K / Shift+arrow at an edge): what is typed after it is all kept
    {
        cluster::Editor editor;
        editor.killLine(false);                 // Ctrl+U on an empty prompt
        editor.insert("h");
        editor.insert("i");
        CHECK(editor.text() == "hi");
        editor.killLine(true);                  // Ctrl+K at the end of the text
        editor.insert("g");
        editor.insert("h");
        CHECK(editor.text() == "high");
        editor.place(0, false);
        editor.left(true);                      // Shift+Left at the start
        editor.insert("a");
        editor.insert("b");
        CHECK(editor.text() == "abhigh");
    }
    // the hidden id of a /entry and the marks of a paste: invisible, one cell with the letter before, told apart for the core
    {
        const std::string tagged = "/export" + cluster::slash_tag("s") + " now";
        std::string id;
        CHECK(cluster::slash_untag(tagged, &id) == "/export now");
        CHECK(id == "s");
        const std::string pasted = "see " + cluster::paste_mark("a pasted line") + " ok";
        CHECK(cluster::paste_reveal(pasted) == "see <pasted>a pasted line</pasted> ok");
        CHECK(cluster::slash_untag(pasted) == "see a pasted line ok");
        CHECK(cluster::paste_keep(tagged + pasted).find(cluster::slash_tag("s")) == std::string::npos);
        CHECK(cluster::paste_reveal(cluster::paste_keep(tagged + pasted)) == "/export nowsee <pasted>a pasted line</pasted> ok");
        cluster::Editor editor;
        editor.paste("xyz");
        CHECK(cluster::paste_reveal(editor.text()) == "<pasted>xyz</pasted>");
        CHECK(editor.shown(editor.text()).find("xyz") != std::string::npos);
        cluster::Editor command;
        command.paste("!ls -la");               // a command starting the prompt: its mode kept, no mark
        CHECK(command.text() == "!ls -la");
    }
    // what is typed is never told as pasted: at the start of a paste (its mark glued to the letter before it, the cursor already inside)
    // it goes before it, within it cuts it around itself, at its end after it; a mark erased with its letter stays, a paste erased whole
    // goes with its marks, and a text typed then erased leaves the paste as it was
    {
        const std::function<std::string(const cluster::Editor&)> told = [](const cluster::Editor& e) {return cluster::paste_reveal(e.text());};
        cluster::Editor editor;
        editor.insert("line\n");
        editor.paste("JC a failli");
        CHECK(told(editor) == "line\n<pasted>JC a failli</pasted>");
        for (int i = 0; i < 11; ++i)
            editor.left(false);                 // the start of the line: after the mark
        editor.insert("D\xC3\xA9" "faite : ");
        CHECK(told(editor) == "line\nD\xC3\xA9" "faite : <pasted>JC a failli</pasted>");
        editor.insert("x");                     // typed on: still before the paste
        CHECK(told(editor) == "line\nD\xC3\xA9" "faite : x<pasted>JC a failli</pasted>");
        editor.backspace();
        CHECK(told(editor) == "line\nD\xC3\xA9" "faite : <pasted>JC a failli</pasted>");
        editor.end(false);
        editor.insert(" !");                    // its end: after it
        CHECK(told(editor) == "line\nD\xC3\xA9" "faite : <pasted>JC a failli</pasted> !");
        cluster::Editor middle;
        middle.paste("abcd");
        middle.left(false);
        middle.left(false);
        middle.insert("XY");                    // within it: cut around the text typed
        CHECK(told(middle) == "<pasted>ab</pasted>XY<pasted>cd</pasted>");
        CHECK(cluster::paste_strip(middle.text(), nullptr) == "abXYcd");
        middle.backspace();
        middle.backspace();                     // erased again: one paste, as it was
        CHECK(told(middle) == "<pasted>abcd</pasted>");
        CHECK(middle.text() == cluster::paste_mark("abcd"));
        cluster::Editor joined;
        joined.insert("one\n");
        joined.paste("two");
        for (int i = 0; i < 3; ++i)
            joined.left(false);
        joined.backspace();                     // the line break erased with the mark glued to it: the paste still pasted
        CHECK(told(joined) == "one<pasted>two</pasted>");
        cluster::Editor whole;
        whole.insert("a ");
        whole.paste("bc");
        whole.insert(" d");
        whole.place(2, false);
        whole.place(whole.text().size() - 2, true);
        whole.insert("Z");                      // the paste selected whole and typed over: no mark left
        CHECK(whole.text() == "a Z d");
        const cluster::PasteSettled same = cluster::paste_settle("ab", "abc", 3); // no paste: as it is
        CHECK(same.text == "abc" && same.caret == 3);
    }
    // words, kill ring, undo / redo, selection replaced by typing
    {
        cluster::Editor editor;
        editor.insert("one two three");
        editor.killWord(false);
        CHECK(editor.text() == "one two ");
        CHECK(editor.killed() == "three");
        editor.yank();
        CHECK(editor.text() == "one two three");
        editor.home(false);
        editor.killWord(true);
        CHECK(editor.text() == " two three");
        editor.end(false);
        editor.killLine(false);
        CHECK(editor.text().empty());
        editor.yank();
        CHECK(editor.text() == " two three");
        editor.undo();
        CHECK(editor.text().empty());
        editor.redo();
        CHECK(editor.text() == " two three");
        editor.selectWord(2);
        CHECK(editor.selected() == "two");
        editor.insert("2");
        CHECK(editor.text() == " 2 three");
    }
    // the keys of the line editor
    {
        cluster::LineEditor editor;
        for (const char* c: {"h", "e", "l", "l", "o", " ", "w", "o", "r", "l", "d"})
            CHECK(editor.key(ftxui::Event::Character(c)));
        CHECK(editor.text() == "hello world");
        CHECK(editor.key(key("\x1b[1;5D")));                    // Ctrl+Left // xstyle: ignore LU-ANSI (sent to the editor)
        CHECK(editor.cursor() == 6);
        CHECK(editor.key(key("\x1b[3;5~")));                    // Ctrl+Delete: the next word // xstyle: ignore LU-ANSI (sent to the editor)
        CHECK(editor.text() == "hello ");
        CHECK(editor.key(key("\x17")));                         // Ctrl+W: the word before
        CHECK(editor.text().empty());
        CHECK(editor.key(key("\x19")));                         // Ctrl+Y: back
        CHECK(editor.text() == "hello ");
        CHECK(editor.key(key("\x01")));                         // Ctrl+A
        CHECK(editor.cursor() == 0);
        CHECK(editor.key(key("\x1b[1;2C")));                    // Shift+Right: selects // xstyle: ignore LU-ANSI (sent to the editor)
        CHECK(editor.editor().selected() == "h");
        CHECK(editor.key(ftxui::Event::Character("J")));        // replaces the selection
        CHECK(editor.text() == "Jello ");
        CHECK(!editor.key(ftxui::Event::ArrowUp));              // a single line keeps Up for its list
        CHECK(!editor.key(ftxui::Event::Escape));
        CHECK(!editor.key(ftxui::Event::Return));
    }
    // several lines: Up / Down by visual line, the first / last row keeps them
    {
        cluster::LineEditor editor(true);
        editor.set("abcdef\nxy");
        (void)drawn(editor, 20, 4);
        CHECK(editor.key(ftxui::Event::ArrowUp));
        CHECK(editor.cursor() == 2);                            // the column of the end of "xy"
        CHECK(!editor.key(ftxui::Event::ArrowUp));
        CHECK(editor.key(ftxui::Event::ArrowDown));
        CHECK(editor.cursor() == 9);
        CHECK(!editor.key(ftxui::Event::ArrowDown));
    }
    // drawing: a long single line scrolls around the cursor with … marks
    {
        cluster::LineEditor editor;
        editor.set("0123456789abcdefghij");
        const std::string end = drawn(editor, 10, 1);
        CHECK(end.find("…") != std::string::npos);
        CHECK(end.find("j") != std::string::npos);              // the cursor is at the end: visible
        CHECK(end.find("0") == std::string::npos);
        (void)editor.key(key("\x01"));
        const std::string start = drawn(editor, 10, 1);
        CHECK(start.find("0") != std::string::npos);
        CHECK(start.find("j") == std::string::npos);
    }
    // a prompt taller than its box: a line kept below / above the cursor when there is one (never the cursor on the edge row)
    {
        cluster::LineEditor editor(true);
        editor.set("l1\nl2\nl3\nl4\nl5\nl6\nl7\nl8");
        (void)drawn(editor, 20, 4);                             // the cursor at the end: the last rows, l8 at the bottom
        for (int i = 0; i < 4; ++i)
            (void)editor.key(ftxui::Event::ArrowUp);            // on l4
        std::string box = drawn(editor, 20, 4);
        CHECK(box.find("l3") != std::string::npos);             // the line before it shown
        CHECK(box.find("l4") != std::string::npos);
        (void)editor.key(ftxui::Event::ArrowUp);                // on l3: l2 comes in above it
        box = drawn(editor, 20, 4);
        CHECK(box.find("l2") != std::string::npos);
        for (int i = 0; i < 3; ++i)
            (void)editor.key(ftxui::Event::ArrowDown);          // on l6: l7 shown below it
        box = drawn(editor, 20, 4);
        CHECK(box.find("l7") != std::string::npos);
        CHECK(box.find("l6") != std::string::npos);
    }
    // [I / [T typed by hand: the pictures and the pasted texts proposed; one chosen becomes its block, none chosen: the text as typed
    {
        cluster::Editor editor;
        cluster::CompletionKind asked = cluster::CompletionKind::None;
        editor.setProvider([&asked](const cluster::CompletionKind kind, const std::string&) {
            asked = kind;
            return std::vector<cluster::Candidate>{{std::string(cluster::ATTACH_IMAGE) + "/tmp/shot.png", "[Image] shot.png", "", false},
                {std::string(cluster::ATTACH_TEXT) + "line one\nline two", "[Pasted text] line one", "", false}};
        });
        editor.insert("see [I");
        CHECK(asked == cluster::CompletionKind::Attachment && editor.completing());
        editor.accept();
        CHECK(editor.images() == std::vector<std::string>{"/tmp/shot.png"});
        CHECK(editor.expand(editor.text()) == "see [Image #1] ");
        editor.insert("and [t");
        CHECK(editor.completing());
        editor.select(1);
        editor.tab();
        CHECK(editor.expand(editor.text()).find("line one\nline two") != std::string::npos);
        asked = cluster::CompletionKind::None;
        editor.insert("[in"); // [in...: no longer a picture nor a text
        CHECK(!editor.completing());
        cluster::Editor typed;
        typed.setProvider([](const cluster::CompletionKind, const std::string&) {return std::vector<cluster::Candidate>{{std::string(cluster::ATTACH_IMAGE) + "/tmp/a.png", "a", "", false}};});
        typed.insert("[Image #1]");
        typed.dismiss();
        CHECK(typed.images().empty() && typed.expand(typed.text()) == "[Image #1]"); // typed whole, never chosen: a plain text
    }
    {
        // a prompt sent drawn as it was written: [Image #N] for its pictures (one number a file), [Pasted text #N +L lines] for a long paste
        std::string ranges;
        const std::string shown = cluster::paste_strip(cluster::paste_keep("[voice] see [Image: /a/b.png] and " + cluster::paste_mark("l1\nl2\nl3\nl4")
            + " then [Image: /a/b.png] [Image: /c.png] " + cluster::paste_mark("short")), &ranges);
        const cluster::SentShown sent = cluster::sent_shown(shown, ranges, {}, 3, 800);
        CHECK(sent.text == "see [Image #1] and [Pasted text #1 +4 lines] then [Image #1] [Image #2] short");
        CHECK(sent.parts.size() == 4 && sent.parts[0].path == "/a/b.png" && sent.parts[1].text == "l1\nl2\nl3\nl4" && sent.parts[3].path == "/c.png");
        CHECK(sent.parts.size() == 4 && sent.text.substr(sent.parts[1].start, sent.parts[1].end - sent.parts[1].start) == "[Pasted text #1 +4 lines]");
        CHECK(sent.marks.size() == sent.text.size() && sent.marks[sent.text.find("short")] == 2 && sent.marks[sent.text.find("[Image #2]")] == 1);
        CHECK(cluster::sent_shown(shown, ranges, {}, 0, 0).parts.size() == 3);         // a paste never collapsed: inline, as sent
        CHECK(cluster::sent_shown(shown, ranges, {}, 0, 5).text.find("[Pasted text #1 +4 lines]") != std::string::npos); // longer than 5 characters
        CHECK(cluster::sent_shown("[Image: no path] x", "", {}, 3, 800).parts.empty());  // typed, not a picture of the session
    }
    {
        // the history browsed (Up / Down): each prompt with its own blocks only, the one being written back with its own
        const std::function<std::vector<std::string>(const cluster::Editor&)> chips = [](const cluster::Editor& editor) {
            std::vector<std::string> list;
            for (const std::size_t i: editor.promptAtoms())
                list.push_back(editor.atom(i).image.empty() ? editor.atom(i).label : editor.atom(i).image);
            return list;
        };
        cluster::Editor editor;
        editor.insert("mine ");
        (void)editor.addImage("/tmp/mine.png");
        editor.paste("p1\np2\np3\np4");
        const cluster::Draft written = editor.draft();
        editor.load({"old [Image #1]", {"/tmp/old.png"}, {}});
        CHECK(chips(editor) == std::vector<std::string>{"/tmp/old.png"});       // not the picture nor the paste of the prompt written
        CHECK(editor.images() == std::vector<std::string>{"/tmp/old.png"});
        editor.load({"older", {}, {}});
        CHECK(chips(editor).empty());                                           // nothing of the two others
        editor.load(written);
        CHECK(chips(editor) == (std::vector<std::string>{"/tmp/mine.png", "[Pasted text #1 +4 lines]"}));
        CHECK(editor.images() == std::vector<std::string>{"/tmp/mine.png"});
        CHECK(editor.expand(editor.text()) == written.text);                    // the same prompt, sent the same way
        CHECK(editor.draft().pastes == written.pastes);
        (void)editor.addImage("/tmp/new.png");                                  // its numbers go on from its own
        CHECK(editor.shown(editor.text()).find("[Image #2]") != std::string::npos);
    }
    {
        // the length of a sound from its headers (the time of the players): WAV, MP3 (frames walked, Xing), FLAC, Ogg Opus, MP4
        const std::function<void(std::string&, std::size_t, std::uint64_t, int, bool)> put = [](std::string& b, const std::size_t at, const std::uint64_t v, const int n,
            const bool big) {
            for (int k = 0; k < n; ++k)
                b[at + static_cast<std::size_t>(k)] = static_cast<char>(v >> (8 * (big ? n - 1 - k : k)) & 0xFF);
        };
        const std::function<bool(double, double)> near = [](const double a, const double b) {return a > b - 0.01 && a < b + 0.01;};
        std::string wav(44 + 32000, '\0');
        wav.replace(0, 4, "RIFF");
        wav.replace(8, 8, "WAVEfmt ");
        put(wav, 16, 16, 4, false);
        put(wav, 28, 16000, 4, false);                                          // its byte rate
        wav.replace(36, 4, "data");
        put(wav, 40, 32000, 4, false);
        CHECK(near(cluster::audio_seconds(wav), 2.0));
        std::string mp3 = "ID3";                                                // a tag of 20 bytes, then 100 frames of 128 kb/s at 44.1 kHz
        mp3 += std::string{'\x04', '\0', '\0', '\0', '\0', '\0', '\x14'} + std::string(20, ' ');
        for (int k = 0; k < 100; ++k)
            mp3 += std::string{'\xFF', '\xFB', '\x90', '\0'} + std::string(413, '\0');
        CHECK(near(cluster::audio_seconds(mp3), 100 * 1152.0 / 44100.0));
        std::string xing = std::string{'\xFF', '\xFB', '\x90', '\0'} + std::string(413, '\0');
        xing.replace(36, 4, "Xing");
        put(xing, 40, 1, 4, true);
        put(xing, 44, 1000, 4, true);                                           // its count of frames
        CHECK(near(cluster::audio_seconds(xing), 1000 * 1152.0 / 44100.0));
        std::string flac(42, '\0');
        flac.replace(0, 4, "fLaC");
        flac[4] = '\x80';
        put(flac, 18, 44100ULL << 4, 3, true);                                  // its rate (20 bits), then its samples (36 bits)
        put(flac, 22, 441000, 4, true);
        CHECK(near(cluster::audio_seconds(flac), 10.0));
        std::string ogg(28, '\0');
        ogg.replace(0, 4, "OggS");
        ogg[26] = 1;
        ogg[27] = 19;
        ogg += "OpusHead";
        ogg += std::string{'\x01', '\x02'} + std::string(9, '\0');
        put(ogg, 28 + 10, 312, 2, false);                                       // its pre-skip
        std::string last(27, '\0');
        last.replace(0, 4, "OggS");
        put(last, 6, 48000 * 3 + 312, 8, false);                                // the granule of its last page
        CHECK(near(cluster::audio_seconds(ogg + last), 3.0));
        std::string mp4(48, '\0');
        mp4.replace(4, 4, "ftyp");
        mp4.replace(16, 4, "mvhd");
        put(mp4, 32, 1000, 4, true);                                            // its time scale, its duration
        put(mp4, 36, 4500, 4, true);
        CHECK(near(cluster::audio_seconds(mp4), 4.5));
        CHECK(cluster::audio_seconds("not a sound at all") < 0);
    }
    {
        // what picking a /command or a skill costs: every command of xcluster classified, local unless it makes the session (or a model) work
        const std::function<std::string(const std::string&, const std::string&, const bool)> cost = [](const std::string& name, const std::string& source,
            const bool command) {
            return cluster::slash_cost({name, source, "", command, command ? "c" : source == "built-in" ? "a" : "s", false, ""});
        };
        for (const auto &[name, description]: cluster::slash_commands()) {
            const bool works = name == "continue" || name == "retry" || name == "now" || name == "keepwarm" || name == "schedule" || name == "describe";
            CHECK(cost(name, "local", true) == (works ? "tokens" : "local"));
        }
        CHECK(cost("clear", "local", true) == "local");
        CHECK(cost("model", "local", true) == "local");
        CHECK(cost("context", "built-in", false) == "agent");    // the agent's own /context: its CLI, no model
        CHECK(cost("cost", "built-in", false) == "agent");
        CHECK(cost("compact", "built-in", false) == "tokens");   // a summary written by the model
        CHECK(cost("init", "built-in", false) == "tokens");
        CHECK(cost("review", "built-in", false) == "tokens");
        CHECK(cost("a-new-command", "built-in", false) == "tokens"); // not listed: a turn of the model
        CHECK(cost("context", "local", false) == "tokens");      // a skill of that name: a prompt
        CHECK(cost("context", "some-plugin", false) == "tokens");
        CHECK(cluster::slash_cost_label("local") == "local · 0 tok");
        CHECK(cluster::slash_cost_label("agent") == "agent · 0 tok");
        CHECK(cluster::slash_cost_label("tokens") == "tokens");
        CHECK(cluster::slash_cost_label("").empty());
        CHECK(cluster::slash_cost_legend().find("local · 0 tok") != std::string::npos);
    }
    {
        // the ::name references of a text: found where the rule of xcluster finds them, punctuation after the name left out
        const std::function<std::vector<std::string>(const std::string&)> names = [](const std::string& text) {
            std::vector<std::string> out;
            for (const cluster::SessionRef& ref: cluster::session_refs(text)) {
                CHECK(text.substr(ref.start, ref.end - ref.start).starts_with("::" + ref.name));
                out.push_back(ref.name);
            }
            return out;
        };
        CHECK(names("::xcluster fix the bar") == std::vector<std::string>{"xcluster"});
        CHECK(names("ask ::s34, then ::web-ui.") == (std::vector<std::string>{"s34", "web-ui"}));
        CHECK(names("see (::docs)! and ::api?") == (std::vector<std::string>{"docs", "api"}));
        CHECK(names("done by ::s7...") == std::vector<std::string>{"s7"});
        CHECK(names("::v2.1.0-") == std::vector<std::string>{"v2.1.0"});
        CHECK(names("::été ok") == std::vector<std::string>{"été"});
        CHECK(names("std::string and a:::b and x::y").empty()); // inside a word: C++ and the like
        CHECK(names(":: alone, ::- and ::.").empty());
        // its id after it ("::name (s12)", "::name (g)"): in the same link, the punctuation after it left out; another "(...)" left out
        const std::function<std::string(const std::string&)> linked = [](const std::string& text) {
            const std::vector<cluster::SessionRef> refs = cluster::session_refs(text);
            return refs.empty() ? std::string() : text.substr(refs[0].start, refs[0].end - refs[0].start) + "|" + refs[0].name;
        };
        CHECK(linked("see ::xcluster (s34).") == "::xcluster (s34)|xcluster");
        CHECK(linked("ask ::boss (g), then") == "::boss (g)|boss");
        CHECK(linked("::api (see below)") == "::api|api");
        CHECK(linked("::api (s) and ::b (s1") == "::api|api");
        CHECK(names("no reference at all").empty());
        // the mark of the prompt: the same end (the dot after it out), a bare :: not marked
        const std::vector<cluster::PromptMark> marks = cluster::prompt_marks("ask ::s34. now :: and ::-", {});
        CHECK(marks.size() == 1 && marks[0].start == 4 && marks[0].end == 9 && marks[0].kind == cluster::MarkKind::Session);
        // its session: the name or the id (any case), the open ones first, then the closed ones; unknown: none
        const std::vector<std::pair<std::string, std::string>> open = {{GLOBAL_ID, "global"}, {"s3", "xcluster"}, {"s34", "Web-UI"}};
        const std::vector<std::pair<std::string, std::string>> closed = {{"s12", "old-docs"}, {"s40", "xcluster"}};
        CHECK(cluster::session_ref_pick("xcluster", open, closed) == std::make_optional(std::make_pair(std::string("s3"), false)));
        CHECK(cluster::session_ref_pick("WEB-UI", open, closed) == std::make_optional(std::make_pair(std::string("s34"), false)));
        CHECK(cluster::session_ref_pick("s34", open, closed) == std::make_optional(std::make_pair(std::string("s34"), false)));
        CHECK(cluster::session_ref_pick("S34", open, closed) == std::make_optional(std::make_pair(std::string("s34"), false)));
        CHECK(cluster::session_ref_pick("global", open, closed) == std::make_optional(std::make_pair(std::string(GLOBAL_ID), false)));
        CHECK(cluster::session_ref_pick("old-docs", open, closed) == std::make_optional(std::make_pair(std::string("s12"), true)));
        CHECK(cluster::session_ref_pick("s40", open, closed) == std::make_optional(std::make_pair(std::string("s40"), true)));
        CHECK(!cluster::session_ref_pick("nobody", open, closed));
        CHECK(!cluster::session_ref_pick("", open, closed));
        // its card as text: name, id, state, labels, summary, folder, model, turns
        cluster::SessionCard card;
        card.id = "s34";
        card.name = "web-ui";
        card.state = "idle";
        card.category = "front";
        card.tags = {"web", "css"};
        card.summary = "the web page";
        card.cwd = "/tmp/project";
        card.model = "opus";
        card.turns = 3;
        const std::string text = cluster::session_card_text(card);
        CHECK(text.starts_with("web-ui (s34) · idle"));
        CHECK(text.find("front #web #css") != std::string::npos);
        CHECK(text.find("the web page") != std::string::npos);
        CHECK(text.find("/tmp/project · opus · 3 turn(s)") != std::string::npos);
        CHECK(cluster::session_card_json(card)["closed"] == false);
    }
    {
        // keep_warm_ttl: 5 / 60 / auto; an old free number read as the nearest of 5 / 60
        CHECK(cluster::keep_warm_ttl_parse("5", 60) == 5);
        CHECK(cluster::keep_warm_ttl_parse("60", 5) == 60);
        CHECK(cluster::keep_warm_ttl_parse("1h", 5) == 60);
        CHECK(cluster::keep_warm_ttl_parse(" Auto ", 5) == 0);
        CHECK(cluster::keep_warm_ttl_parse("1", 60) == 5);
        CHECK(cluster::keep_warm_ttl_parse("30", 60) == 5);
        CHECK(cluster::keep_warm_ttl_parse("45", 5) == 60);
        CHECK(cluster::keep_warm_ttl_parse("120", 5) == 60);
        CHECK(cluster::keep_warm_ttl_parse("0", 60) == 60);      // nonsense: the value before kept
        CHECK(cluster::keep_warm_ttl_parse("soon", 5) == 5);
        CHECK(cluster::keep_warm_ttl_parse("", 60) == 60);
        // the cache a turn wrote, from its usage: the 1 h tier, the 5 min one, none told
        CHECK(cluster::cache_ttl_seen({{"cache_creation", {{"ephemeral_5m_input_tokens", 0}, {"ephemeral_1h_input_tokens", 1200}}}}) == 60);
        CHECK(cluster::cache_ttl_seen({{"cache_creation", {{"ephemeral_5m_input_tokens", 900}, {"ephemeral_1h_input_tokens", 0}}}}) == 5);
        CHECK(cluster::cache_ttl_seen({{"cache_creation", {{"ephemeral_5m_input_tokens", 0}, {"ephemeral_1h_input_tokens", 0}}}}) == 0); // all read
        CHECK(cluster::cache_ttl_seen({{"cache_creation_input_tokens", 900}}) == 0); // no tiers told: unknown
        CHECK(cluster::cache_ttl_seen(cluster::Json()) == 0);
        // its life: the setting, auto the cache its turns write (5 until seen)
        cluster::Config config;
        cluster::Snapshot s;
        config.keepWarmTtl = 5;
        CHECK(cluster::cache_ttl(config, s) == 300);
        config.keepWarmTtl = 60;
        CHECK(cluster::cache_ttl(config, s) == 3600);
        config.keepWarmTtl = 0;
        CHECK(cluster::cache_ttl(config, s) == 300);
        s.spec.cacheTtl = 60;
        CHECK(cluster::cache_ttl(config, s) == 3600);
        config.keepWarmTtl = 5;
        CHECK(cluster::cache_ttl(config, s) == 300); // chosen: what is set wins
        // the wake-up, margin 45 s: 5 min -> between 255 and 300 s after the last request, 60 min -> between 3555 and 3600 s; later: missed
        CHECK(cluster::keep_warm_due(300, 45, 1000, 1000 + 254) == -1);
        CHECK(cluster::keep_warm_due(300, 45, 1000, 1000 + 255) == 0);
        CHECK(cluster::keep_warm_due(300, 45, 1000, 1000 + 300) == 0);
        CHECK(cluster::keep_warm_due(300, 45, 1000, 1000 + 301) == 1);
        CHECK(cluster::keep_warm_due(3600, 45, 1000, 1000 + 300) == -1); // a 1 h cache: not woken at 5 min
        CHECK(cluster::keep_warm_due(3600, 45, 1000, 1000 + 3554) == -1);
        CHECK(cluster::keep_warm_due(3600, 45, 1000, 1000 + 3555) == 0);
        CHECK(cluster::keep_warm_due(3600, 45, 1000, 1000 + 3601) == 1);
        CHECK(cluster::keep_warm_due(300, 5, 1000, 1000 + 283) == -1);   // a margin under 16 s: 16 (checked every 10 s)
        CHECK(cluster::keep_warm_due(300, 5, 1000, 1000 + 284) == 0);
        CHECK(cluster::keep_warm_due(60, 600, 1000, 1000 + 4) == -1);    // a margin over the cache: its life - 5 s (woken 5 s after)
        CHECK(cluster::keep_warm_due(60, 600, 1000, 1000 + 5) == 0);
    }
    {
        // the Markdown of the question popups (cluster::md_*: the parser of the terminal and the window): its pieces, its blocks, its HTML
        const std::function<std::string(const std::vector<cluster::MdSpan>&)> kinds = [](const std::vector<cluster::MdSpan>& spans) {
            std::string out;
            for (const cluster::MdSpan& span: spans)
                out += std::string(span.kind == cluster::MdSpanKind::Bold ? "B" : span.kind == cluster::MdSpanKind::Italic ? "I" : span.kind == cluster::MdSpanKind::Code ? "C"
                    : span.kind == cluster::MdSpanKind::Link ? "L" : span.kind == cluster::MdSpanKind::Session ? "S" : "T") + "(" + span.text + ")";
            return out;
        };
        CHECK(kinds(cluster::md_spans("a **bold** and *it* and `co*de*`")) == "T(a )B(bold)T( and )I(it)T( and )C(co*de*)");
        CHECK(kinds(cluster::md_spans("see [the docs](https://x.y/z) or https://a.b/c.")) == "T(see )L(the docs)T( or )L(https://a.b/c)T(.)");
        CHECK(cluster::md_spans("[d](https://x.y/z)")[0].target == "https://x.y/z");
        CHECK(kinds(cluster::md_spans("ask ::web-ui now")) == "T(ask )S(::web-ui)T( now)");
        CHECK(cluster::md_spans("ask ::web-ui now")[1].target == "web-ui");
        CHECK(kinds(cluster::md_spans("done by ::web-ui (s7).")) == "T(done by )S(::web-ui (s7))T(.)");
        CHECK(cluster::md_spans("done by ::web-ui (s7).")[1].target == "web-ui");
        CHECK(kinds(cluster::md_spans("snake_case_name and 2 * 3 * 4")) == "T(snake_case_name and 2 * 3 * 4)");   // no mark inside a word or between spaces
        CHECK(kinds(cluster::md_spans("**open and `never")) == "T(**open and `never)");                         // never closed: as typed
        CHECK(kinds(cluster::md_spans("[x](javascript:alert(1)) and std::string")) == "T([x](javascript:alert(1)) and std::string)");
        CHECK(kinds(cluster::md_spans("_one_ and __two__")) == "I(one)T( and )B(two)");
        CHECK(cluster::md_plain(cluster::md_spans("a **b** `c` [d](https://e.f)")) == "a b c d");
        CHECK(cluster::md_spans("").empty());
        const std::vector<cluster::MdBlock> blocks = cluster::md_blocks("\n# Title\n\n\n- one\n  - two\n1. first\n\n```cpp\nint x;\n```\n| a | b |\n|---|---|\n| 1 | 2 |\n| 3 | 4 |\n---\nend\n\n", 1);
        CHECK(blocks.size() == 10);
        if (blocks.size() == 10) {
            CHECK(blocks[0].kind == cluster::MdBlockKind::Heading && cluster::md_plain(blocks[0].spans) == "Title");
            CHECK(blocks[1].kind == cluster::MdBlockKind::Paragraph && blocks[1].spans.empty());     // blank lines: one kept, none at the start
            CHECK(blocks[2].kind == cluster::MdBlockKind::Bullet && blocks[2].marker == "•" && blocks[2].depth == 0);
            CHECK(blocks[3].kind == cluster::MdBlockKind::Bullet && blocks[3].depth == 1 && cluster::md_plain(blocks[3].spans) == "two");
            CHECK(blocks[4].kind == cluster::MdBlockKind::Bullet && blocks[4].marker == "1.");
            CHECK(blocks[6].kind == cluster::MdBlockKind::Code && blocks[6].language == "cpp" && blocks[6].lines == std::vector<std::string>{"int x;"});
            CHECK(blocks[7].kind == cluster::MdBlockKind::Table && blocks[7].rows.size() == 2 && blocks[7].more == 1);   // its header and 1 row, 1 more told
            CHECK(blocks[8].kind == cluster::MdBlockKind::Rule);
            CHECK(blocks[9].kind == cluster::MdBlockKind::Paragraph && cluster::md_plain(blocks[9].spans) == "end");    // the blank lines at the end left out
        }
        CHECK(cluster::md_blocks("```\nnot closed").size() == 1);
        CHECK(cluster::md_blocks("```\n  indented\n```").front().lines == std::vector<std::string>{"  indented"});   // the code as typed
        CHECK(cluster::md_blocks("| a |  | c |\n|---|---|---|\n| 1 |  | 3 |").front().rows[1].size() == 3);   // an empty cell keeps its column
        CHECK(cluster::md_blocks("| only | a row |").front().kind == cluster::MdBlockKind::Paragraph);   // no rule under it: not a table
        CHECK(cluster::md_html("**a** <b> ::web-ui ::nobody [x](https://e.f)", {"web-ui"})
            == "<b>a</b> &lt;b&gt; <a href=\"cluster-session:web-ui\">::web-ui</a> ::nobody <a href=\"https://e.f\">x</a>");
        CHECK(cluster::md_html("- a\n  - b", {}) == "• a<br>&nbsp;&nbsp;&nbsp;&nbsp;• b");
        CHECK(cluster::md_html("`x`", {}, "#f00", "", "") == "<code style=\"color:#f00;\">x</code>");
        CHECK(cluster::md_html("| h |\n|---|\n| \"q\" |", {}).find("<th>h</th></tr><tr><td>&quot;q&quot;</td>") != std::string::npos);
    }
    {   // A.k: every token count on a subscription "raw (weighted / % of a 5 h window)", narrow: the % only, no scale: the raw count alone
        // the labels guessed at the start of a session (item i): the words of its prompt, English or French
        CHECK(cluster::auto_category("fix the crash of the parser") == "bugfix");
        CHECK(cluster::auto_category("Corrige le bug du menu") == "bugfix");
        CHECK(cluster::auto_category("update the README and the docs") == "docs");
        CHECK(cluster::auto_category("add a new export button") == "feature");
        CHECK(cluster::auto_category("créé une nouvelle page") == "feature");
        CHECK(cluster::auto_category("compare the two caches and explain why") == "research");
        CHECK(cluster::auto_category("release 2.0 and publish the package") == "ops");
        CHECK(cluster::auto_category("hello there").empty());
        cluster::Usage u;
        u.input = 2000;
        u.cacheRead = 100000;
        u.output = 2000;
        CHECK(cluster::weighted_tokens(u) == 2000.0 + 10000.0 + 10000.0);    // a model not listed: input x1, output x5, cache read x0.1
        CHECK(cluster::tokens_label(u, 0.0) == "104k");
        CHECK(cluster::tokens_label(u, 11000.0) == "104k (22k / ~2.0%)");      // 22k weighted, 11k for 1 %
        CHECK(cluster::tokens_label(u, 11000.0, true) == "104k (~2.0%)");
        CHECK(cluster::tokens_label(u, 1000.0) == "104k (22k / ~22%)");
        CHECK(cluster::percent_label(0.01) == "<0.1%");
        CHECK(cluster::tokens_label(cluster::Usage{}, 1000.0) == "0");
        // e (task 10): [ui] tokens_format raw | weighted, the tooltip with the exact numbers and both windows
        CHECK(cluster::tokens_label(u, 11000.0, false, "raw") == "104k (~2.0%)");
        CHECK(cluster::tokens_label(u, 11000.0, false, "weighted") == "~22k (~2.0%)");
        CHECK(cluster::tokens_label(u, 0.0, false, "weighted") == "~22k");
        CHECK(cluster::tokens_tooltip(u, 11000.0, 110000.0) == "104,000 tokens · weighted 22,000 (at API prices, as input tokens at $4 / M: the plan's real weights are not"
            " published) · ~2.0% of a 5 h window · ~0.2% of the week");
        CHECK(cluster::tokens_tooltip(u, 0.0, 0.0).find("window") == std::string::npos);
        // the % of what was spent inside the window, the window named when it stands in for the one asked; a total without its kinds
        CHECK(cluster::tokens_label(u, 11000.0, false, "both", 11000.0, "7d") == "104k (22k / ~1.0% 7d)");
        CHECK(cluster::tokens_label(u, 11000.0, false, "both", 0.0) == "104k (22k / 0%)");
        CHECK(cluster::tokens_label(u, 11000.0, false, "both", 11000.0, "", false) == "104k (~1.0%)");   // unsplit: no weighted count
        CHECK(cluster::tokens_label(u, 11000.0, false, "weighted", -1.0, "", false) == "104k");       // unsplit, nothing told: no guess
        // a limit of a plan: the decimals the account tells, up to 0.01; never 100% for less, never 0% for some
        CHECK(cluster::limit_label(70.1) == "70.1%" && cluster::limit_label(46.62) == "46.62%" && cluster::limit_label(70.0) == "70%");
        CHECK(cluster::limit_label(99.96) == "99.96%" && cluster::limit_label(99.999) == "99.99%" && cluster::limit_label(100.0) == "100%");
        CHECK(cluster::limit_label(0.004) == "<0.01%" && cluster::limit_label(0.01) == "0.01%" && cluster::limit_label(0.0) == "0%");
        CHECK(cluster::limit_value(70.10000000000001) == 70.1 && cluster::limit_value(99.999) == 99.99 && cluster::limit_value(0.004) == 0.004);
        CHECK(cluster::percent_label(99.6) == "99.6%" && cluster::percent_label(99.99) == "99.9%");
        CHECK(cluster::percent_label(std::nan("")) == "?" && cluster::percent_label(-3.0) == "0%" && cluster::percent_label(100.0) == "100%");
        CHECK(cluster::saved_percent(12000, 8000) == 60.0 && cluster::saved_percent(5, 0) == 100.0 && cluster::saved_percent(-4, 10) == 0.0
            && cluster::saved_percent(0, 0) == 0.0);
        // the list prices: the cache read has its own price by model; a resumed process: what was told before is not counted again
        const cluster::Config prices;
        const cluster::Usage mega{1000000, 1000000, 1000000, 0, 0, 0};
        CHECK(std::abs(cluster::cost_of(prices, "claude-opus-5-6", mega).value_or(0.0) - 24.2) < 1e-9);
        CHECK(std::abs(cluster::cost_of(prices, "claude-sonnet-5-5", mega).value_or(0.0) - 12.1) < 1e-9);
        CHECK(std::abs(cluster::cost_of(prices, "claude-mythos-5-1", mega).value_or(0.0) - 60.25) < 1e-9);
        CHECK(cluster::resumed_baseline(10.5, 10.0, 0.5) == 10.0);    // the total of before brought back
        CHECK(cluster::resumed_baseline(0.5, 10.0, 0.5) == 0.0);      // counted from 0 again
        CHECK(cluster::resumed_baseline(0.5, 0.4, 0.5) == 0.0);       // a turn about as big as the one before
        CHECK(cluster::resumed_baseline(39.0, 0.0, 1.0) == 38.0);     // unknown before, far above the turn
        CHECK(cluster::resumed_baseline(3.0, 0.0, 1.0) == 0.0);       // unknown before, plausible (subagents)
        CHECK(cluster::resumed_baseline(12.0, 10.0, -1.0) == 10.0 && cluster::resumed_baseline(5.0, 10.0, -1.0) == 0.0);
        CHECK(std::abs(cluster::resumed_baseline(150.0, 96.0, 1.16) - 148.84) < 1e-9); // grown past what was kept: all of it but this turn
        const std::int64_t at = 1000000;
        const std::vector<cluster::BurnWindow> live = {{"5h", 0.2, at + 100, 0.0}, {"7d", 0.1, at + 200, 50.0}, {"7d opus", 0.1, at + 200, 70.0}};
        CHECK(cluster::window_pick(live, "5h", at) == 1);     // the 5h one without a scale: the week
        CHECK(cluster::window_pick(live, "7d", at) == 1);
        CHECK(cluster::window_pick(live, "5h", at + 200) == -1); // every one past its reset
        CHECK(cluster::window_pick({}, "5h", at) == -1);
        CHECK(cluster::window_length("5h") == 18000 && cluster::window_length("7d sonnet") == 604800 && cluster::window_length("extra usage") == 0);
        CHECK(cluster::window_counts("7d", "claude-opus-5-5") && cluster::window_counts("7d opus", "claude-opus-5-5")
            && !cluster::window_counts("7d opus", "claude-sonnet-5-5") && !cluster::window_counts("7d", "gpt-6"));
        std::vector<cluster::UsageWindow> windows;
        cluster::window_seen(windows, {"7d", 0.06, 0.03, at + 500, -1.0, -1.0, "", at - 80});
        cluster::window_seen(windows, {"7d", 0.12, -1.0, at + 500, -1.0, -1.0, "", at});       // a newer turn: its value, the share of Claude Code follows
        CHECK(windows.size() == 1 && windows[0].used == 0.12 && std::abs(windows[0].code - 0.06) < 1e-9 && windows[0].at == at);
        cluster::window_seen(windows, {"7d", 0.01, -1.0, at + 500, -1.0, -1.0, "", at - 10});  // older: ignored
        CHECK(windows[0].used == 0.12);
        cluster::window_seen(windows, {"7d", 0.9, -1.0, at + 100, -1.0, -1.0, "", at + 5});    // a window before this one: ignored
        CHECK(windows[0].used == 0.12);
        const std::vector<cluster::UsageWindow> merged = cluster::windows_merge({{"7d", 0.06, -1.0, at + 500, -1.0, -1.0, "", 0}}, at - 60,
            {{"7d", 0.12, -1.0, at + 500, -1.0, -1.0, "", at}, {"5h", 0.3, -1.0, at + 900, -1.0, -1.0, "", at}, {"old", 0.5, -1.0, at - 1, -1.0, -1.0, "", at}}, at);
        CHECK(merged.size() == 2 && merged[0].used == 0.12 && merged[1].name == "5h");
        std::vector<cluster::UsageWindow> over = {{"5h", 0.4, 0.2, at - 1, -1.0, -1.0, "", at - 100}};
        cluster::windows_expire(over, at);
        CHECK(over[0].used == 0.0 && over[0].code == 0.0 && over[0].reset == 0);
        // a time of another day told with its day, a week away with its date
        const std::int64_t now = 1800000000;
        CHECK(cluster::day_clock(now, now).size() == 5);
        CHECK(cluster::day_clock(now + 2 * 86400, now).size() == 9);    // "Sun 17:50"
        CHECK(cluster::day_clock(now + 7 * 86400, now).size() == 12);   // "24 Dec 17:50"
        // a label / value never past the width, never glued
        CHECK(cluster::fit_rows("turns", "2", 36).size() == 1);
        // a row of the session list: what gives way, in order, as it narrows; 2 blanks between its groups, a number never cut
        for (const std::size_t width: {24UL, 28UL, 34UL, 40UL, 60UL})
            for (const std::string name: {"xcluster", "a-very-long-name", "会話の名前です長い"})
                for (const std::string tasks: {"", "✓0/0", "✓9/15", "✓120/250"})
                    for (const std::string tokens: {"95k (<0.1%)", "73.0M (11% 7d)", "1.25G (100%)"})
                        for (const std::size_t badge: {0UL, 3UL, 4UL}) {
                            const cluster::RowFit fit = cluster::row_fit(width - 1, 4, name, tasks, tokens, badge);
                            const std::size_t used = 4 + static_cast<std::size_t>(ftxui::string_width(fit.name)) + (tasks.empty() || fit.below ? 0 : 2 + static_cast<std::size_t>(ftxui::string_width(tasks)))
                                + 2 + static_cast<std::size_t>(ftxui::string_width(fit.tokens)) + (badge > 0 ? 2 + badge : 0);
                            CHECK(used <= width - 1);
                            CHECK(fit.name == name || used + 1 >= width - 1); // cut only for lack of room (1 cell left: a wide character)
                            CHECK(tokens.starts_with(fit.tokens.substr(0, fit.tokens.find(' '))) && !fit.tokens.empty()); // the count whole
                        }
        CHECK(cluster::row_fit(60, 4, "xcluster", "✓9/15", "73.0M (2.8%)", 3).tokens == "73.0M (2.8%)");
        CHECK(cluster::row_fit(31, 4, "xcluster", "✓9/15", "73.0M (2.8% 7d)", 0).tokens == "73.0M 2.8%");
        CHECK(cluster::row_fit(27, 4, "xcluster", "✓9/15", "73.0M (2.8%)", 0).below);
        // the narrow list (29 cells): without a badge nothing gives way, with one only that row does
        CHECK(cluster::row_fit(29, 4, "xcluster", "", "203.8M (15%)", 0).tokens == "203.8M (15%)");
        CHECK(cluster::row_fit(29, 4, "xcluster", "", "203.8M (15%)", 3).tokens == "203.8M 15%");
        CHECK(cluster::row_fit(29, 4, "xsuite-redesign", "", "95k (0%)", 0).name == "xsuite-redesign");
        CHECK(cluster::row_fit(29, 4, "xsuite-integration", "", "150.8M (11%)", 0).name == "xsuite-integ…");
        CHECK(cluster::row_fit(29, 4, "会話の名前", "", "95k (0%)", 0).name == "会話の名前");
        CHECK(cluster::cell_cut("abcdef", 6) == "abcdef" && cluster::cell_cut("abcdef", 4) == "abc…");
        CHECK(cluster::cell_cut("会話の名前", 6) == "会話…" && cluster::cell_cut("≈ Idéation", 8) == "≈ Idéat…");
        for (const std::size_t width: {12, 36, 80})
            for (const auto &[left, right]: cluster::fit_rows("burn", "7d ~2.2%/h, out ~Thu 17:50 (reset Tue 15:00) averylongwordwithoutanyspaceatallinit", width)) {
                CHECK(left.size() <= width + 2 && right.size() <= width + 2);       // an ellipsis: 3 bytes, 1 cell
                CHECK(left.empty() || right.empty() || left.size() + 1 + right.size() <= width);
            }
    }
    { // the session list in its real lines: 17 sessions under two bars (the annexes last), at small and large heights, the shown one anywhere
        std::vector<cluster::ListRow> rows;
        for (std::size_t i = 0; i < 17; ++i) {
            const int bar = i == 0 || i == 12 ? 1 : 0;
            rows.push_back({bar, 1, i % 3 == 0 ? 3 : 2, i % 4 != 0}); // drawn first, a session gets its bar again
        }
        for (const int height: {6, 10, 16, 26, 45, 80})
            for (const std::size_t shown: {0UL, 7UL, 15UL, 16UL, 17UL})
                for (const std::size_t first: {0UL, 5UL, 16UL}) {
                    const cluster::ListFit fit = cluster::list_fit(rows, shown, first, height, true);
                    int used = (fit.first > 0 ? 1 : 0) + (fit.last < rows.size() ? 1 : 0);
                    for (std::size_t i = fit.first; i < fit.last; ++i)
                        used += (i == fit.first ? rows[i].top : rows[i].lead) + fit.lines(rows[i], i == shown);
                    CHECK(fit.first < fit.last && used <= height);                  // nothing cut off
                    CHECK(shown >= rows.size() || (shown >= fit.first && shown < fit.last)); // the shown one drawn, whole
                    CHECK(shown >= rows.size() || fit.lines(rows[shown], true) == rows[shown].full);
                }
        // scrolled over from one end to the other: every session drawn once or more, the last one reached
        for (const int height: {10, 20, 30}) {
            std::set<std::size_t> drawn;
            for (std::size_t first = 0; first < rows.size(); ++first) {
                const cluster::ListFit fit = cluster::list_fit(rows, rows.size(), first, height, false);
                for (std::size_t i = fit.first; i < fit.last; ++i)
                    drawn.insert(i);
            }
            CHECK(drawn.size() == rows.size());
        }
        CHECK(cluster::list_fit(rows, 3, 0, 80, true).level == 0);                  // room for all: whole rows
        CHECK(cluster::list_fit(rows, 3, 0, 30, true).level > 0 && cluster::list_fit(rows, 3, 0, 30, true).last == 17); // compacted before cut
        CHECK(cluster::list_fit(rows, 0, 0, 10, true).last < 17);
        CHECK(cluster::list_fit(rows, rows.size(), 12, 2, false).bare && !cluster::list_fit(rows, rows.size(), 12, 6, false).bare); // tiny: the row, not its bar
        CHECK(cluster::list_fit(rows, 0, 0, 2, true).lines(rows[0], true) == 1 && cluster::list_fit(rows, 0, 0, 2, true).last == 1); // and the "more" line under it
    }
    { // $category: the start of a word, a letter after it; never a variable, a path, an expression or code
        CHECK(cluster::category_word("$bugfix", 0) == 7 && cluster::category_word("see $dev.", 4) == 8 && cluster::category_word("$Bug,", 0) == 4);
        for (const std::string text: {"$", "$5", "$_x", "${x}", "$(ls)", "$HOME", "$home/x", "$dir=1", "a$bug", "```\n$bug\n```"})
            CHECK(cluster::category_word(text, text.find('$')) == 0);
        CHECK(cluster::in_code("a `$x", 4) && cluster::in_code("```\n$x", 4) && !cluster::in_code("`a` $x", 4) && !cluster::in_code("`\n$x", 2));
        const std::set<std::string> known = {"$bugfix", "#core", "#bugfix"};
        CHECK(cluster::prompt_marks("$bugfix and $docs", known).size() == 1);      // an unknown category: left as text
        CHECK(cluster::prompt_marks("`$bugfix` ! $bugfix", known).size() == 2);   // the code, then the category out of it
        CHECK(cluster::prompt_marks("! echo $bugfix", known).empty());
        CHECK(cluster::prompt_marks("#bugfix", known).size() == 1);                // a category written with #: still coloured
        cluster::Editor editor;
        cluster::CompletionKind asked = cluster::CompletionKind::None;
        editor.setProvider([&asked](const cluster::CompletionKind kind, const std::string&) {
            asked = kind;
            return std::vector<cluster::Candidate>{};
        });
        for (const auto &[typed, kind]: std::vector<std::pair<std::string, cluster::CompletionKind>>{{"$", cluster::CompletionKind::Category},
                {"see $bu", cluster::CompletionKind::Category}, {"#co", cluster::CompletionKind::Tag}, {"$5", cluster::CompletionKind::None},
                {"$HOME", cluster::CompletionKind::None}, {"`$bu", cluster::CompletionKind::None}, {"! $bu", cluster::CompletionKind::None}}) {
            asked = cluster::CompletionKind::None;
            editor.setText("");
            editor.insert(typed);
            CHECK((kind == cluster::CompletionKind::None ? asked != cluster::CompletionKind::Category : asked == kind));
        }
        cluster::SessionSpec one;
        cluster::SessionSpec two;
        one.category = "bugfix";
        one.tags = {"core"};
        two.category = "docs";
        const cluster::Taxonomy taxonomy = cluster::Taxonomy::from_json(cluster::Json{{"parents", {{"bugfix", "dev"}, {"core", ""}, {"spare", ""}}}});
        const std::map<std::string, std::size_t> counts = cluster::category_counts(taxonomy, {one, two});
        CHECK(counts.at("dev") == 1 && counts.at("bugfix") == 1 && counts.at("docs") == 1 && counts.at("spare") == 0 && !counts.contains("core"));
    }
    { // improve the prompt: what must stay put aside and back as it was
        const std::string text = "/review fix teh bug of `foo()` in src/main.cpp:12 like ::worker said #core\n```py\nx  =  1\n```";
        const cluster::Masked masked = cluster::improve_mask(text);
        CHECK(masked.head == "/review " && masked.parts.size() == 5);
        CHECK(masked.text.find("foo()") == std::string::npos && masked.text.find("main.cpp") == std::string::npos && masked.text.find("x  =  1") == std::string::npos);
        const std::optional<std::string> back = cluster::improve_unmask(masked.text, masked);
        CHECK(back && *back == text);
        CHECK(cluster::improve_unmask("<<<PROMPT\n" + masked.text + "\nPROMPT>>>", masked) == back);
        CHECK(!cluster::improve_unmask("no mark kept", masked));
        CHECK(!cluster::improve_unmask(masked.text + " ⟦1⟧", masked));      // doubled
        CHECK(!cluster::improve_unmask(masked.text + " ⟦9⟧", masked));      // made up
        CHECK(!cluster::improve_unmask("", cluster::improve_mask("plain")));
        const cluster::Masked own = cluster::improve_mask("the mark ⟦1⟧ written by me");
        CHECK(own.parts.size() == 1 && cluster::improve_unmask(own.text, own) == std::optional<std::string>("the mark ⟦1⟧ written by me"));
        CHECK(cluster::improve_mask("/home/me/file.txt is wrong").head.empty());
        CHECK(!cluster::improve_refusal("  ").empty() && !cluster::improve_refusal("!ls").empty() && !cluster::improve_refusal(":q").empty());
        CHECK(!cluster::improve_refusal(std::string(cluster::IMPROVE_MAX + 1, 'a')).empty() && cluster::improve_refusal("fix it").empty());
        const std::optional<cluster::Json> asked = cluster::improve_questions(
            "<ask>{\"questions\": [{\"question\": \"Which?\", \"options\": [{\"label\": \"A\"}, \"B\"]}, {\"question\": \"Alone?\", \"options\": [\"A\"]}]}</ask>");
        CHECK(asked && asked->size() == 1 && (*asked)[0]["options"].size() == 2);
        CHECK(!cluster::improve_questions("a plain rewrite") && !cluster::improve_questions("<ask>not json</ask>"));
    }
    failures += vision_checks();
    failures += burn_checks();
    failures += shares_checks();
    failures += background_checks();
    failures += change_cost_checks();
    failures += pictures_checks();
    failures += aliases_checks();
    failures += table_checks();
    failures += field_checks();
    if (failures == 0) std::cout << "line_editor: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
