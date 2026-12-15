/**************************************************************\
Edition:
##  @date 08/12/2026 by @author Tsukini

File Name:
##  @file prompt_marks.cpp

File Description:
##  Unit test of the marks of a prompt (cluster::prompt_marks: the
##  #labels and the `code` beside the @files, ::sessions, /words), of
##  the answers of a question in the transcript (answers_result,
##  answer_marks) and of the #label completion of the editor of the
##  prompt. No framework: exit code 0 = ok.
\**************************************************************/

#define _Attribute

#include <utils/utils.hpp>
#include "cluster/Actions.hpp"
#include "cluster/Editor.hpp"
#include <iostream>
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

    if (failures == 0) std::cout << "prompt_marks: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
