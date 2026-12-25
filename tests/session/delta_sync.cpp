/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file delta_sync.cpp

File Description:
##  What a front-end holds after the syncs that send only what
##  changed (cluster/manager/sync/Delta.hpp): the same entries
##  as the core, whatever was added, trimmed, edited or read
##  again; the unchanged heavy fields taken back.
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/sync/Delta.hpp"
#include <algorithm>
#include <iostream>
#include <random>
#include <string>
#include <vector>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL session/delta_sync.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static cluster::Entry entry_(const std::string& text)
{
    return {cluster::EntryKind::Assistant, text, "", 1, ""};
}

static std::vector<std::uint64_t> hashes_(const std::vector<cluster::Entry>& entries)
{
    std::vector<std::uint64_t> out;
    for (const cluster::Entry& entry: entries)
        out.push_back(cluster::entry_hash(entry));
    return out;
}

// one sync: what the core sends for what the front-end holds, applied to it
static std::size_t sync_(std::vector<cluster::Entry>& held, const std::vector<cluster::Entry>& core)
{
    const cluster::Delta delta = cluster::entries_delta(hashes_(held), hashes_(core));
    std::vector<cluster::Entry> sent(core.begin() + static_cast<std::ptrdiff_t>(delta.keep), core.end());
    const std::size_t count = sent.size();
    CHECK(cluster::entries_apply(held, std::move(sent), delta));
    CHECK(hashes_(held) == hashes_(core));
    return count;
}

static void cases_(void)
{
    std::vector<cluster::Entry> core;
    std::vector<cluster::Entry> held;
    for (int i = 0; i < 100; ++i)
        core.push_back(entry_("e" + std::to_string(i)));
    CHECK(sync_(held, core) == 100);
    CHECK(sync_(held, core) == 0);                      // nothing changed: nothing sent
    core.push_back(entry_("new"));
    CHECK(sync_(held, core) == 1);                      // only the new one
    core.erase(core.begin(), core.begin() + 20);        // trimmed by the memory of the core
    CHECK(sync_(held, core) == 0);
    core.back().text += " streamed";                    // the last one grows
    CHECK(sync_(held, core) == 1);
    core.insert(core.begin(), {entry_("old1"), entry_("old2")}); // older ones read again
    (void)sync_(held, core);
    core.clear();                                       // cleared
    CHECK(sync_(held, core) == 0);
    core.assign(30, entry_("same"));                    // the same text many times
    (void)sync_(held, core);
    core.erase(core.begin(), core.begin() + 3);
    core.push_back(entry_("other"));
    (void)sync_(held, core);

    std::vector<cluster::Entry> wrong = {entry_("a")};
    CHECK(!cluster::entries_apply(wrong, {}, {0, 5}));  // not the ones held: everything asked again
}

static void random_(void)
{
    std::mt19937 random(7); // the same run each time
    std::vector<cluster::Entry> core;
    std::vector<cluster::Entry> held;
    for (int step = 0; step < 3000; ++step) {
        const std::size_t at = core.empty() ? 0 : random() % core.size();
        switch (random() % 6) {
            case 0: core.push_back(entry_("t" + std::to_string(random() % 20))); break;
            case 1: if (!core.empty()) core.erase(core.begin(), core.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(at, 5))); break;
            case 2: if (!core.empty()) core[at].text += "+"; break;
            case 3: core.insert(core.begin(), entry_("t" + std::to_string(random() % 20))); break;
            case 4: if (!core.empty()) core.erase(core.begin() + static_cast<std::ptrdiff_t>(at)); break;
            default: (void)sync_(held, core); break;
        }
    }
    (void)sync_(held, core);
}

static void fields_(void)
{
    std::map<std::string, std::size_t> told;
    cluster::Json held = {{"accounts", {1, 2}}, {"notices", {"a"}}, {"version", 1}};
    cluster::Json first = held;
    cluster::state_omit(first, told);
    CHECK(first == held);                               // never told: sent whole
    cluster::Json second = {{"accounts", {1, 2}}, {"notices", {"a", "b"}}, {"version", 2}};
    const cluster::Json expected = second;
    cluster::state_omit(second, told);
    CHECK(!second.contains("accounts"));                // unchanged: left out
    CHECK(second.contains("notices"));
    cluster::state_keep(second, held);
    CHECK(second == expected);
}

int main(void)
{
    cases_();
    random_();
    fields_();
    if (failures == 0) std::cout << "delta_sync: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
