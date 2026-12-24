/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file markdown_tables.cpp

File Description:
##  The markdown tables: one splitter and reader for every front-end, the cases shared with the page (table_cases.json),
##  a translation that never alters one
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* std */
#include <iostream>                 // std::cerr
#include <optional>                 // std::optional
#include <cstddef>                  // std::size_t
#include <fstream>                  // std::ifstream
#include <string>                   // std::string
#include <vector>                   // std::vector

/* xcluster */
#include "cluster/base/Tools.hpp"   // cluster::table_at, cluster::keep_tables, cluster::Json

//----------------------------------------------------------------//
/* FUNCTION */

int table_checks(void); // called by line_editor.cpp

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL markdown_tables.cpp:" << line << ": " << what << std::endl;
}

int table_checks(void)
{
    // the cases shared with the page (tests/web/tables.py): the same cells for every front-end
    std::ifstream file(std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/table_cases.json");
    const cluster::Json cases = cluster::Json::parse(file, nullptr, false);
    check(cases.is_array() && !cases.empty(), "the cases read", __LINE__);
    if (!cases.is_array()) return failures;
    for (const cluster::Json& one: cases) {
        const std::string name = one["name"].get<std::string>();
        const std::optional<cluster::Table> got = cluster::table_at(one["lines"].get<std::vector<std::string>>(), one["at"].get<std::size_t>());
        const cluster::Json& want = one["want"];
        check(got.has_value() == !want.is_null(), name + ": a table found or not", __LINE__);
        if (!got || want.is_null()) continue;
        check(cluster::Json(got->grid) == want["grid"], name + ": the cells " + cluster::Json(got->grid).dump(), __LINE__);
        check(got->header == want["header"].get<bool>(), name + ": the header", __LINE__);
        cluster::Json align = cluster::Json::array();
        for (const char side: got->align)
            align.push_back(side == 0 ? std::string() : std::string(1, side));
        check(align == want["align"], name + ": the alignment " + align.dump(), __LINE__);
        check(got->end == want["end"].get<std::size_t>(), name + ": its end", __LINE__);
        check(got->foot == want.value("foot", cluster::Table().foot), name + ": its total", __LINE__);
    }

    // a translation never alters a table: put back as written, refused when cells are lost
    const std::string original = "Sessions:\n\n| | Running now |\n|---|---|\n| Globals | 2 |\n\n```\n| not | a table |\n```\nend";
    const std::optional<std::string> kept = cluster::keep_tables(original, "Sessions :\n\n| | En cours |\n|---|---|\n| Global | 2 |\n\n```\n| not | a table |\n```\nfin");
    check(kept == "Sessions :\n\n| | Running now |\n|---|---|\n| Globals | 2 |\n\n```\n| not | a table |\n```\nfin", "translation: the table as written", __LINE__);
    check(!cluster::keep_tables(original, "Sessions :\n\n| En cours |\n|---|---|\n| Global | 2 |\nfin").has_value(), "translation: a cell lost, refused", __LINE__);
    check(!cluster::keep_tables(original, "Sessions :\n\nGlobals: 2\nfin").has_value(), "translation: a table lost, refused", __LINE__);
    check(cluster::keep_tables("a | b", "c | d") == "c | d", "translation: no table, as translated", __LINE__);
    return failures;
}
