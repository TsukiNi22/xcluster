/**************************************************************\
Edition:
##  @date 21/10/2026 by @author Tsukini

File Name:
##  @file Docs.hpp

File Description:
##  The documentation of xcluster, online (the gh-pages of its
##  repository): the page of each screen of the app (docs-map.json,
##  embedded), its search (the index of the site), the browser
\**************************************************************/

#ifndef CLUSTER_DOCS_H
    #define CLUSTER_DOCS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>        // _cold, _nodiscard
    #include "../base/Types.hpp"      // cluster::Json
    #include <cstddef>                // std::size_t
    #include <string>                 // std::string
    #include <vector>                 // std::vector

    //----------------------------------------------------------------//
    /* DEFINE */

    #ifndef CLUSTER_DOCS_URL
        #define CLUSTER_DOCS_URL "https://tsukini22.github.io/xcluster/docs/" // the CMake option XCLUSTER_DOCS_URL
    #endif

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct DocOpened {
    std::string url;                // what was opened (or would be: no display)
    bool opened = false;
};

//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard std::string url_encode(const std::string& text);                             // a value in an address: letters, digits, -_.~ kept, the rest %XX
_cold _nodiscard std::string docs_url(const std::string& page = "");                          // the page online ("settings.html#id"), "": the home page
_cold _nodiscard std::string docs_origin(void);                                               // "https://tsukini22.github.io" (the CSP of the web page)
_cold _nodiscard std::string docs_map(void);                                                  // docs-map.json, embedded: the screens of the app and their page
_cold _nodiscard cluster::Json docs_search(const std::string& query, const std::string& lang, std::size_t limit = 8);    // {results: [{k, t, d, u}], url}: c2dmp-hsm
_cold _nodiscard std::string docs_page(const std::string& screen);                            // a screen of the app (settings, question...) -> "page.html#id"
_cold _nodiscard std::vector<std::string> docs_screens(void);                                // the screens that have a page (docs-map.json), for the palette
_cold _nodiscard cluster::DocOpened docs_open(const std::string& target);                     // in the browser of the desktop; target: a screen, a page or empty

} // namespace end
#endif /* CLUSTER_DOCS_H */
