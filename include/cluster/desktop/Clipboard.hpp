/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Clipboard.hpp

File Description:
##  The clipboard of the computer read for a paste: files copied, a picture or a text, else why nothing
\**************************************************************/

#ifndef CLIPBOARD_H
    #define CLIPBOARD_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>              // _cold, _nodiscard

    /* type */
    #include <functional>                   // std::function
    #include <cstddef>                      // std::size_t
    #include <string>                       // std::string
    #include <vector>                       // std::vector

namespace cluster { // namespace start

//----------------------------------------------------------------//
/* STRUCT */

struct Clipboard {
    std::string text;                   // the text to paste
    std::string picture;                // the bytes of a picture
    std::vector<std::string> files;     // the files of this computer copied (a file manager)
    std::string why;                    // nothing (or not everything) to paste: why, one short line
};

//----------------------------------------------------------------//
/* FUNCTION */

// read with wl-paste (xclip on X11): the files copied, else a picture, else a text, else why; told: what is read and its size so far (0: it starts)
_cold _nodiscard cluster::Clipboard clipboard_read(const std::size_t pictureCap, const std::size_t textCap,
    const std::function<void(const std::string&, std::size_t)>& told);

} // namespace end

#endif /* CLIPBOARD_H */
