/**************************************************************\
 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 02/12/2026 by @author Tsukini

File Name:
##  @file TokenStats.hpp

File Description:
##  The token statistics: where the tokens go, by period (today, 7 days, 30 days, lifetime) - by kind (input, cache written,
##  cache read, output, thinking), by origin of the turn (prompts, callbacks, communication, wake-ups, compactions...), by part of
##  the context (system prompt, tools, MCP, memory, skills, messages), by tool, by session, by model, by day - the heaviest turns
##  and the hot spots; rendered for a model (rtk), as Markdown, as a page and a PDF
\**************************************************************/

#ifndef TOKENSTATS_H
    #define TOKENSTATS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                // _cold, _nodiscard

    /* project */
    #include "../base/Types.hpp"              // cluster::Json

    /* type */
    #include <string>                         // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* DEFINE */

class Manager;

//----------------------------------------------------------------//
/* FUNCTION */

// The report, from the usage ledger of xcluster (its sessions): every period, every breakdown; session: that one only (empty: all)
_cold _nodiscard cluster::Json token_stats(cluster::Manager& manager, const std::string& session = "");

// The report as text: rtk (compact lines for a model), md (Markdown), html (a page); sections: the parts shown, separated by commas
// (total, kind, origin, context, tools, sessions, models, days, heaviest, hot; empty or "all": every one)
_cold _nodiscard std::string token_stats_text(const cluster::Json& report, const std::string& format, const std::string& sections = "");

// The report written to a file: md, rtk, json, html or pdf (the window of xcluster when built with it, else weasyprint, wkhtmltopdf
// or a Chromium); path: empty for <data>/exports/token-stats-<date>.<format>; its path
_cold std::string token_stats_export(const cluster::Json& report, const std::string& format, const std::string& path = "");

} // namespace end
#endif /* TOKENSTATS_H */
