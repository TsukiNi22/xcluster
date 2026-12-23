/**************************************************************\
Edition:
##  @date 04/12/2026 by @author Tsukini

File Name:
##  @file Apk.cpp

File Description:
##  The Android app of this computer: its folder (the main data,
##  served by every core), its sources, what its build needs, its
##  build (one at a time, logged) and its build in the background
##  when a core of a new version starts
\**************************************************************/

/* define */
#define _Exception
#define _Attribute

/* include */
#include <utils/utils.hpp>
#include "cluster/base/Tools.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/app/Apk.hpp"
#include <filesystem>
#include <functional>
#include <sys/file.h>
#include <unistd.h>
#include <cstdlib>
#include <fstream>
#include <fcntl.h>
#include <string>
#include <vector>

/* tools */
_cold static bool any_dir_(const std::filesystem::path& folder, const std::vector<std::string>& files)
{
    // a folder in it holding every file given (a platform of the SDK, a version of its build tools)
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        bool all = true;
        for (const std::string& file: files)
            all = all && std::filesystem::is_regular_file(it->path() / file, error);
        if (all) return true;
    }
    return false;
}

/* app */
_cold std::filesystem::path cluster::apk_dir(void)
{
    // the app of this computer: built in the data folder of the main xcluster, served by every core (an instance, the supervisor too)
    if (const char* main = std::getenv("XCLUSTER_MAIN_DATA"); main != nullptr && *main) return std::filesystem::path(main) / "app";
    if (std::getenv("XCLUSTER_INSTANCE") != nullptr) return cluster::data_dir().parent_path().parent_path() / "app"; // <data>/instances/<name>
    return cluster::data_dir() / "app";
}

_cold std::filesystem::path cluster::apk_sources(void)
{
    // the sources of the Android app: $XCLUSTER_ANDROID_DIR, else installed next to the binary (<prefix>/share/xcluster/android), else the
    // source tree of this build
    std::error_code error;
    if (const char* dir = std::getenv("XCLUSTER_ANDROID_DIR"); dir != nullptr && *dir != '\0') return dir;
    const std::filesystem::path installed = cluster::self_exe().parent_path().parent_path() / "share" / "xcluster" / "android";
    if (std::filesystem::is_regular_file(installed / "build.sh", error)) return installed;
    return std::filesystem::path(CLUSTER_SOURCE_DIR) / "android";
}

_cold std::string cluster::apk_version(void)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(cluster::apk_dir() / "xcluster.apk", error)) return "";
    std::ifstream file(cluster::apk_dir() / "version.txt");
    std::string built;
    std::getline(file, built);
    return cluster::trim(built);
}

_cold std::filesystem::path cluster::android_home(void)
{
    const char* home = std::getenv("ANDROID_HOME");
    const char* root = std::getenv("ANDROID_SDK_ROOT");
    if (home != nullptr && *home) return home;
    if (root != nullptr && *root) return root;
    return cluster::expand_home("~/Android/Sdk");
}

_cold std::string cluster::android_sdk(void)
{
    // what android/build.sh needs: a platform and the build tools of the Android SDK, a JDK (javac, keytool), zip, ImageMagick or rsvg-convert
    // for its icon
    const std::filesystem::path sdk = cluster::android_home();
    std::vector<std::string> missing;
    if (!any_dir_(sdk / "platforms", {"android.jar"}) || !any_dir_(sdk / "build-tools", {"aapt2", "d8", "zipalign", "apksigner"}))
        missing.push_back("the Android SDK (a platform, its build tools: " + sdk.string() + ", or ANDROID_HOME)");
    if (!cluster::has_command("javac") || !cluster::has_command("keytool")) missing.push_back("a JDK >= 17 (javac, keytool)");
    if (!cluster::has_command("zip")) missing.push_back("zip");
    if (!cluster::has_command("magick") && !cluster::has_command("rsvg-convert")) missing.push_back("ImageMagick or rsvg-convert (its icon)");
    std::string out;
    for (const std::string& one: missing)
        out += (out.empty() ? "" : ", ") + one;
    return out;
}

_cold std::string cluster::android_adb(void)
{
    std::error_code error;
    if (cluster::has_command("adb")) return "adb";
    const std::filesystem::path adb = cluster::android_home() / "platform-tools" / "adb";
    return std::filesystem::is_regular_file(adb, error) ? adb.string() : "";
}

_cold int cluster::apk_build(const std::function<void(const std::string&)>& line, const bool wait)
{
    // android/build.sh with this binary (its icon) and this version, its lines logged (<app>/build.log); one build at a time (the cores of
    // the instances start together): wait for it, else 2 - or 0 when the one that ran built this version
    const std::filesystem::path out = cluster::apk_dir();
    const std::filesystem::path script = cluster::apk_sources() / "build.sh";
    std::error_code error;
    if (!std::filesystem::is_regular_file(script, error)) {
        if (line) line("the sources of the Android app are not found (" + script.string() + "): set XCLUSTER_ANDROID_DIR");
        return 1;
    }
    std::filesystem::create_directories(out, error);
    const int lock = ::open((out / ".build.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lock >= 0 && ::flock(lock, LOCK_EX | (wait ? 0 : LOCK_NB)) != 0) {
        ::close(lock);
        return 2;
    }
    if (!wait && cluster::apk_version() == CLUSTER_VERSION) { // built by the core that held the lock
        if (lock >= 0) ::close(lock);
        return 0;
    }
    std::ofstream log(out / "build.log", std::ios::trunc);
    const int code = cluster::run_logged({"bash", script.string(), CLUSTER_VERSION, cluster::self_exe().string(), out.string(), cluster::display_name()},
        [&line, &log](const std::string& said) {
            log << said << "\n" << std::flush;
            if (line) line(said);
        });
    if (lock >= 0) ::close(lock); // its lock released
    return code;
}

_cold void cluster::apk_auto(const bool enabled)
{
    // a core of a new version starting ([web] app): its app built in the background - the web access offers the phones the new one - when the
    // Android SDK and a JDK are found; never in a test (but the one of the app: XCLUSTER_APP_AUTO)
    if (!enabled || (std::getenv("XCLUSTER_TEST") != nullptr && std::getenv("XCLUSTER_APP_AUTO") == nullptr)) return;
    if (cluster::apk_version() == CLUSTER_VERSION || !cluster::android_sdk().empty()) return;
    cluster::guarded([]() {
        std::string last;
        const int code = cluster::apk_build([&last](const std::string& said) {
            cluster::debug("app", said);
            if (!cluster::trim(said).empty()) last = said;
        }, false);
        if (code != 2) cluster::debug("app", code == 0 ? std::string("the Android app " CLUSTER_VERSION " built") : "the Android app not built: " + last);
    }).detach();
}
