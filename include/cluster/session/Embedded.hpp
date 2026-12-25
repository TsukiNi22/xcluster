/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Embedded.hpp

File Description:
##  The bytes a display embeds (a picture, a sound, a drawn
##  diagram, the previews of files) left in the log of its session:
##  memory keeps where they are, they are read back to be shown
\**************************************************************/

#ifndef EMBEDDED_H
    #define EMBEDDED_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>        // _cold, _nodiscard
    #include "../base/Types.hpp"      // cluster::Json
    #include <filesystem>             // std::filesystem::path
    #include <cstdint>                // std::uint64_t
    #include <string>                 // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* FUNCTION */

// the text of a display (JSON) without its big fields: each one "<key>_left" (its size, its hash), "left_in" the log that holds
// them, "left_at" where its line starts; unchanged when it has none
_cold void embedded_slim(std::string& text, const std::filesystem::path& log, const std::uint64_t at);
// those fields read back from the log (true: nothing is missing), a log outside the ones of xcluster never read
_cold bool embedded_fill(cluster::Json& display);
// the same on a text: the whole one, or as it is
_cold _nodiscard std::string embedded_text(const std::string& text);

} // namespace end
#endif /* EMBEDDED_H */
