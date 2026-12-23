/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Gauge.hpp

File Description:
##  The bar of a text of a popup (/context, /usage), read for the front-ends that colour it
\**************************************************************/

#ifndef GAUGE_H
    #define GAUGE_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>  // _cold, _nodiscard
    #include <optional>         // std::optional
    #include <string>           // std::string

namespace cluster { // namespace start

//----------------------------------------------------------------//
/* STRUCT */

struct GaugeParts {
    std::size_t from = 0;   // the first byte of the bar in the text
    std::size_t to = 0;     // the byte after it
    std::string filled;     // █ (a gauge), ■ (a share)
    std::string rest;       // ░, □
    bool share = false;     // ■ / □: a share, not a gauge
    int percent = 0;        // the percent written after the bar, 0 without
};

//----------------------------------------------------------------//
/* PROTOTYPE */

_cold _nodiscard std::optional<cluster::GaugeParts> gauge_parts(const std::string& text); // none: no bar in the text

} // namespace end
#endif /* GAUGE_H */
