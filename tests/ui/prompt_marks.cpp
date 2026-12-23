/**************************************************************\
Edition:
##  @date 08/12/2026 by @author Tsukini

File Name:
##  @file prompt_marks.cpp

File Description:
##  Unit test of the marks of a prompt (cluster::prompt_marks: the
##  #labels and the `code` beside the @files, ::sessions, /words), of
##  the answers of a question in the transcript (answers_result,
##  answer_marks), of the #label completion of the editor of the
##  prompt and of the paths a text names (cluster::path_links). No
##  framework: exit code 0 = ok.
\**************************************************************/

#define _Attribute

#include <utils/utils.hpp>
#include "cluster/session/Display.hpp"
#include "cluster/session/Origin.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/ui/Editor.hpp"
#include <filesystem>
#include <functional>
#include <unistd.h>
#include <iostream>
#include <fstream>
#include <cstdint>
#include <string>
#include <vector>
#include <set>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL line " << line << ": " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static std::string marked(const std::string& text, const std::set<std::string>& known, const cluster::MarkKind kind)
{
    // the texts of the marks of a kind, joined by |
    std::string out;
    for (const cluster::PromptMark& mark: cluster::prompt_marks(text, known))
        if (mark.kind == kind) out += (out.empty() ? "" : "|") + text.substr(mark.start, mark.end - mark.start);
    return out;
}

static std::string tokens(const std::string& text, const std::vector<std::uint8_t>& marks)
{
    // the runs marked 1, joined by |
    std::string out;
    for (std::size_t b = 0; b < text.size();) {
        std::size_t end = b;
        while (end < text.size() && marks[end] == marks[b])
            ++end;
        if (marks[b] == 1) out += (out.empty() ? "" : "|") + text.substr(b, end - b);
        b = end;
    }
    return out;
}

