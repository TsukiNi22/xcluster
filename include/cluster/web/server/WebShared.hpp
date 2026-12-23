/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file WebShared.hpp

File Description:
##  The web access: what its .cpp files share (private)
\**************************************************************/

#ifndef WEBSHARED_H
    #define WEBSHARED_H
    #define _Exception
    #define _Attribute
    #define _Encapsulation
    #define _SManip
    #include <utils/utils.hpp>                   // _cold, utils::exception::*, utils::encapsulation::*, utils::smanip::*
    #include "cluster/session/Attachments.hpp"   // cluster::json, cluster::attach_sniff, cluster::AttachScope, cluster::Attachment, ...
    #include "cluster/config/Settings.hpp"       // cluster::settings_set, cluster::Setting, cluster::settings_search, cluster::install_package
    #include "cluster/control/Control.hpp"       // cluster::Control
    #include "cluster/session/Display.hpp"       // cluster::turn_state, cluster::resume_line, cluster::display_pinned
    #include "cluster/manager/Manager.hpp"       // GLOBAL_ID, cluster::Manager, cluster::UpgradeOffer, TASKS_ID
    #include "cluster/app/Supervisor.hpp"        // cluster::supervisor_scan, cluster::supervisor_json, cluster::supervisor_act
    #include "cluster/session/Origin.hpp"        // cluster::OriginColors, cluster::origin_colors, cluster::prompt_origin
    #include "cluster/desktop/Icons.hpp"         // cluster::Face, cluster::Notification, cluster::AppFace, cluster::face_svg
    #include "cluster/ui/Actions.hpp"            // cluster::SessionNames, cluster::session_names_text, cluster::sent_shown, cluster::SentPart, ...
    #include "cluster/base/Tools.hpp"            // cluster::lower, cluster::capture, cluster::trim, cluster::config_dir, ...
    #include "cluster/base/Paths.hpp"            // cluster::path_refs_json
    #include "cluster/Templates.hpp"             // Templates
    #include "cluster/base/Wire.hpp"             // Wire.hpp
    #include "cluster/ui/Simple.hpp"             // cluster::simple_words, cluster::simple_json
    #include "cluster/app/Name.hpp"              // cluster::display_name, cluster::display_named
    #include "cluster/app/Docs.hpp"              // CLUSTER_DOCS_URL, cluster::url_encode, cluster::docs_url, cluster::docs_origin, ...
    #include "cluster/app/Demo.hpp"              // cluster::demo_enabled, cluster::demo_web_allows
    #include "cluster/app/Apk.hpp"               // cluster::apk_dir
    #include "cluster/web/Web.hpp"               // cluster::Web, cluster::WebDevice, cluster::WebStatus, cluster::Access, ...
    #ifdef CLUSTER_TLS
        #include <openssl/x509.h>                // x509
        #include <openssl/ssl.h>                 // ssl
        #include <openssl/pem.h>                 // pem
        #include <openssl/err.h>                 // err
        #include <openssl/evp.h>                 // evp
    #endif
    #include <netinet/tcp.h>                     // tcp
    #include <netinet/in.h>                      // sockaddr_in, htons
    #include <sys/socket.h>                      // send, socket, listen, accept, ...
    #include <sys/epoll.h>                       // epoll
    #include <arpa/inet.h>                       // inet_pton, inet_ntop
    #include <sys/stat.h>                        // chmod
    #include <functional>                        // std::function, std::hash
    #include <algorithm>                         // std::find, std::any_of, std::max, std::clamp, ...
    #include <ifaddrs.h>                         // ifaddrs, getifaddrs
    #include <unistd.h>                          // access, close, read, write, ...
    #include <net/if.h>                          // if
    #include <iterator>                          // std::istreambuf_iterator, std::next
    #include <fcntl.h>                           // open, fcntl, O_NONBLOCK
    #include <cstring>                           // std::strerror
    #include <sstream>                           // std::istringstream
    #include <fstream>                           // std::ifstream, std::ofstream
    #include <cctype>                            // isalnum, isdigit
    #include <poll.h>                            // poll, POLLIN, pollfd
    #include <atomic>                            // std::atomic
    #include <random>                            // std::random_device, std::uniform_int_distribution
    #include <chrono>                            // std::chrono
    #include <array>                             // std::array
    #include <mutex>                             // std::mutex, std::lock_guard, std::unique_lock
    #include <set>                               // std::set
    #include <map>                               // std::map

