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
##  @file Clipboard.cpp

File Description:
##  The clipboard of the computer read for a paste: files copied, a picture or a text, else why nothing
\**************************************************************/

//----------------------------------------------------------------//
/* INCLUDE */

/* cluster */
#include "cluster/desktop/Clipboard.hpp"
#include "cluster/base/Tools.hpp"                // capture, capture_big, has_command, trim, head_utf8, size_text, clean_utf8
#include "cluster/base/Paths.hpp"                // path_link

/* type */
#include <filesystem>                            // std::filesystem::is_regular_file
#include <algorithm>                             // std::find, std::any_of
#include <optional>                              // std::optional
#include <sstream>                               // std::istringstream
#include <cstdlib>                               // std::getenv

//----------------------------------------------------------------//
/* FUNCTION */

namespace {
    constexpr std::size_t URI_CAP = 1024U * 1024U; // a list of copied files: never more

    // the first line of what a tool said, short
    _cold std::string said_(const std::string& out)
    {
        const std::string line = cluster::trim(cluster::clean_utf8(out.substr(0, out.find('\n'))));
        return line.empty() ? std::string("no answer") : cluster::head_utf8(line, 100);
    }
}

_cold cluster::Clipboard cluster::clipboard_read(const std::size_t pictureCap, const std::size_t textCap,
    const std::function<void(const std::string&, std::size_t)>& told)
{
    cluster::Clipboard clip;
    const bool x11 = std::getenv("WAYLAND_DISPLAY") == nullptr && std::getenv("DISPLAY") != nullptr && cluster::has_command("xclip");
    const bool wayland = !x11 && cluster::has_command("wl-paste");
    if (!wayland && !cluster::has_command("xclip")) {
        clip.why = "no clipboard tool: install wl-clipboard (wl-paste), or xclip on X11";
        return clip;
    }
    const std::function<std::vector<std::string>(const std::string&)> reader = [wayland](const std::string& type) {
        if (wayland) return std::vector<std::string>{"wl-paste", "--no-newline", "--type", type};
        return std::vector<std::string>{"xclip", "-o", "-selection", "clipboard", "-t", type == "text" ? std::string("UTF8_STRING") : type};
    };
    const std::function<cluster::Captured(const std::string&, const std::size_t, const std::string&)> read = [&reader, &told](const std::string& type,
        const std::size_t cap, const std::string& what) {
        told(what, 0); // the step it starts
        return cluster::capture_big(reader(type), 120, cap, [&told, &what](const std::size_t size) {told(what, size);});
    };

    // its types: what it holds
    const cluster::Captured list = cluster::capture(wayland ? std::vector<std::string>{"wl-paste", "--list-types"}
        : std::vector<std::string>{"xclip", "-o", "-selection", "clipboard", "-t", "TARGETS"}, "", 5);
    if (list.code != 0) {
        const bool empty = list.out.find("Nothing is copied") != std::string::npos || list.out.find("No selection") != std::string::npos
            || list.out.find("target TARGETS not available") != std::string::npos;
        clip.why = empty ? std::string("the clipboard is empty") : "the clipboard could not be read: " + said_(list.out);
        return clip;
    }
    std::vector<std::string> types;
    std::istringstream lines(list.out);
    for (std::string line; std::getline(lines, line);)
        if (!cluster::trim(line).empty()) types.push_back(cluster::trim(line));
    if (types.empty()) {
        clip.why = "the clipboard is empty";
        return clip;
    }
    const std::function<bool(const std::string&)> holds = [&types](const std::string& type) {return std::find(types.begin(), types.end(), type) != types.end();};

    // files copied in a file manager: their paths (a folder: its path as a text, it cannot be attached)
    if (holds("text/uri-list")) {
        const cluster::Captured uris = read("text/uri-list", URI_CAP, "the files");
        std::string others;
        std::size_t skipped = 0;
        std::istringstream each(uris.code == 0 ? uris.out : std::string());
        for (std::string line; std::getline(each, line);) {
            line = cluster::trim(line);
            if (!line.starts_with("file:")) continue;
            const std::optional<cluster::PathLink> link = cluster::path_link(line, "");
            std::error_code failed;
            if (link && std::filesystem::is_regular_file(link->path, failed)) {
                clip.files.push_back(link->path);
            } else {
                if (link) others += (others.empty() ? "" : "\n") + link->path;
                ++skipped;
            }
        }
        if (!clip.files.empty()) {
            if (skipped > 0) clip.why = std::to_string(skipped) + " of the copied cannot be attached (a folder, or gone)";
            return clip;
        }
        if (skipped > 0) {
            clip.text = cluster::clean_utf8(others);
            clip.why = others.empty() ? "the copied file is not on this computer (moved or deleted)" : "a folder cannot be attached: its path is pasted";
            return clip;
        }
    }

    // a picture: the format as its source gives it
    std::string picture;
    for (const char* wanted: {"image/png", "image/jpeg", "image/webp", "image/gif"})
        if (picture.empty() && holds(wanted)) picture = wanted;
    for (const std::string& type: types)
        if (picture.empty() && type.starts_with("image/")) picture = type;
    if (!picture.empty()) {
        const cluster::Captured image = read(picture, pictureCap, "the image");
        if (image.code == -2) {
            clip.why = "the image of the clipboard is too big (over " + cluster::size_text(pictureCap) + ")";
            return clip;
        }
        if (image.code == 0 && !image.out.empty()) {
            clip.picture = image.out;
            return clip;
        }
        clip.why = image.code == 0 ? std::string("the image of the clipboard is empty") : "the image of the clipboard could not be read: " + said_(image.out);
    }

    // a text
    const bool textual = std::any_of(types.begin(), types.end(), [](const std::string& type) {
        return type.starts_with("text/") || type == "UTF8_STRING" || type == "STRING" || type == "TEXT";
    });
    if (!textual) {
        if (!clip.why.empty()) return clip;
        std::string held;
        for (std::size_t i = 0; i < types.size() && i < 3; ++i)
            held += (held.empty() ? "" : ", ") + types[i];
        clip.why = "the clipboard holds " + cluster::head_utf8(cluster::clean_utf8(held), 80) + ": not a text, a picture or files";
        return clip;
    }
    const cluster::Captured text = read("text", textCap, "the text");
    if (text.code == -2) {
        clip.why = "the text of the clipboard is too big (over " + cluster::size_text(textCap) + ")";
    } else if (text.code != 0) {
        clip.why = "the text of the clipboard could not be read: " + said_(text.out);
    } else {
        clip.text = cluster::clean_utf8(text.out);
        if (clip.text.empty()) clip.why = "the clipboard holds an empty text";
        else clip.why.clear();
    }
    return clip;
}