int main(void)
{
    const std::set<std::string> known = {"review", "#bug", "#front-end"};

    // ::groups relative to the chat: g (global) > s2 (sub-global) > s3, s4 (sub-sessions); s5 sub-session of g; s6 annex
    {
        const cluster::Forest forest = {{"g", {"g", cluster::SessionKind::Global, ""}}, {"s2", {"s2", cluster::SessionKind::SubGlobal, "g"}},
            {"s3", {"s3", cluster::SessionKind::SubSession, "s2"}}, {"s4", {"s4", cluster::SessionKind::SubSession, "s2"}},
            {"s5", {"s5", cluster::SessionKind::SubSession, "g"}}, {"s6", {"s6", cluster::SessionKind::Annex, ""}}};
        const std::function<std::string(const std::string&, const std::string&)> group = [&forest](const std::string& from, const std::string& name) {
            const std::optional<std::vector<std::string>> ids = cluster::session_group(forest, from, name);
            if (!ids) return std::string("none");
            std::string out;
            for (const std::string& id: *ids)
                out += (out.empty() ? "" : ",") + id;
            return out;
        };
        CHECK(group("s2", "sub-session") == "s3,s4,s5");
        CHECK(group("s3", "sub-sessions") == "s4");
        CHECK(group("s3", "-sub-session") == "s5");
        CHECK(group("s2", ":sub-session") == "s3,s4,s5");
        CHECK(group("s3", "root") == "g");
        CHECK(group("s3", "here") == "s3");
        CHECK(group("g", "annexe") == "s6");
        CHECK(group("s3", "annex").empty());
        CHECK(group("s3", "word") == "none");
    }

    // F4 / Continue / Retry: its text by why the turn stopped, and the one line it is shown as
    {
        cluster::Snapshot snap;
        CHECK(cluster::continue_text(snap, false) == "[continue] Go on.");
        CHECK(cluster::resumable(snap).empty());
        snap.state = cluster::State::Idle;
        snap.stopped = true;
        CHECK(cluster::resumable(snap) == "continue");
        CHECK(cluster::continue_text(snap, false).starts_with("[continue] The user stopped"));
        CHECK(cluster::resume_line(cluster::continue_text(snap, false)) == "▸ Continue");
        snap.failure = "API Error: 529 Overloaded";
        CHECK(cluster::resumable(snap) == "failed");
        CHECK(cluster::continue_text(snap, false).starts_with("[retry] Last turn failed: API Error: 529 Overloaded. Redo the step"));
        CHECK(cluster::resume_line(cluster::continue_text(snap, false)) == "↻ Retry · API Error: 529 Overloaded");
        CHECK(cluster::resume_line("[continue] Your last request failed on an API error (529). Retry the step that failed, then go on with the work.") == "↻ Retry · 529");
        CHECK(cluster::resume_line("go on [continue] ").empty());
        CHECK(cluster::prompt_origin("", "[retry] Last turn failed: x. Redo the step that failed") == "continue");
    }

    // sessions by id or by an old name: "::current-name (s4)"; code, paths, versions and "(s4)" left alone
    {
        const cluster::SessionNames names = {{"s4", {"s4", "lead"}}, {"lead", {"s4", "lead"}}, {"old-lead", {"s4", "lead"}}, {"s9", {"s9", "s9"}}};
        CHECK(cluster::session_names_text("s4 did it, then s9.", names) == "::lead (s4) did it, then ::s9.");
        CHECK(cluster::session_names_text("ask ::old-lead and ::s4", names) == "ask ::lead (s4) and ::lead (s4)");
        CHECK(cluster::session_names_text("::lead (s4) and lead (s4)", names) == "::lead (s4) and lead (s4)");
        CHECK(cluster::session_names_text("`s4` a/s4 s4.txt v1.s4 -s4 s4x s5", names) == "`s4` a/s4 s4.txt v1.s4 -s4 s4x s5");
        CHECK(cluster::session_names_text("```\ns4\n```\ns4:", names) == "```\ns4\n```\n::lead (s4):");
    }

    // #labels: the known ones, their punctuation after left out; never an unknown one, never inside a word
    CHECK(marked("fix #bug, then #front-end.", known, cluster::MarkKind::Tag) == "#bug|#front-end");
    CHECK(marked("issue #12 and #include", known, cluster::MarkKind::Tag).empty());
    CHECK(marked("a#bug", known, cluster::MarkKind::Tag).empty());
    CHECK(marked("#BUG", known, cluster::MarkKind::Tag) == "#BUG");

    // `code`: on one line, its backticks in, nothing else marked inside it; ``` fences and an open one left alone
    CHECK(marked("run `make @all` now", known, cluster::MarkKind::Code) == "`make @all`");
    CHECK(marked("run `make @all` now", known, cluster::MarkKind::File).empty());
    CHECK(marked("``a ` b`` and `c`", known, cluster::MarkKind::Code) == "``a ` b``|`c`");
    CHECK(marked("```cpp\nint x;\n```", known, cluster::MarkKind::Code).empty());
    CHECK(marked("`a\nb`", known, cluster::MarkKind::Code).empty());
    CHECK(marked("an `open one", known, cluster::MarkKind::Code).empty());
    CHECK(marked("@file`x`", known, cluster::MarkKind::File) == "@file");

    // the marks of before: unchanged, in their order
    const std::vector<cluster::PromptMark> all = cluster::prompt_marks("/review @a.cpp ::xc #bug `x`", known);
    CHECK(all.size() == 5);
    for (std::size_t i = 1; i < all.size(); ++i)
        CHECK(all[i - 1].start < all[i].start);
    CHECK(marked("/nope here", known, cluster::MarkKind::Unknown) == "/nope");

    // a prompt sent: the #labels and the `code` are tokens too, an unknown /word never
    const std::string sent = "/nope #bug `x` plain";
    CHECK(tokens(sent, cluster::sent_marks(sent, "", known)) == "#bug|`x`");

    // the answers of a question: their tokens inside the quotes
    const std::string answers = "The user answered your questions: \"Which?\" = \"see ::xc and @a.cpp (note: #bug)\".";
    CHECK(cluster::answers_result(answers));
    CHECK(cluster::answers_result("User has answered your questions: \"a\"=\"b\""));
    CHECK(!cluster::answers_result("(no output)"));
    CHECK(tokens(answers, cluster::answer_marks(answers, known)) == "::xc|@a.cpp|#bug");

    // the editor of the prompt: #label completed (its query after the #), never in a !command
    cluster::Editor editor;
    cluster::CompletionKind asked = cluster::CompletionKind::None;
    std::string query;
    editor.setProvider([&asked, &query](const cluster::CompletionKind kind, const std::string& typed) {
        asked = kind;
        query = typed;
        return std::vector<cluster::Candidate>{{"bug", "bug", "2 sessions", false}};
    });
    editor.sync("fix #bu", 7);
    CHECK(asked == cluster::CompletionKind::Tag);
    CHECK(query == "bu");
    CHECK(editor.completing() && editor.kind() == cluster::CompletionKind::Tag && editor.completionStart() == 5);
    asked = cluster::CompletionKind::None;
    editor.sync("fix #b-u.g", 10);
    CHECK(asked == cluster::CompletionKind::Tag);
    asked = cluster::CompletionKind::None;
    editor.sync("a #(x", 5);
    CHECK(asked != cluster::CompletionKind::Tag);
    asked = cluster::CompletionKind::None;
    editor.sync("!echo #bu", 9);
    CHECK(asked != cluster::CompletionKind::Tag);

    // the paths a text names: absolute, relative to the folder, [label](path), path:line, the names under a folder named above; never a missing one
    {
        const std::filesystem::path root = std::filesystem::temp_directory_path() / ("xc-marks-" + std::to_string(::getpid()));
        std::filesystem::create_directories(root / "variants");
        std::filesystem::create_directories(root / "notes");
        std::ofstream(root / "notes" / "plan.md") << "x\n";
        std::ofstream(root / "variants" / "00-original.wav") << "x";
        std::ofstream(root / "shot.png") << "x";
        const std::string cwd = root.string();
        const std::string text = "See [the shot](shot.png), notes/plan.md:12 and " + cwd + "/variants/ then 00-original, 99-missing, plan, gone/x.md.";
        const std::vector<cluster::PathLink> plain = cluster::path_links(text, cwd);
        CHECK(plain.size() == 3);
        CHECK(plain.size() == 3 && plain[0].label == "the shot" && plain[0].path == cwd + "/shot.png" && text.substr(plain[0].start, plain[0].end - plain[0].start) == "[the shot](shot.png)");
        CHECK(plain.size() == 3 && plain[1].path == cwd + "/notes/plan.md" && plain[1].line == 12);
        CHECK(plain.size() == 3 && plain[2].path.starts_with(cwd + "/variants"));
        const std::vector<std::string> folders = cluster::path_folders(text, cwd);
        CHECK(folders.size() == 1);
        const std::vector<cluster::PathLink> named = cluster::path_links(text, cwd, folders);
        CHECK(named.size() == 4);
        CHECK(named.size() == 4 && named[3].label == "00-original" && named[3].path == cwd + "/variants/00-original.wav");
        CHECK(cluster::path_url("/a b/c") .ends_with("/a%20b/c") && cluster::path_url("/x").starts_with("file://"));
        CHECK(cluster::path_open(cwd + "/variants") == cluster::PathOpen::Folder && cluster::path_picture(cwd + "/shot.png"));
        const std::vector<std::string> editor = cluster::path_editor({"nvim"}, plain.size() == 3 ? plain[1] : cluster::PathLink{});
        CHECK(editor.size() == 3 && editor[1] == "+12");
        cluster::Json question = {{"question", "Which one?"}, {"options", {{{"label", "A"}, {"description", "see " + cwd + "/shot.png"}}, {{"label", "B"}}}}};
        cluster::path_previews(question, cwd);
        CHECK(question["options"][0].contains("preview") && question["options"][0]["preview"].get<std::string>().find("shot.png") != std::string::npos);
        CHECK(!question["options"][1].contains("preview"));
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    if (failures == 0) std::cout << "prompt_marks: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