namespace cluster::web_detail { // namespace start

/* tools */
// One connection: plain, or TLS (https: the microphone of the browsers needs it)
struct Conn {
    int fd = -1;
    #ifdef CLUSTER_TLS
        SSL* ssl = nullptr;
    #endif
};

struct Request {
    std::string method;
    std::string path;
    std::map<std::string, std::string> query;
    std::map<std::string, std::string> headers;     // names in lower case
    std::string body;
};

_cold std::int64_t now_ms_(void);

_cold std::string random_hex_(const std::size_t bytes);

_cold bool same_secret_(const std::string& a, const std::string& b);

// the connections of each address at once (8 at most: one attacker never takes every thread)
inline std::mutex per_ip_mutex_;

inline std::map<std::string, int> per_ip_;

_cold bool ip_take_(const std::string& peer);

_cold void ip_give_(const std::string& peer);

_cold std::string safe_filename_(const std::string& name);

_cold std::string url_decode_(const std::string& text);

_cold ssize_t conn_read_(Conn& conn, char* data, const std::size_t size);

_cold bool send_all_(Conn& conn, const std::string& data);

inline std::atomic<std::size_t> attach_cap_{0}; // the largest upload (settings: Attachments), set at each request

_cold bool read_request_(Conn& conn, Request& request, const std::function<bool(const Request&)>& device, bool* stranger = nullptr);

/* the WebSocket of the terminal page: its socket non-blocking, read and written by one thread (a TLS connection
   never by two) */
_cold ssize_t conn_read_now_(Conn& conn, char* data, const std::size_t size);

_cold bool conn_pending_(Conn& conn);

_cold bool conn_write_now_(Conn& conn, const std::string& data);

_cold bool ws_send_(Conn& conn, const int opcode, const std::string& payload);

inline std::atomic<bool> hsts_on_{false}; // https on: the browsers keep https for a year (Strict-Transport-Security)

_cold void respond_(Conn& conn, const int code, const std::string& type, const std::string& body, const std::string& extra = "");

_cold void respond_file_(Conn& conn, const std::filesystem::path& path, const std::string& type, const std::string& extra);

_cold void json_(Conn& conn, const int code, const cluster::Json& body, const std::string& extra = "");

_cold bool private_(const std::uint32_t ip);

_cold bool same_lan_(const std::string& peer);

_cold bool tailnet_(const std::string& peer);

_cold std::string lan_address_(void);

_cold std::vector<std::string> lan_addresses_(void);

_cold bool host_clean_(const std::string& host);

_cold bool host_ok_(const std::string& host);

_cold std::string cookie_(const Request& request, const std::string& name);

_cold int tty_size_(const cluster::Json& json, const char* key, const int fallback);

_cold std::string kind_name_(const cluster::EntryKind kind);

_cold cluster::Json light_display_(const cluster::Json& display);

_cold cluster::Json sent_json_(const cluster::Config& config, const cluster::Entry& e, const std::size_t index);

_cold cluster::Json path_refs_(const cluster::Snapshot& snap, const std::size_t start);

_cold cluster::SessionNames session_names_(cluster::Manager& manager);

_cold cluster::Json session_json_(cluster::Manager& manager, const std::string& id, const std::size_t count = 150);

_cold std::string device_name_(const std::string& agent);

} // namespace end
#endif /* WEBSHARED_H */
