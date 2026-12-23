/**************************************************************\
Edition:
##  @date 15/12/2026 by @author Tsukini

File Name:
##  @file Paths.hpp

File Description:
##  The files and folders a text of a model names (an answer, a
##  question, its options): found, checked, opened from a link
\**************************************************************/

#ifndef CLUSTER_PATHS_H
    #define CLUSTER_PATHS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>      // _cold, _nodiscard
    #include "Types.hpp"            // cluster::Json
    #include <optional>             // std::optional
    #include <cstddef>              // std::size_t
    #include <string>               // std::string
    #include <vector>               // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* STRUCT */

// What a link of a path opens
enum class PathOpen {
    Folder,     // a folder: the file manager
    Picture,    // an image: the viewer ([ui] image_viewer, else the desktop's)
    App,        // a PDF, a video, a sound, an office file, a page: the application of the desktop
    Editor,     // a text: the editor
    Reveal,     // another binary, a launcher: never started, its folder shown
};

struct PathLink {
    std::size_t start = 0;      // bytes [start, end) of the text: the path as written, or the whole [label](path)
    std::size_t end = 0;
    std::string label;          // what is shown: the path as written, the label of a Markdown link
    std::string path;           // absolute, it exists
    int line = 0;               // path:12, path#L12 (0: none)
};

//----------------------------------------------------------------//
/* FUNCTION */

// the paths of a text that exist: /absolute, ~/home, relative to cwd (a/b, ./a, name.ext; cwd empty: not looked for), file:// addresses,
// [label](path), [Image: path], "a path with spaces"; path:12 and path#L12 keep their line. In order, never over each other
_cold _nodiscard std::vector<cluster::PathLink> path_links(const std::string& text, const std::string& cwd);
// the same, plus the bare names (a cell of a table, a line of a block: 00-original) that are an entry of one of these folders (by its name, or the stem
// of one entry only: 00-original -> 00-original.wav)
_cold _nodiscard std::vector<cluster::PathLink> path_links(const std::string& text, const std::string& cwd, const std::vector<std::string>& folders);
_cold _nodiscard std::vector<std::string> path_folders(const std::string& text, const std::string& cwd);      // the folders a text names (8 at most)
_cold _nodiscard std::string path_url(const std::string& path);             // file://host/path (an OSC 8 link of the terminal)
_cold _nodiscard std::optional<cluster::PathLink> path_link(const std::string& word, const std::string& cwd);    // a whole text that is one path
_cold _nodiscard cluster::PathOpen path_open(const std::string& path);      // how it is opened (its type, its first bytes)
_cold _nodiscard bool path_picture(const std::string& path);                // an image, by its name
_cold _nodiscard std::vector<std::string> path_editor(std::vector<std::string> editor, const cluster::PathLink& link);   // the command of the editor on it, at its line
// opened on the desktop (the window; the terminal for all but a text): the folder of a file never started; what was done, for the status line
_cold std::string path_desktop(const std::string& path, const std::string& viewer);
// for the web page: {"<as written>": {"path", "picture", "folder"}} of these texts; hidden: never a hidden file as a picture
_cold _nodiscard cluster::Json path_refs_json(const std::vector<std::string>& texts, const std::string& cwd);
// a question of a popup: an option without a preview that names an image (else the question does) gets it as its preview
_cold void path_previews(cluster::Json& question, const std::string& cwd);

} // namespace end

#endif /* CLUSTER_PATHS_H */
