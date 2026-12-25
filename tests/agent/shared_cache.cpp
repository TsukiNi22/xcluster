/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file shared_cache.cpp

File Description:
##  The cache of the slow outside facts shared by every
##  instance (cluster/base/Shared.hpp): one asker for two
##  processes, a dead one, a change of what it depends on,
##  a refusal, a failing helper. In a cache folder of its own.
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/base/Shared.hpp"
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <iostream>
#include <cstdlib>
#include <fstream>
#include <string>
#include <chrono>
#include <thread>

static int failures = 0;

static void check(const bool ok, const std::string& what, const int line)
{
    if (ok) return;
    ++failures;
    std::cerr << "FAIL agent/shared_cache.cpp:" << line << " " << what << std::endl;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

static std::string folder_; // the cache of this run

// one line per time the fact is really asked, by any process
static void asked_(void)
{
    std::ofstream(folder_ + "/asked", std::ios::app) << "x\n";
}

static std::size_t times_(void)
{
    std::ifstream in(folder_ + "/asked");
    std::size_t lines = 0;
    for (std::string line; std::getline(in, line);)
        ++lines;
    return lines;
}

static cluster::Json fact_(const std::string& name, const std::string& stamp, const int life, const int slow = 0, const bool failed = false)
{
    return cluster::shared_fact(name, stamp, life, [slow, failed](void) {
        asked_();
        std::this_thread::sleep_for(std::chrono::milliseconds(slow));
        return cluster::Json{{"ready", !failed}, {"failed", failed}};
    });
}

static void two_processes_(void)
{
    const std::size_t before = times_();
    const pid_t child = ::fork(); // xstyle: ignore LU-SYSCALL (another instance)
    if (child == 0) ::_exit(fact_("auth-two", "s", 60, 700).value("ready", false) ? 0 : 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(150)); // the child holds the lock
    CHECK(fact_("auth-two", "s", 60, 700).value("ready", false));
    int status = 0;
    CHECK(::waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(times_() == before + 1); // asked once for both
}

static void dead_asker_(void)
{
    const std::size_t before = times_();
    const pid_t child = ::fork(); // xstyle: ignore LU-SYSCALL (another instance, ended while it asks)
    if (child == 0) {
        (void)cluster::shared_fact("auth-dead", "s", 60, [](void) -> cluster::Json {
            asked_();
            ::_exit(0);
        });
        ::_exit(1);
    }
    int status = 0;
    CHECK(::waitpid(child, &status, 0) == child);
    const std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    CHECK(fact_("auth-dead", "s", 60).value("ready", false));
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(5)); // never blocked by it
    CHECK(times_() == before + 2);
}

static void changes_(void)
{
    const std::string file = folder_ + "/credentials.json";
    const std::string missing = cluster::file_stamps({file});
    (void)fact_("auth-file", missing, 60);
    std::size_t before = times_();
    (void)fact_("auth-file", cluster::file_stamps({file}), 60);
    CHECK(times_() == before); // nothing changed
    std::ofstream(file) << "{}";
    CHECK(cluster::file_stamps({file}) != missing);
    (void)fact_("auth-file", cluster::file_stamps({file}), 60);
    CHECK(times_() == before + 1); // the credential file written

    (void)fact_("models-x", "s", 60);
    before = times_();
    const std::string stamp = cluster::shared_stamp("auth-");
    cluster::shared_fact_drop("auth-"); // a 401, a login
    CHECK(cluster::shared_stamp("auth-") != stamp);
    (void)fact_("auth-file", cluster::file_stamps({file}), 60);
    CHECK(times_() == before + 1);
    (void)fact_("models-x", "s", 60);
    CHECK(times_() == before + 1); // the other facts stay
}

static void failing_helper_(void)
{
    std::size_t before = times_();
    (void)fact_("auth-slow", "s", 1, 0, true);
    (void)fact_("auth-slow", "s", 1, 0, true);
    CHECK(times_() == before + 1); // a failure is kept too
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    (void)fact_("auth-slow", "s", 1, 0, true); // asked again: it now waits twice as long
    CHECK(times_() == before + 2);
    before = times_();
    (void)fact_("auth-slow", "s", 1, 0, true);
    CHECK(times_() == before);
}

int main(void)
{
    char made[] = "/tmp/xc-shared-XXXXXX";
    if (::mkdtemp(made) == nullptr) return 1;
    folder_ = made;
    (void)::setenv("XDG_CACHE_HOME", made, 1);
    two_processes_();
    dead_asker_();
    changes_();
    failing_helper_();
    std::error_code error;
    std::filesystem::remove_all(folder_, error);
    if (failures == 0) std::cout << "shared_cache: ok" << std::endl;
    return failures == 0 ? 0 : 1;
}
