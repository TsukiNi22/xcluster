/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Embedded.cpp

File Description:
##  The bytes a display embeds left in its log, read back to be shown
\**************************************************************/

#define _Attribute
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/Embedded.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/base/Tools.hpp"
#include <filesystem>
#include <functional>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#include <map>

// below it a field stays in memory: reading it back would cost more than holding it
static constexpr std::size_t EMBEDDED_MIN = 16 * 1024;
static const std::string LEFT = "_left";

_cold static std::string ref_(const std::string& value)
{
    return std::to_string(value.size()) + ":" + std::to_string(std::hash<std::string>{}(value));
}

_cold static std::vector<std::string> keys_(const std::string& type)
{
    // the fields of a type that hold bytes (the "data" of a json display is its content, drawn as it is: kept)
    if (type == "image" || type == "audio") return {"data"};
    if (type == "diagram") return {"png", "svg"};
    if (type == "svg") return {"svg"};
    if (type == "file") return {"preview"};
    return {};
}

_cold static void each_(cluster::Json& display, const std::function<void(cluster::Json&)>& fn)
{
    // every object of a display that can embed bytes: itself, then each of its files
    fn(display);
    if (!display.contains("files") || !display["files"].is_array()) return;
    for (cluster::Json& file: display["files"])
        if (file.is_object()) fn(file);
}

_cold void cluster::embedded_slim(std::string& text, const std::filesystem::path& log, const std::uint64_t at)
{
    if (text.size() < EMBEDDED_MIN) return;
    cluster::Json display = cluster::json_parse(text, nullptr, false);
    if (!display.is_object() || !display.contains("type") || !display["type"].is_string()) return;
    const std::string type = display["type"].get<std::string>();
    const std::vector<std::string> keys = keys_(type);
    if (type == "audio" && !display.contains("seconds") && display.contains("data") && display["data"].is_string()) // its length kept: its players never read the sound back for it
        display["seconds"] = std::max(0.0, cluster::audio_seconds(utils::smanip::codec::Base64Codec().decode(display["data"].get<std::string>())));
    bool left = false;
    each_(display, [&keys, &left](cluster::Json& object) {
        for (const std::string& key: keys) {
            if (!object.contains(key) || !object[key].is_string()) continue;
            const std::string& value = object[key].get_ref<const std::string&>();
            if (value.size() < EMBEDDED_MIN) continue;
            object[key + LEFT] = ref_(value);
            object.erase(key);
            left = true;
        }
    });
    if (!left) return;
    display["left_in"] = log.string();
    display["left_at"] = at;
    text = display.dump(-1, ' ', false, cluster::JSON_LENIENT);
    text.shrink_to_fit();
}

_cold bool cluster::embedded_fill(cluster::Json& display)
{
    if (!display.is_object() || !display.contains("left_in") || !display["left_in"].is_string()) return true;
    const std::filesystem::path log = std::filesystem::path(display["left_in"].get<std::string>()).lexically_normal();
    if (log.parent_path() != (cluster::data_dir() / "logs").lexically_normal()) return false;
    const std::vector<std::string> keys = keys_(display.value("type", std::string()));
    std::map<std::string, std::string> found; // by ref: empty while not read
    std::size_t smallest = static_cast<std::size_t>(-1);
    each_(display, [&](cluster::Json& object) {
        for (const std::string& key: keys) {
            if (!object.contains(key + LEFT) || !object[key + LEFT].is_string()) continue;
            const std::string ref = object[key + LEFT].get<std::string>();
            found[ref] = "";
            smallest = std::min(smallest, static_cast<std::size_t>(std::strtoull(ref.c_str(), nullptr, 10)));
        }
    });
    std::size_t missing = found.size();
    const std::function<void(const std::string&)> take = [&](const std::string& line) {
        if (line.size() < smallest) return;
        const cluster::Json entry = cluster::json_parse(line, nullptr, false);
        if (!entry.is_object() || !entry.contains("text") || !entry["text"].is_string()) return;
        cluster::Json held = cluster::json_parse(entry["text"].get_ref<const std::string&>(), nullptr, false);
        if (!held.is_object()) return;
        each_(held, [&](cluster::Json& object) {
            for (const std::string& key: keys) {
                if (!object.contains(key) || !object[key].is_string()) continue;
                const auto it = found.find(ref_(object[key].get_ref<const std::string&>()));
                if (it == found.end() || !it->second.empty()) continue;
                it->second = object[key].get<std::string>();
                --missing;
            }
        });
    };
    std::ifstream file(log);
    std::string line;
    // where it was written first, then the whole log (written again since: rewound, a display updated)
    if (missing > 0 && file.seekg(static_cast<std::streamoff>(display.value("left_at", std::uint64_t{0}))) && std::getline(file, line)) take(line);
    if (missing > 0) {
        file.clear();
        file.seekg(0);
        while (missing > 0 && std::getline(file, line))
            take(line);
    }
    each_(display, [&](cluster::Json& object) {
        for (const std::string& key: keys) {
            if (!object.contains(key + LEFT) || !object[key + LEFT].is_string()) continue;
            const std::string& value = found[object[key + LEFT].get<std::string>()];
            if (value.empty()) continue;
            object[key] = value;
            object.erase(key + LEFT);
        }
    });
    if (missing > 0) return false;
    display.erase("left_in");
    display.erase("left_at");
    return true;
}

_cold std::string cluster::embedded_text(const std::string& text)
{
    if (text.find("\"left_in\"") == std::string::npos) return text;
    cluster::Json display = cluster::json_parse(text, nullptr, false);
    if (!display.is_object() || !display.contains("left_in")) return text;
    (void)cluster::embedded_fill(display);
    return display.dump(-1, ' ', false, cluster::JSON_LENIENT);
}
