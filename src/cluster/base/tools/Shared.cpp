/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Shared.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/base/Shared.hpp"
#include "cluster/base/Tools.hpp"
#include <sys/file.h>
#include <sys/stat.h>
#include <algorithm>
#include <optional>
#include <unistd.h>
#include <fstream>
#include <fcntl.h>
#include <cstdlib>
#include <thread>
#include <chrono>

#define SHARED_WAIT_STEPS 200 // of 100 ms: how long another one asking is waited for when nothing is known yet
#define SHARED_BACKOFF_STEPS 3 // a failing helper: its life doubled that many times at most

_cold static std::filesystem::path facts_dir_(void)
{
    const char* cache = std::getenv("XDG_CACHE_HOME");
    const std::filesystem::path root = cache != nullptr && cache[0] == '/' ? std::filesystem::path(cache) : cluster::expand_home("~/.cache");
    return root / "xcluster" / "facts";
}

_cold static std::filesystem::path drop_mark_(const std::string& name)
{
    // written by a drop: an answer asked before it (still being written) is never read as fresh
    return facts_dir_() / (name.substr(0, name.find('-')) + ".drop");
}

_cold std::string cluster::shared_stamp(const std::string& prefix)
{
    return cluster::file_stamps({facts_dir_(), drop_mark_(prefix)});
}

_cold std::string cluster::file_stamps(const std::vector<std::filesystem::path>& files)
{
    std::string out;
    for (const std::filesystem::path& file: files) {
        struct stat info{};
        if (::stat(file.c_str(), &info) != 0) out += "-;";
        else out += std::to_string(info.st_mtim.tv_sec) + "." + std::to_string(info.st_mtim.tv_nsec) + ":" + std::to_string(info.st_size) + ";";
    }
    return out;
}

_cold std::string cluster::shared_name(const std::string& kind, const std::string& setup)
{
    std::string name = kind;
    std::replace_if(name.begin(), name.end(), [](const char c) {return !std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_';}, '_');
    return name + "-" + std::to_string(std::hash<std::string>{}(setup));
}

_cold cluster::Json cluster::shared_fact(const std::string& name, const std::string& stamp, const int life, const std::function<cluster::Json(void)>& ask)
{
    const std::filesystem::path path = facts_dir_() / (name + ".json");
    const std::string wanted = stamp + cluster::file_stamps({drop_mark_(name)});
    bool fresh = false;
    int fails = 0; // how many times in a row its helper was stopped by its time
    const std::function<std::optional<cluster::Json>(void)> read = [&](void) -> std::optional<cluster::Json> {
        const std::optional<cluster::Json> copy = cluster::read_json(path);
        fresh = false;
        fails = 0;
        if (!copy || !copy->is_object() || !copy->contains("value") || copy->value("stamp", std::string()) != wanted) return std::nullopt;
        fails = copy->value("fails", 0);
        const std::int64_t kept = static_cast<std::int64_t>(life) << std::clamp(fails - 1, 0, SHARED_BACKOFF_STEPS);
        fresh = cluster::now() - copy->value("at", std::int64_t{0}) < kept;
        return std::optional<cluster::Json>(std::in_place, copy->at("value")); // a const Json converts two ways with libstdc++ 16
    };
    std::optional<cluster::Json> known = read();
    if (fresh) return *known;

    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    (void)::chmod(path.parent_path().c_str(), S_IRWXU);
    struct Lock { // freed whatever ends the asking
        const int fd;
        ~Lock()
        {
            if (this->fd >= 0) ::close(this->fd);
        }
    };
    const Lock lock{::open((path.string() + ".lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600)};
    bool locked = lock.fd >= 0 && ::flock(lock.fd, LOCK_EX | LOCK_NB) == 0;
    if (!locked && known) return *known; // another one asks: the last answer meanwhile
    for (int i = 0; !locked && lock.fd >= 0 && i < SHARED_WAIT_STEPS; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        locked = ::flock(lock.fd, LOCK_EX | LOCK_NB) == 0;
    }
    if (locked) {
        known = read(); // written while it was waited for
        if (fresh) return *known;
    }
    const cluster::Json value = ask();
    try {
        const bool failed = value.is_object() && value.value("failed", false);
        cluster::write_json(path, {{"at", cluster::now()}, {"stamp", wanted}, {"fails", failed ? fails + 1 : 0}, {"value", value}});
    } catch (const utils::exception::IException&) {} // not kept: asked again next time
    return value;
}

_cold void cluster::shared_fact_drop(const std::string& prefix)
{
    std::error_code error;
    for (const std::filesystem::directory_entry& file: std::filesystem::directory_iterator(facts_dir_(), error))
        if (file.path().filename().string().starts_with(prefix) && file.path().extension() == ".json") {
            std::error_code ignored;
            std::filesystem::remove(file.path(), ignored);
        }
    std::filesystem::create_directories(facts_dir_(), error);
    std::ofstream(drop_mark_(prefix), std::ios::trunc) << cluster::now();
}

_cold cluster::Json cluster::shared_run(const std::string& kind, const std::vector<std::string>& args, const std::string& stamp, const int life, const int timeout)
{
    std::string setup;
    for (const std::string& arg: args)
        setup += arg + '\n';
    return cluster::shared_fact(cluster::shared_name(kind, setup), stamp, life, [&args, timeout](void) {
        const cluster::Captured out = cluster::capture(args, "", timeout);
        return cluster::Json{{"code", out.code}, {"out", out.out}};
    });
}
