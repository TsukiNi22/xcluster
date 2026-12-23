/**************************************************************\
Edition:
##  @date 05/12/2026 by @author Tsukini

File Name:
##  @file Manager-Images.cpp

File Description:
##  The image generation of the sessions ([images], the MCP tool image_generate): the provider, its model and its key chosen, the
##  file named (in the folder of the session or of the images), templates/images.py run (its request and the key in its environment),
##  each image counted and written down in <data>/images/log.jsonl
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>                    // _cold, utils::exception::*

/* project */
#include "cluster/Templates.hpp"              // cluster::templates::IMAGES_SCRIPT
#include "cluster/manager/Manager.hpp"        // cluster::Manager
#include "cluster/base/Tools.hpp"             // cluster::capture_env, cluster::data_dir, cluster::expand_home, cluster::json_parse

/* type */
#include <filesystem>                         // std::filesystem
#include <optional>                           // std::optional
#include <fstream>                            // std::ifstream, std::ofstream
#include <cstdint>                            // std::int64_t
#include <string>                             // std::string
#include <cctype>                             // std::isalnum, std::tolower
#include <ctime>                              // std::tm, std::strftime

/* tools */
_cold static std::string day_(const std::int64_t time, const char* format)
{
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm local{};
    localtime_r(&t, &local);
    char text[32];
    return std::string(text, std::strftime(text, sizeof(text), format, &local));
}

_cold static std::string slug_(const std::string& prompt)
{
    // the first words of the prompt, for the name of the file
    std::string out;
    for (const unsigned char c: prompt) {
        if (out.size() >= 40) break;
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    return out.empty() ? std::string("image") : out;
}

_cold static bool inside_(const std::filesystem::path& path, const std::filesystem::path& folder)
{
    // a path in this folder (.. and links resolved)
    const std::string inner = std::filesystem::weakly_canonical(path).string();
    const std::string outer = std::filesystem::weakly_canonical(folder).string();
    return !outer.empty() && (inner == outer || inner.starts_with(outer.back() == '/' ? outer : outer + "/"));
}

_cold static std::filesystem::path script_(void)
{
    // the script of the binary, written again when it changed (an update)
    const std::filesystem::path path = cluster::data_dir() / "image-generate.py";
    std::ifstream in(path, std::ios::binary);
    const std::string kept((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (kept != cluster::templates::IMAGES_SCRIPT) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << cluster::templates::IMAGES_SCRIPT;
    }
    return path;
}

/* images */
_cold std::size_t cluster::Manager::imagesToday(void) const
{
    // the images made today (the log of the generations)
    std::ifstream in(cluster::data_dir() / "images" / "log.jsonl");
    const std::string today = day_(cluster::now(), "%Y-%m-%d");
    std::size_t count = 0;
    for (std::string line; std::getline(in, line);)
        count += line.find("\"day\":\"" + today + "\"") != std::string::npos ? 1 : 0;
    return count;
}

_cold cluster::Json cluster::Manager::imageRun(const cluster::Json& args, const std::string& session)
{
    // one image, now (the caller asked the user first when it must): its answer {path, provider, model, bytes, mime, note}
    const cluster::ImagesConf& conf = this->config().images;
    const std::string provider = cluster::lower(args.value("provider", std::string()).empty() ? conf.provider : args.value("provider", std::string()));
    const std::string prompt = args.value("prompt", std::string());
    if (prompt.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "prompt: what the image shows");
    if (prompt.size() > 4000) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "prompt: 4000 characters at most");
    // its key: the one of its provider (xcluster auth login <provider>); a local one (comfyui, ollama) and a url of its own (a proxy,
    // an OpenAI-compatible server) need none
    std::string key;
    if (provider != "comfyui" && provider != "ollama") {
        key = this->_auth.key(provider).value_or("");
        if (key.empty() && conf.url.empty())
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no API key of " + provider + ": the user runs xcluster auth login " + provider);
    }
    // its file: in the folder of the session (out: a path in it), else in the folder of the images, never anywhere else
    const std::optional<cluster::Snapshot> snap = session.empty() ? std::nullopt : this->snapshot(session);
    const std::filesystem::path folder = snap && !snap->spec.cwd.empty() ? cluster::expand_home(snap->spec.cwd) : cluster::expand_home("~");
    const std::filesystem::path images = conf.dir.empty() ? cluster::data_dir() / "images" : cluster::expand_home(conf.dir);
    std::filesystem::path out = cluster::expand_home(args.value("out", std::string()));
    if (!out.empty() && out.is_relative()) out = folder / out;
    if (!out.empty() && !inside_(out, folder) && !inside_(out, images))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "out: a file in the folder of the session (" + folder.string() + ") or of the images");
    if (!out.empty() && cluster::hidden_path(out.string()))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "out: not a hidden file or folder");
    if (out.empty()) out = images / (day_(cluster::now(), "%Y%m%d-%H%M%S") + "-" + slug_(prompt) + ".png");
    const cluster::Json request = {{"provider", provider}, {"model", args.value("model", std::string()).empty() ? conf.model : args.value("model", std::string())},
        {"prompt", prompt}, {"size", args.value("size", std::string()).empty() ? conf.size : args.value("size", std::string())}, {"out", out.string()},
        {"url", conf.url}, {"workflow", conf.workflow}, {"key", key}, {"timeout", conf.timeout}};
    const cluster::Captured ran = cluster::capture_env({"python3", "-I", script_().string()}, {{"XCLUSTER_IMAGE", request.dump()}}, "", conf.timeout + 15);
    // its answer: its last line (a warning of Python may come before)
    const std::size_t last = ran.out.rfind("\n{");
    cluster::Json answer = cluster::json_parse(last == std::string::npos ? ran.out : ran.out.substr(last), nullptr, false);
    if (!answer.is_object()) answer = {{"ok", false}, {"error", "the image script failed: " + cluster::one_line(ran.out.empty() ? "code " + std::to_string(ran.code) : ran.out, 300)}};
    std::filesystem::create_directories(cluster::data_dir() / "images");
    std::ofstream log(cluster::data_dir() / "images" / "log.jsonl", std::ios::app);
    log << cluster::Json{{"day", day_(cluster::now(), "%Y-%m-%d")}, {"time", cluster::now()}, {"session", session}, {"provider", provider},
        {"model", answer.value("model", std::string())}, {"prompt", cluster::one_line(prompt, 300)}, {"ok", answer.value("ok", false)},
        {"path", answer.value("path", std::string())}}.dump() << "\n";
    if (!answer.value("ok", false)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "image not made: " + answer.value("error", std::string("?")));
    answer.erase("ok");
    return answer;
}
