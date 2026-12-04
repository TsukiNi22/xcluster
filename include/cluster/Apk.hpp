/**************************************************************\
Edition:
##  @date 04/12/2026 by @author Tsukini

File Name:
##  @file Apk.hpp

File Description:
##  The Android app of this computer: built here with the Android
##  SDK (its own signing key) at each new version of xcluster, in
##  the data folder of the main xcluster (every core serves it on
##  /app.apk), installed on a phone plugged in (adb)
\**************************************************************/

#ifndef CLUSTER_APK_H
    #define CLUSTER_APK_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>      // _cold, _nodiscard
    #include <filesystem>           // std::filesystem::path
    #include <functional>           // std::function
    #include <string>               // std::string

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* FUNCTION */

_cold _nodiscard std::filesystem::path apk_dir(void);      // <main data>/app: xcluster.apk, version.txt (an instance, the supervisor: the main one)
_cold _nodiscard std::filesystem::path apk_sources(void);  // its sources: $XCLUSTER_ANDROID_DIR, else beside the binary (<prefix>/share), else this build's
_cold _nodiscard std::string apk_version(void);            // the version built here ("": none)
_cold _nodiscard std::filesystem::path android_home(void); // the Android SDK: ANDROID_HOME, ANDROID_SDK_ROOT, else ~/Android/Sdk
_cold _nodiscard std::string android_sdk(void);            // what the build misses (the Android SDK, a JDK, zip, ImageMagick), "": all found
_cold _nodiscard std::string android_adb(void);            // adb: on the PATH, else in the SDK ("": none)
_cold int apk_build(const std::function<void(const std::string&)>& line, const bool wait); // built (one at a time: wait, else 2 when one builds)
_cold void apk_auto(const bool enabled);                    // a core starting: built in the background when not of this version

} // namespace end
#endif /* CLUSTER_APK_H */
