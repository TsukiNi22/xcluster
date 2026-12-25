/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Pictures.hpp

File Description:
##  What the bytes of a picture say without decoding it (png,
##  jpeg, gif, webp): its size, whether it carries metadata (a
##  place, a camera), and the same picture without it
\**************************************************************/

#ifndef PICTURES_H
    #define PICTURES_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>           // _cold, _nodiscard
    #include <string>                    // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

struct PictureSize {
    int width = 0;          // 0: not a picture read here
    int height = 0;
};

//----------------------------------------------------------------//
/* FUNCTION */

// as it is shown: width and height swapped when its orientation turns it
_cold _nodiscard cluster::PictureSize picture_size(const std::string& bytes);

// it carries metadata: EXIF, XMP, a text
_cold _nodiscard bool picture_private(const std::string& bytes);

// the same pixels, the metadata dropped, the orientation kept; empty when it can not be done here
_cold _nodiscard std::string picture_clean(const std::string& bytes);

} // namespace end

#endif /* PICTURES_H */
