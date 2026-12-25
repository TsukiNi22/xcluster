/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file embedded.cpp

File Description:
##  The bytes a display embeds left in the log of its session
##  (cluster/session/Embedded.hpp): memory holds a reference, the
##  same bytes are read back, also once the log was written again;
##  a file outside the logs never read.
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/session/Embedded.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/base/Tools.hpp"
#include <filesystem>
#include <unistd.h>
#include <iostream>
#include <cstdlib>
#include <fstream>
#include <string>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL session/embedded.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static std::string line_(const std::string& text)
{
    return cluster::Json{{"time", 1}, {"kind", static_cast<int>(cluster::EntryKind::Display)}, {"text", text}, {"tool", ""}, {"origin", ""}}.dump();
}

// a line added to a log, where it starts given back
static std::uint64_t add_(const std::filesystem::path& log, const std::string& line)
{
    std::error_code error;
    const std::uintmax_t at = std::filesystem::exists(log) ? std::filesystem::file_size(log, error) : 0;
    std::ofstream(log, std::ios::app) << line << "\n";
    return at;
}

static void cards_(const std::filesystem::path& log)
{
    const std::string first(200000, 'A');
    const std::string second(300000, 'B');
    const cluster::Json card = {{"type", "file"}, {"id", "d1"}, {"files", {{{"name", "a.png"}, {"preview", first}}, {{"name", "b.png"}, {"preview", second}},
        {{"name", "c.txt"}}}}}};
    (void)add_(log, line_(cluster::Json{{"type", "callout"}, {"id", "d0"}, {"text", "before"}}.dump()));
    const std::uint64_t at = add_(log, line_(card.dump()));
    std::string held = card.dump();
    cluster::embedded_slim(held, log, at);
    CHECK(held.size() < 1000);
    CHECK(cluster::json_parse(cluster::embedded_text(held)) == card);

    // written again: the line moved, then the log grown before it
    std::ofstream(log, std::ios::trunc) << line_(cluster::Json{{"type", "callout"}, {"text", std::string(500000, 'x')}}.dump()) << "\n" << line_(card.dump()) << "\n";
    CHECK(cluster::json_parse(cluster::embedded_text(held)) == card);

    // the log gone (/clear archived it): the reference kept, said not whole
    std::filesystem::remove(log);
    cluster::Json lost = cluster::json_parse(held);
    CHECK(!cluster::embedded_fill(lost));
    CHECK(lost.contains("left_in"));
    CHECK(cluster::embedded_text(held).size() < 1000);
}

static void kept_(const std::filesystem::path& log)
{
    // small ones stay, the content of a json display too, however big
    std::string small = cluster::Json{{"type", "image"}, {"data", std::string(100, 'A')}}.dump();
    const std::string before = small;
    cluster::embedded_slim(small, log, 0);
    CHECK(small == before);
    std::string content = cluster::Json{{"type", "json"}, {"data", std::string(200000, 'd')}}.dump();
    const std::string same = content;
    cluster::embedded_slim(content, log, 0);
    CHECK(content == same);
}

static void outside_(const std::filesystem::path& root)
{
    // a reference to a file outside the logs: never read
    const std::filesystem::path other = root / "other.jsonl";
    const std::string data(100000, 'S');
    const std::string text = cluster::Json{{"type", "image"}, {"data", data}}.dump();
    const std::uint64_t at = add_(other, line_(text));
    std::string held = text;
    cluster::embedded_slim(held, other, at);
    cluster::Json display = cluster::json_parse(held);
    CHECK(!cluster::embedded_fill(display));
    CHECK(!display.contains("data"));
    CHECK(cluster::display_bytes(display).empty());
    // and never taken from who shows something
    const cluster::Json ready = cluster::display_prepare({{"type", "callout"}, {"text", "t"}, {"left_in", other.string()}, {"left_at", 0}});
    CHECK(!ready.contains("left_in") && !ready.contains("left_at"));
}

static void sound_(const std::filesystem::path& log)
{
    // a sound of no known length: its length said before its bytes go
    std::string held = cluster::Json{{"type", "audio"}, {"data", std::string(100000, 'Q')}}.dump();
    cluster::embedded_slim(held, log, 0);
    const cluster::Json display = cluster::json_parse(held);
    CHECK(!display.contains("data") && display.contains("seconds"));
}

int main(void)
{
    const std::filesystem::path root = std::filesystem::temp_directory_path() / ("xcluster-embedded-" + std::to_string(::getpid()));
    std::filesystem::create_directories(root / "data" / "logs");
    (void)::setenv("XCLUSTER_DATA_DIR", (root / "data").c_str(), 1);
    const std::filesystem::path log = cluster::data_dir() / "logs" / "s1.jsonl";

    cards_(log);
    kept_(log);
    outside_(root);
    sound_(log);
    std::filesystem::remove_all(root);
    if (failures == 0) std::cout << "embedded: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
