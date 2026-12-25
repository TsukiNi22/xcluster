/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Requests.cpp

File Description:
##  The web access: the HTTP requests answered
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/Attachments.hpp"
#include "cluster/session/Embedded.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/session/Origin.hpp"
#include "cluster/desktop/Icons.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/Templates.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/ui/Simple.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/app/Apk.hpp"
#include "cluster/web/Web.hpp"
#ifdef CLUSTER_TLS
    #include <openssl/x509.h>
    #include <openssl/ssl.h>
    #include <openssl/pem.h>
    #include <openssl/err.h>
    #include <openssl/evp.h>
#endif
#include "cluster/web/server/WebShared.hpp"
#include <netinet/tcp.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <ifaddrs.h>
#include <unistd.h>
#include <net/if.h>
#include <iterator>
#include <fcntl.h>
#include <cstring>
#include <sstream>
#include <fstream>
#include <cctype>
#include <poll.h>
#include <atomic>
#include <random>
#include <chrono>
#include <array>
#include <mutex>
#include <set>
#include <map>

_cold static std::string named_(std::string page)
{
    // the name of xcluster on this computer in a page (letters, digits, - _ . only: nothing to escape)
    static const std::string token = "@@XC_NAME@@";
    const std::string name = cluster::display_name();
    for (std::size_t at = page.find(token); at != std::string::npos; at = page.find(token, at + name.size()))
        page.replace(at, token.size(), name);
    return page;
}

namespace cluster::web_detail { // namespace start

_cold bool same_secret_(const std::string& a, const std::string& b)
{
    // compared whole whatever matches: its time tells nothing (the code, the secret of a trusted device)
    volatile unsigned char diff = static_cast<unsigned char>(a.size() ^ b.size());
    for (std::size_t i = 0; i < std::max(a.size(), b.size()); ++i)
        diff = static_cast<unsigned char>(diff | ((i < a.size() ? static_cast<unsigned char>(a[i]) : 0) ^ (i < b.size() ? static_cast<unsigned char>(b[i]) : 0)));
    return diff == 0;
}

} // namespace end

// the documentation: online (CLUSTER_DOCS_URL, the gh-pages of xcluster), /docs/<page> sent there; its map (docs-map.json: the ? of each screen)
// and its search (the index of the site, kept a day) answered here; public like /ca.crt, nothing secret in it
_cold static void docs_(cluster::web_detail::Conn& conn, const cluster::web_detail::Request& request)
{
    const std::string path = request.path.size() > 6 ? request.path.substr(6) : std::string();
    if (path == "docs-map.json") {
        cluster::web_detail::respond_(conn, 200, "application/json; charset=utf-8", cluster::docs_map());
        return;
    }
    if (path == "search") { // /docs/search?q=text&lang=fr: the ranking of libutils (c2dmp-hsm), the same engine as the search of the settings
        const std::string query = request.query.contains("q") ? request.query.at("q") : "";
        const std::string lang = request.query.contains("lang") && request.query.at("lang") == "fr" ? "fr" : "en";
        cluster::web_detail::json_(conn, 200, cluster::docs_search(cluster::trim(query).substr(0, 200), lang, 8));
        return;
    }
    // a page name of the site only (letters, digits, - _ . /, never ..): anything else goes to the home page, nothing added to the header
    const bool plain = path.find("..") == std::string::npos
        && std::all_of(path.begin(), path.end(), [](const unsigned char c) {return std::isalnum(c) || c == '.' || c == '-' || c == '_' || c == '/';});
    std::string query;
    for (const auto &[key, value]: request.query)
        if (key == "embed" || key == "lang" || key == "theme" || key == "q")
            query += (query.empty() ? "?" : "&") + key + "=" + cluster::url_encode(value);
    cluster::web_detail::respond_(conn, 302, "text/plain", "the documentation is online\n", "Location: " + cluster::docs_url(plain ? path : std::string()) + query + "\r\n");
}

namespace cluster::web_detail { // namespace start

_cold bool private_(const std::uint32_t ip)
{
    // host order: 10/8, 172.16/12, 192.168/16, 169.254/16 (link-local), 127/8 (this computer): never a public address
    return (ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE || (ip >> 24) == 127;
}

_cold std::string cookie_(const Request& request, const std::string& name)
{
    if (!request.headers.contains("cookie")) return "";
    for (const std::string& part: cluster::split(request.headers.at("cookie"), ';')) {
        const std::string pair = cluster::trim(part);
        if (pair.starts_with(name + "=")) return pair.substr(name.size() + 1);
    }
    return "";
}

} // namespace end

_cold static bool raw_body_(const std::string& path)
{
    // the routes of a POST whose body is not JSON: a recording, the keys of the terminal, a file
    return path == "/api/listen" || path == "/api/tty/write" || path == "/api/attach";
}

_cold static bool json_type_(const cluster::web_detail::Request& request)
{
    // what no plain form can send (urlencoded, multipart, text/plain), whatever document it sits in: its fields made into JSON never run a command as this device
    const std::string type = request.headers.contains("content-type") ? request.headers.at("content-type") : "";
    return cluster::lower(cluster::trim(type.substr(0, type.find(';')))) == "application/json";
}

/* requests */
_cold static cluster::CompletionKind completion_kind_(const std::string& name)
{
    static const std::map<std::string, cluster::CompletionKind> kinds = {{"file", cluster::CompletionKind::File},
        {"folder", cluster::CompletionKind::Folder}, {"command", cluster::CompletionKind::Command}, {"skill", cluster::CompletionKind::Skill}, {"mode", cluster::CompletionKind::Mode},
        {"model", cluster::CompletionKind::Model}, {"effort", cluster::CompletionKind::Effort}, {"trash", cluster::CompletionKind::Trash},
        {"shell", cluster::CompletionKind::Shell}, {"ex", cluster::CompletionKind::Ex}, {"setting", cluster::CompletionKind::Setting}, {"session", cluster::CompletionKind::Session},
        {"tag", cluster::CompletionKind::Tag}, {"category", cluster::CompletionKind::Category}};
    return kinds.contains(name) ? kinds.at(name) : cluster::CompletionKind::None;
}

_cold void cluster::Web::client_(const int fd, const std::string& peer, const bool tty)
{
    // One request per connection; this LAN only, https when on (a plain request: sent to https)
    cluster::web_detail::Conn conn{fd};
    const timeval receive{10, 0};
    const timeval send{30, 0};
    const int nodelay = 1;
    (void)::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &receive, sizeof(receive));
    (void)::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &send, sizeof(send));
    (void)::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay)); // a key, a frame: sent at once (no Nagle wait)
    bool plain = true;
    bool ready = true;
    #ifdef CLUSTER_TLS
        if (this->_tls != nullptr && this->allowed_(peer)) {
            char first = 0;
            if (::recv(fd, &first, 1, MSG_PEEK) == 1 && first == 0x16) { // a TLS handshake
                conn.ssl = ::SSL_new(static_cast<SSL_CTX*>(this->_tls));
                ::SSL_set_fd(conn.ssl, fd);
                ready = ::SSL_accept(conn.ssl) == 1;
                plain = false;
            }
        }
    #endif
    try {
        if (!this->allowed_(peer)) cluster::web_detail::respond_(conn, 403, "text/plain", "xcluster: this network only\n");
        else if (ready) this->request_(&conn, peer, this->_tls != nullptr && plain, tty);
    } catch (const std::exception& e) {
        cluster::web_detail::json_(conn, 500, {{"error", e.what()}});
    }
    #ifdef CLUSTER_TLS
        if (conn.ssl != nullptr) {
            (void)::SSL_shutdown(conn.ssl);
            ::SSL_free(conn.ssl);
        }
    #endif
    ::close(fd);
    cluster::web_detail::ip_give_(peer);
    --this->_busy;
}

_cold void cluster::Web::attach_(void* connection, const void* parsed, const cluster::Json& body, const std::string& peer)
{
    // the files of a prompt: uploaded (the body is the file), linked (a page on this computer), listed, removed, served back (only the
    // ones of the session asked, never a path of another session)
    cluster::web_detail::Conn& conn = *static_cast<cluster::web_detail::Conn*>(connection);
    const cluster::web_detail::Request& request = *static_cast<const cluster::web_detail::Request*>(parsed);
    const cluster::Config& config = this->_manager.config();
    const std::function<std::string(const char*)> query = [&request](const char* key) {return request.query.contains(key) ? request.query.at(key) : std::string();};
    const std::function<std::string(const char*)> text = [&body](const char* key) {return body.is_object() && body.contains(key) && body[key].is_string() ? body[key].get<std::string>() : std::string();};
    const bool post = request.method == "POST";
    // told by the connection, never by the text of a prompt: the app names itself in its user agent
    const std::string from = request.headers.contains("user-agent") && request.headers.at("user-agent").find("xcluster-app/") != std::string::npos ? "phone app" : "web";
    try {
        const std::string wanted = post && request.path != "/api/attach" ? text("session") : query("session");
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(wanted.empty() ? GLOBAL_ID : wanted);
        if (!snap) {
            cluster::web_detail::json_(conn, 404, {{"ok", false}, {"error", "no such session"}});
            return;
        }
        const std::string session = snap->spec.id;
        if (post && request.path == "/api/attach") {
            cluster::web_detail::json_(conn, 200, {{"ok", true}, {"attachment", cluster::attach_store(config, session, query("name"), request.body, from).json()}});
        } else if (post && request.path == "/api/attach/link") {
            // a path of THIS computer: only from a page opened on it (the browsers never give the path of a file, it is typed or dropped as text)
            if (!(peer.starts_with("127.") || peer == "::1")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a file is linked from this computer only: upload it");
            cluster::web_detail::json_(conn, 200, {{"ok", true}, {"attachment", cluster::attach_link(config, session, text("path"), cluster::AttachScope::User, "", from).json()}});
        } else if (post && request.path == "/api/attach/remove") {
            cluster::web_detail::json_(conn, 200, {{"ok", cluster::attach_remove(config, session, text("id"))}});
        } else if (request.method == "GET" && request.path == "/api/attach/list") {
            cluster::Json list = cluster::Json::array();
            for (const cluster::Attachment& item: cluster::attach_list(config, session)) list.push_back(item.json());
            cluster::web_detail::json_(conn, 200, {{"ok", true}, {"attachments", list}});
        } else if (request.method == "GET" && request.path == "/api/attach/file") {
            const std::string path = cluster::attach_resolve(config, session, query("path"));
            std::error_code error;
            if (path.empty() || std::filesystem::file_size(path, error) > 512ULL * 1024 * 1024) {
                cluster::web_detail::json_(conn, 404, {{"error", "no such attachment"}});
                return;
            }
            std::ifstream in(path, std::ios::binary);
            std::string head(4096, '\0');
            in.read(head.data(), static_cast<std::streamsize>(head.size()));
            head.resize(static_cast<std::size_t>(in.gcount()));
            std::string mime = cluster::attach_sniff(head);
            const bool image = mime == "image/png" || mime == "image/jpeg" || mime == "image/gif" || mime == "image/webp";
            if (!image) mime = "application/octet-stream"; // text, svg, html...: downloaded, never rendered by the page
            cluster::web_detail::respond_file_(conn, path, mime, std::string("Content-Disposition: ") + (image ? "inline" : "attachment") + "; filename=\"" + cluster::web_detail::safe_filename_(std::filesystem::path(path).filename().string())
                + "\"\r\nContent-Security-Policy: sandbox; default-src 'none'\r\n");
        } else {
            cluster::web_detail::json_(conn, 404, {{"error", "unknown"}});
        }
    } catch (const std::exception& error) {
        cluster::web_detail::json_(conn, 200, {{"ok", false}, {"error", error.what()}});
    }
}

_cold void cluster::Web::request_(void* connection, const std::string& peer, const bool toHttps, const bool tty)
{
    // The right host, no other site; the page, the code; the browser connected for the API
    static const std::set<std::string> allowed = {"list", "read", "status", "send", "allow", "interrupt", "kill_session", "unqueue", "rewind", "spawn", "close", "rename", "describe", "resume", "apply", "mode",
        "model", "autonome", "helper", "improve", "translate", "notices", "usage", "task_add", "task_list", "trash", "restore", "external", "import", "fork", "transcript", "older", "keep_warm", "supervisor", "supervisor_act", "ask", "display_act", "display_get", "pin", "unpin", "ui_pin_fold", "settings_get", "simple_words", "settings_suggest", "ask_preview", "settings_search", "settings_set", "ui_state", "delete",
        "projects", "agents", "agent_stop", "work","send_next", "install_package", "failure", "services", "service_act", "profiles", "profile", "showcase", "task_act", "orch_state", "job_status", "job_kill", "job_stop", "job_resume", "job_prio", "schedule_act", "schedule_add", "schedule_list", "todos", "task_cancel", "schedule_cancel", "schedule_edit",
        "plugins", "plugins_set", "plugins_refresh", "popup", "restart_behind"};
    cluster::web_detail::Conn& conn = *static_cast<cluster::web_detail::Conn*>(connection);
    cluster::web_detail::Request request;
    bool stranger = false;
    cluster::web_detail::attach_cap_ = static_cast<std::size_t>(std::max(1, this->_manager.config().attach.maxMb)) * 1048576U; // before its request is read (the first one after a start may be an upload)
    const std::function<bool(const cluster::web_detail::Request&)> known = [this, &peer](const cluster::web_detail::Request& asked) {
        std::lock_guard<std::mutex> lock(this->_mutex);
        const auto it = this->_access.find(cluster::web_detail::cookie_(asked, "xc_dev"));
        return it != this->_access.end() && it->second.device.state == "connected" && !it->second.token.empty() && cluster::web_detail::same_secret_(cluster::web_detail::cookie_(asked, "xc_web"), it->second.token)
            && it->second.device.address == peer;
    };
    if (!cluster::web_detail::read_request_(conn, request, known, &stranger)) {
        if (stranger) cluster::web_detail::json_(conn, 401, {{"ok", false}, {"error", "not connected"}}); // told before its body: a page logged out goes back to its login
        return;
    }
    const std::string host = request.headers.contains("host") ? request.headers.at("host") : "";
    const std::string origin = request.headers.contains("origin") ? request.headers.at("origin") : "";
    const bool post = request.method == "POST";
    const std::string scheme = this->_tls == nullptr ? "http://" : "https://";
    const std::string secure = this->_tls != nullptr ? "; Secure" : "";

    const std::string named = cluster::lower(host.substr(0, host.rfind(':') == std::string::npos ? host.size() : host.rfind(':')));
    const bool remoteName = std::find(this->_remoteNames.begin(), this->_remoteNames.end(), named) != this->_remoteNames.end();
    if (!cluster::web_detail::host_clean_(host) || (!cluster::web_detail::host_ok_(host) && !remoteName)) {
        cluster::web_detail::respond_(conn, 403, "text/plain", "xcluster: open it by the address of this computer\n");
        return;
    }
    if (toHttps) {
        cluster::web_detail::respond_(conn, 301, "text/plain", "https\n", "Location: https://" + host + request.path + "\r\n");
        return;
    }
    if (post && !origin.empty() && origin != scheme + host) {
        cluster::web_detail::json_(conn, 403, {{"error", "another site"}});
        return;
    }
    if (post && request.path.starts_with("/api/") && !raw_body_(request.path) && !json_type_(request)) {
        cluster::web_detail::json_(conn, 415, {{"error", "application/json only"}});
        return;
    }
    if (tty && request.method == "GET" && (request.path == "/" || request.path == "/index.html")) {
        // the terminal page (the browser only: the app has its page); its script by a nonce too
        const std::string agent = request.headers.contains("user-agent") ? request.headers.at("user-agent") : "";
        if (agent.find("xcluster-app/") != std::string::npos) {
            cluster::web_detail::respond_(conn, 403, "text/plain", "xcluster: the terminal page is for a browser, not the app (its page: port " + std::to_string(this->_port) + ")\n");
            return;
        }
        const std::string nonce = cluster::web_detail::random_hex_(16);
        std::string page = named_(std::string(cluster::templates::TTY_PAGE));
        if (const std::size_t at = page.find("<script>"); at != std::string::npos) page.replace(at, 8, "<script nonce=\"" + nonce + "\">");
        if (const std::size_t at = page.find("__PAGE_PORT__"); at != std::string::npos) page.replace(at, 13, std::to_string(this->_port));
        // its WebSocket: this host only (wss / ws of the address it was opened by)
        const std::string socket = (this->_tls != nullptr ? "wss://" : "ws://") + host;
        cluster::web_detail::respond_(conn, 200, "text/html; charset=utf-8", page, "Content-Security-Policy: default-src 'self'; style-src 'unsafe-inline'; script-src 'nonce-" + nonce
            + "'; img-src 'self' data:; connect-src 'self' " + socket + "; object-src 'none'; base-uri 'none'; form-action 'self'\r\n");
        return;
    }
    if (request.method == "GET" && (request.path == "/" || request.path == "/index.html")) {
        // its script allowed by a nonce of this response alone: a script injected in the page (an escaping bug) never runs
        const std::string nonce = cluster::web_detail::random_hex_(16);
        std::string page = named_(std::string(cluster::templates::WEB_PAGE));
        if (const std::size_t at = page.find("<script>"); at != std::string::npos) page.replace(at, 8, "<script nonce=\"" + nonce + "\">");
        cluster::web_detail::respond_(conn, 200, "text/html; charset=utf-8", page,
            "Content-Security-Policy: default-src 'self'; style-src 'unsafe-inline'; script-src 'nonce-" + nonce + "'; img-src 'self' data: blob:; "
            "media-src 'self' data: blob:; worker-src 'self'; frame-src 'self' " + cluster::docs_origin() + "; object-src 'none'; base-uri 'none'; form-action 'self'\r\n"
            "Permissions-Policy: microphone=(self)\r\n");
        return;
    }
    if (request.path == "/api/login") {
        this->login_(connection, &request, peer, secure);
        return;
    }
    if (request.method == "GET" && request.path == "/sw.js") {
        // the service worker of the page: its notifications (Chrome on Android needs one), a click on one opens its session
        static const std::string worker = R"JS(self.addEventListener("install", () => self.skipWaiting());
self.addEventListener("activate", (e) => e.waitUntil(self.clients.claim()));
self.addEventListener("notificationclick", (e) => {
    e.notification.close();
    const session = (e.notification.data || {}).session || "";
    e.waitUntil(self.clients.matchAll({type: "window", includeUncontrolled: true}).then((all) => {
        for (const client of all) { client.postMessage({open: session}); return client.focus(); }
        return self.clients.openWindow("/#" + encodeURIComponent(session));
    }));
});
)JS";
        cluster::web_detail::respond_(conn, 200, "application/javascript; charset=utf-8", worker, "Service-Worker-Allowed: /\r\n");
        return;
    }
    if (request.method == "GET" && request.path == "/ca.crt") {
        // the authority of this computer: installed once on a device, the browser trusts its pages (no warning)
        std::ifstream in(cluster::config_dir() / "web" / "ca.pem");
        const std::string pem((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (pem.empty()) cluster::web_detail::respond_(conn, 404, "text/plain", "no authority (plain http)\n");
        else cluster::web_detail::respond_(conn, 200, "application/x-x509-ca-cert", pem, "Content-Disposition: attachment; filename=\"xcluster-ca.crt\"\r\n");
        return;
    }
    // the app of this computer: built in the data folder of the main xcluster, served by every core (an instance, the supervisor too)
    const std::filesystem::path app = cluster::apk_dir();
    if (request.method == "GET" && request.path == "/api/version") {
        // the app: a newer one served here (app_version), the oldest one still supported (app_min: its protocol)
        std::ifstream in(app / "version.txt");
        std::string built;
        std::getline(in, built);
        cluster::web_detail::json_(conn, 200, {{"version", CLUSTER_VERSION}, {"app_min", 1}, {"app_version", cluster::trim(built)}, {"app", std::filesystem::exists(app / "xcluster.apk")}});
        return;
    }
    if (request.method == "GET" && request.path == "/app.apk") { // the Android app built on this computer by xcluster app build (no secret in it)
        std::error_code missing;
        if (!std::filesystem::is_regular_file(app / "xcluster.apk", missing))
            cluster::web_detail::respond_(conn, 404, "text/plain", cluster::display_named("no Android app built on this computer yet: xcluster app (what it needs), xcluster app build\n"));
        else cluster::web_detail::respond_file_(conn, app / "xcluster.apk", "application/vnd.android.package-archive", "Content-Disposition: attachment; filename=\"xcluster.apk\"\r\n");
        return;
    }
    if (request.method == "GET" && (request.path == "/docs" || request.path.starts_with("/docs/"))) { // the documentation: no login (nothing secret in it)
        docs_(conn, request);
        return;
    }
    if (!request.path.starts_with("/api/")) {
        cluster::web_detail::respond_(conn, 404, "text/plain", "not found\n");
        return;
    }
    bool connected = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->expire_();
        // its device, its cookie of this connection, from its address
        auto it = this->_access.find(cluster::web_detail::cookie_(request, "xc_dev"));
        connected = it != this->_access.end() && it->second.device.state == "connected" && !it->second.token.empty() && cluster::web_detail::same_secret_(cluster::web_detail::cookie_(request, "xc_web"), it->second.token)
            && it->second.device.address == peer;
        if (connected) it->second.device.seen = cluster::web_detail::now_ms_();
        if (connected && post && request.path == "/api/logout") {
            this->_manager.notice(GLOBAL_ID, "web: " + it->second.device.name + " (" + peer + ") left");
            this->_access.erase(it);
        }
    }
    if (!connected) {
        cluster::web_detail::json_(conn, 401, {{"error", "not connected"}});
        return;
    }
    const cluster::Json body = post && !raw_body_(request.path) ? cluster::json_parse(request.body.empty() ? "{}" : request.body, nullptr, false) : cluster::Json::object();
    const std::function<std::string(const char*)> field = [&body](const char* key) {
        return body.is_object() && body.contains(key) && body[key].is_string() ? body[key].get<std::string>() : std::string();
    };

    if (request.path.starts_with("/api/tty/")) {
        // the terminal of this device (the terminal port only, the browser only)
        const std::string agent = request.headers.contains("user-agent") ? request.headers.at("user-agent") : "";
        if (!tty || agent.find("xcluster-app/") != std::string::npos) {
            cluster::web_detail::json_(conn, 404, {{"error", "the terminal page lives on its own port, for a browser"}});
            return;
        }
        const std::string device = cluster::web_detail::cookie_(request, "xc_dev");
        if (request.method == "GET" && request.path == "/api/tty/ws") {
            this->ws_(connection, &request, device, peer);
        } else if (post && request.path == "/api/tty/open") {
            cluster::web_detail::json_(conn, 200, this->_ttys.open(device, cluster::web_detail::tty_size_(body, "cols", 120), cluster::web_detail::tty_size_(body, "rows", 36)));
        } else if (request.method == "GET" && request.path == "/api/tty/read") {
            std::uint64_t from = 0;
            try {
                from = request.query.contains("from") ? std::stoull(request.query.at("from")) : 0;
            } catch (const std::exception&) {}
            cluster::web_detail::json_(conn, 200, this->_ttys.read(device, from, 15000));
        } else if (post && request.path == "/api/tty/write") {
            this->_ttys.write(device, request.body);
            cluster::web_detail::json_(conn, 200, {{"ok", true}});
        } else if (post && request.path == "/api/tty/resize") {
            this->_ttys.resize(device, cluster::web_detail::tty_size_(body, "cols", 120), cluster::web_detail::tty_size_(body, "rows", 36));
            cluster::web_detail::json_(conn, 200, {{"ok", true}});
        } else if (post && request.path == "/api/tty/close") {
            this->_ttys.close(device);
            cluster::web_detail::json_(conn, 200, {{"ok", true}});
        } else {
            cluster::web_detail::json_(conn, 404, {{"error", "unknown"}});
        }
    } else if (request.path == "/api/logout") {
        cluster::web_detail::json_(conn, 200, {{"ok", true}}, "Set-Cookie: xc_web=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict" + secure + "\r\n");
    } else if (post && request.path == "/api/ping") {
        // its round trip before this one, measured by the page (the ping of the devices)
        if (body.is_object() && body.contains("rtt") && body["rtt"].is_number()) // clamped first: a number no int holds (1e300) is not cast, ping refuses what is out of its range
            this->ping(cluster::web_detail::cookie_(request, "xc_dev"), static_cast<int>(std::clamp(body["rtt"].get<double>(), -1.0, 200000.0)));
        cluster::web_detail::json_(conn, 200, {{"ok", true}});
    } else if (post && request.path == "/api/app/crash") {
        // the last crash of the Android app, sent by its user: the stack, the versions, the screen (no text of a conversation);
        // kept beside the app, the newest 1 MB
        const std::filesystem::path kept = cluster::apk_dir() / "crashes.log";
        const std::string stack = field("stack").substr(0, 8000);
        if (stack.empty()) {
            cluster::web_detail::json_(conn, 400, {{"ok", false}, {"error", "no stack"}});
            return;
        }
        std::error_code error;
        std::filesystem::create_directories(kept.parent_path(), error);
        if (std::filesystem::file_size(kept, error) > (1u << 20) && !error) std::filesystem::rename(kept, kept.string() + ".old", error);
        std::ofstream out(kept, std::ios::app);
        const std::int64_t when = body.contains("time") && body["time"].is_number_integer() ? body["time"].get<std::int64_t>() : 0;
        out << "== xcluster app " << cluster::one_line(field("version"), 40) << ", Android " << cluster::one_line(field("android"), 40) << ", " << cluster::one_line(field("phone"), 80)
            << ", screen " << cluster::one_line(field("screen"), 40) << ", time " << when << '\n' << stack << '\n';
        out.close();
        if (!out) {
            cluster::web_detail::json_(conn, 500, {{"ok", false}, {"error", "not written"}});
            return;
        }
        this->_manager.notice(GLOBAL_ID, "android app: crash report of " + cluster::one_line(field("phone"), 80) + " (app " + cluster::one_line(field("version"), 40) + ") kept in " + kept.string(), true);
        cluster::web_detail::json_(conn, 200, {{"ok", true}});
    } else if (request.method == "GET" && request.path == "/api/notify") {
        // the notifications of the desktop for the Android app: the ones after `since` (a number told by the last answer), waits for one
        // 25 s at most; no number (the app just started): only the current one, nothing replayed
        std::int64_t since = -1;
        try {
            since = request.query.contains("since") ? std::stoll(request.query.at("since")) : -1;
        } catch (const std::exception&) {}
        const std::int64_t end = cluster::web_detail::now_ms_() + 25000;
        while (this->_running && since >= 0 && static_cast<std::int64_t>(this->_manager.pushSeq()) == since && cluster::web_detail::now_ms_() < end)
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        cluster::web_detail::json_(conn, 200, this->_manager.pushSince(since));
    } else if (request.method == "GET" && request.path == "/api/state") {
        // waits for a change (15 s at most): the page asks again at once, no polling
        std::uint64_t seen = 0;
        try {
            seen = request.query.contains("v") ? std::stoull(request.query.at("v")) : 0;
        } catch (const std::exception&) {}
        // the supervisor: what it shows is read from the other cores (no version of its own): asked again every 2 s
        const bool supervising = std::getenv("XCLUSTER_SUPERVISOR") != nullptr;
        const std::int64_t end = cluster::web_detail::now_ms_() + (supervising ? 2000 : 15000);
        // the version of the cluster and of the question being answered (both only grow)
        const std::function<std::uint64_t(void)> version = [this]() {
            (void)this->_manager.asking().check();
            return this->_manager.version() + this->_manager.asking().version();
        };
        while (this->_running && version() == seen && cluster::web_detail::now_ms_() < end)
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const std::string wanted = request.query.contains("session") && !request.query.at("session").empty() ? request.query.at("session") : GLOBAL_ID;
        std::size_t count = 150;
        try {
            if (request.query.contains("count")) count = std::clamp<std::size_t>(std::stoul(request.query.at("count")), 50, 20000);
        } catch (const std::exception&) {}
        // each session: its state, its last messages (the cards of the grid and the board), its turn
        cluster::Json sessions = cluster::Json::array();
        const std::vector<cluster::Snapshot> shown = this->_manager.shown();
        const std::vector<std::string> heads = this->_manager.shownHeads(shown);
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const cluster::Snapshot& snap = shown[i];
            cluster::Json item = this->_manager.toJson(snap, false);
            item["head"] = heads[i]; // the header bar over it in the list and the grid: its tree, the annexes ("": the group of the one before)
            item["origin"] = this->_manager.origin(snap.spec.id); // who is notified for it: this device or not
            cluster::Json recent = cluster::Json::array();
            for (auto it = snap.entries.rbegin(); it != snap.entries.rend() && recent.size() < 6; ++it) {
                if (it->kind != cluster::EntryKind::User && it->kind != cluster::EntryKind::Assistant && it->kind != cluster::EntryKind::Tool
                    && it->kind != cluster::EntryKind::Error) continue;
                recent.insert(recent.begin(), cluster::Json{{"kind", it->kind == cluster::EntryKind::User ? "user" : it->kind == cluster::EntryKind::Assistant ? "assistant"
                    : it->kind == cluster::EntryKind::Tool ? "tool" : "error"}, {"text", cluster::one_line(it->kind != cluster::EntryKind::User ? it->text // a prompt: as it was written
                    : cluster::sent_shown(it->text, it->tool, {}, this->_manager.config().pasteLines, this->_manager.config().pasteChars).text, 220)}, {"tool", it->tool}});
            }
            item["recent"] = recent;
            if (snap.state == cluster::State::Working) item["turn"] = cluster::turn_state(snap);
            sessions.push_back(item);
        }
        // the colors of the style of xcluster: the page takes them (the same look as the terminal and the window)
        const cluster::Config& config = this->_manager.config();
        const std::string styleName = this->_manager.ui("style", config.style);
        const cluster::Style& st = config.styles.contains(styleName) ? config.styles.at(styleName) : config.currentStyle();
        const cluster::Json style = {{"name", st.name}, {"dark", st.dark}, {"bg", st.bg}, {"surface", st.surface}, {"text", st.text}, {"muted", st.muted},
            {"accent", st.accent}, {"border", st.border}, {"ok", st.ok}, {"warn", st.warn}, {"error", st.error}};
        const cluster::OriginColors colors = cluster::origin_colors(); // the colours of the prompts by origin (the page has the defaults of each theme)
        const cluster::Json promptColors = {{"on", colors.enabled}, {"user", colors.user}, {"mcp", colors.mcp}, {"task", colors.task}};
        const cluster::VoiceConf& voice = this->_manager.config().voice;
        const cluster::AppFace face = this->_manager.appFace(false);
        // the Tasks session of the list: what waits / runs, what is scheduled
        const std::vector<cluster::Task> tasks = this->_manager.tasks();
        const std::vector<cluster::Schedule> planned = this->_manager.schedules();
        const auto open = std::count_if(tasks.begin(), tasks.end(), [](const cluster::Task& t) {return t.status == "queued" || t.status == "running";});
        const auto waiting = std::count_if(planned.begin(), planned.end(), [](const cluster::Schedule& w) {return w.status == "waiting";});
        // the taxonomy of the labels (the graph nests the sessions by it) and the labels of the archived sessions (greyed in the graph)
        cluster::Json archived = cluster::Json::array();
        for (const cluster::SessionSpec& spec: this->_manager.trash())
            archived.push_back({{"id", spec.id}, {"name", spec.name}, {"category", spec.category}, {"tags", spec.tags}});
        cluster::web_detail::json_(conn, 200, {{"supervisor", supervising ? cluster::supervisor_json(cluster::supervisor_scan()) : cluster::Json()},
            {"version", version()}, {"remote", this->_remoteUrl}, {"stay_awake", this->_manager.stayAwake()}, {"burn", this->_manager.burn()}, {"autonome", this->_manager.autonome()}, {"translate", {{"state", this->_manager.translator().state()}, {"target", this->_manager.config().languageTarget}}}, {"ask", this->_manager.asking().json()}, {"sessions", sessions}, {"session", cluster::web_detail::session_json_(this->_manager, wanted, count)},
            {"group", this->_manager.ui("group_by_category", config.groupByCategory ? "true" : "false") == "true"},
            {"taxonomy", this->_manager.taxonomyJson()}, {"archived", archived},
            {"tasks_open", open}, {"schedules_waiting", waiting}, {"simple", cluster::simple_json(this->_manager)},
            {"progress", this->_manager.progressAll()}, {"now_ms", cluster::now_ms()}, {"failures", this->_manager.failures()},
            {"face", {{"name", cluster::face_name(face.face)}, {"text", cluster::face_text(face.face)}, {"badge", face.badge},
                {"svg", cluster::face_svg(face.face, face.badge, face.urgent)}}},
            {"attach", {{"enabled", config.attach.enabled}, {"root", cluster::attach_root(config).string()}, {"max_mb", config.attach.maxMb}, {"max_files", config.attach.maxFiles}, {"link", config.attach.link && (peer.starts_with("127.") || peer == "::1")}}},
            {"client", peer}, {"device", cluster::web_detail::cookie_(request, "xc_dev")}, {"tty_port", this->_ttyFd != -1 ? this->_ttyPort : 0}, {"style", style}, {"prompt_colors", promptColors}, {"version_app", CLUSTER_VERSION},
            {"update", [this]() { // a newer xcluster installed, an update waiting (chosen in a terminal or a window of the computer)
                const cluster::UpgradeOffer offer = this->_manager.upgradeOffer();
                return cluster::Json{{"version", offer.version}, {"started", offer.started}, {"upgrading", offer.upgrading}, {"target", offer.target}, {"waiting", offer.waiting},
                    {"jump", offer.jump}, {"notes", offer.notes}};
            }()}, {"voice", {{"available", this->_speech != nullptr}, {"confirm", voice.confirmSeconds},
                {"end_silence", voice.endSilence > 0.0 ? voice.endSilence : 1.0}, {"listen", voice.listenModel}, {"say", voice.sayEngine},
                {"silent", this->_voice == nullptr ? std::string() : this->_voice->silent()}}}});
    } else if (request.method == "GET" && request.path == "/api/file") {
        // a file of a file display of this session (never another path): sent to download
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(request.query.contains("session") ? request.query.at("session") : GLOBAL_ID);
        std::size_t index = 0;
        std::size_t which = 0;
        try {
            index = request.query.contains("index") ? std::stoul(request.query.at("index")) : 0;
            which = request.query.contains("i") ? std::stoul(request.query.at("i")) : 0;
        } catch (const std::exception&) {}
        cluster::Json file;
        if (snap && index < snap->entries.size() && snap->entries[index].kind == cluster::EntryKind::Display) {
            const cluster::Json d = cluster::json_parse(snap->entries[index].text, nullptr, false);
            if (d.is_object() && d.contains("files") && which < d["files"].size()) file = d["files"][which];
        }
        std::error_code error;
        std::filesystem::path path = file.is_object() ? file.value("path", std::string()) : std::string();
        const bool translation = request.query.contains("translated") && !path.empty() && this->_manager.config().languageWeb;
        if (translation) { // a report: its translation (made by the translated view, never another file)
            const std::optional<std::string> out = this->_manager.translator().report(path.string());
            path = out ? std::filesystem::path(*out) : std::filesystem::path();
            if (out) file["mime"] = "text/markdown";
        }
        if (path.empty() || (!translation && cluster::hidden_path(path.string())) || !std::filesystem::is_regular_file(path, error)) { // never a hidden file, however it got in the display
            cluster::web_detail::json_(conn, 404, {{"error", "no such file"}});
        } else if (std::filesystem::file_size(path, error) > 512ULL * 1024 * 1024) {
            cluster::web_detail::json_(conn, 413, {{"error", "bigger than 512 MB"}});
        } else {
            const std::string name = cluster::web_detail::safe_filename_(translation ? std::filesystem::path(file.value("path", std::string())).stem().string() + "." + this->_manager.config().languageTarget
                + ".md" : path.filename().string());
            // its type as the display says it (written by an agent: a type and nothing else in the header), sent to download, never run by the page
            const std::string mime = file.value("mime", std::string());
            const bool plain = !mime.empty() && mime.size() < 128 && std::all_of(mime.begin(), mime.end(), [](const unsigned char c) {return std::isalnum(c) != 0 || c == '/' || c == '.' || c == '+' || c == '-';});
            cluster::web_detail::respond_file_(conn, path, plain ? mime : std::string("application/octet-stream"), "Content-Disposition: attachment; filename=\"" + name + "\"\r\nContent-Security-Policy: sandbox; default-src 'none'\r\n");
        }
    } else if (request.method == "GET" && request.path == "/api/picture") {
        // a picture a tool of this session wanted (Read(/x.png), [Image: /x.png]) or one of its prompts: only a path its entry holds, only a picture, never a
        // hidden file other than those of xcluster (the pictures of its tool picture)
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(request.query.contains("session") ? request.query.at("session") : GLOBAL_ID);
        const std::string wanted = request.query.contains("path") ? request.query.at("path") : std::string();
        std::size_t index = 0;
        try {
            index = request.query.contains("index") ? std::stoul(request.query.at("index")) : 0;
        } catch (const std::exception&) {}
        // or a picture an answer of it names, or the question open names (ask=1): only a path its text resolves to
        const std::function<bool(const std::vector<std::string>&, const std::string&)> named = [&wanted](const std::vector<std::string>& texts, const std::string& cwd) {
            const cluster::Json refs = cluster::path_refs_json(texts, cwd);
            return std::any_of(refs.begin(), refs.end(), [&wanted](const cluster::Json& ref) {return ref.value("picture", false) && ref.value("path", std::string()) == wanted;});
        };
        bool asked = false;
        if (request.query.contains("ask") && !wanted.empty())
            if (const std::optional<cluster::Ask> ask = this->_manager.asking().current()) {
                const std::optional<cluster::Snapshot> asker = this->_manager.snapshot(ask->session);
                asked = named({ask->questions.dump(-1, ' ', false, cluster::JSON_LENIENT)}, asker ? asker->spec.cwd : std::string("~"));
            }
        const bool held = asked || (snap && index < snap->entries.size() && !wanted.empty() && snap->entries[index].kind == cluster::EntryKind::Assistant
            && named({snap->entries[index].text}, snap->spec.cwd)) || (snap && index < snap->entries.size() && !wanted.empty() && (((snap->entries[index].kind == cluster::EntryKind::Tool
            || snap->entries[index].kind == cluster::EntryKind::ToolResult) && snap->entries[index].text.find(wanted) != std::string::npos)
            || (snap->entries[index].kind == cluster::EntryKind::User && snap->entries[index].text.find("[Image: " + wanted + "]") != std::string::npos))); // a picture of a prompt
        std::error_code error;
        const std::filesystem::path path = held ? std::filesystem::weakly_canonical(cluster::expand_home(wanted), error) : std::filesystem::path();
        const std::string ours = std::filesystem::weakly_canonical(cluster::data_dir(), error).string() + "/";
        std::string mime;
        if (!path.empty() && std::filesystem::is_regular_file(path, error) && std::filesystem::file_size(path, error) <= 64ULL * 1024 * 1024
            && (!cluster::hidden_path(path.string()) || path.string().starts_with(ours))) {
            std::ifstream in(path, std::ios::binary);
            std::string head(4096, '\0');
            in.read(head.data(), static_cast<std::streamsize>(head.size()));
            head.resize(static_cast<std::size_t>(in.gcount()));
            mime = cluster::attach_sniff(head);
        }
        if (mime != "image/png" && mime != "image/jpeg" && mime != "image/gif" && mime != "image/webp") cluster::web_detail::json_(conn, 404, {{"error", "no such picture"}});
        else cluster::web_detail::respond_file_(conn, path, mime, "Content-Disposition: inline; filename=\"" + cluster::web_detail::safe_filename_(path.filename().string())
            + "\"\r\nContent-Security-Policy: sandbox; default-src 'none'\r\n");
    } else if (request.method == "GET" && request.path == "/api/display") {
        // a display whole (its picture): the page asks it once
        const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(request.query.contains("session") ? request.query.at("session") : GLOBAL_ID);
        std::size_t index = 0;
        try {
            index = request.query.contains("index") ? std::stoul(request.query.at("index")) : 0;
        } catch (const std::exception&) {}
        if (!snap || index >= snap->entries.size() || snap->entries[index].kind != cluster::EntryKind::Display) cluster::web_detail::json_(conn, 404, {{"error", "no display"}});
        else cluster::web_detail::respond_(conn, 200, "application/json; charset=utf-8", cluster::embedded_text(snap->entries[index].text), "Cache-Control: private, max-age=86400\r\n");
    } else if (post && request.path == "/api/cmd") {
        cluster::Json command = body.is_object() ? body : cluster::Json::object();
        command["origin"] = "web"; // a device of the page (never the global session nor an interface, whatever it says)
        command.erase("raw"); // the send of an interface of another process: its /commands already run, here they still go through the gates
        const std::string cmd = command.value("cmd", std::string());
        if (cmd == "spawn" && command.contains("cwd") && command["cwd"].is_string()) { // a relative folder: from the home folder
            const std::string cwd = cluster::trim(command["cwd"].get<std::string>());
            if (!cwd.starts_with("/") && !cwd.starts_with("~")) command["cwd"] = "~/" + cwd;
        }
        // a shell of this computer from the page, the settings, a file written: refused by Control::handle (cluster::prompt_refused, [web] shell, [web] settings)
        // of the palette, the page lists and runs the compaction sizes only (/autocompact)
        const bool sizes = (cmd == "actions" && command.value("filter", std::string()) == "pick:context_size:") || (cmd == "action" && command.value("id", std::string()).starts_with("context_size:"));
        const bool known = allowed.contains(cmd) || sizes;
        if (!known || (cluster::demo_enabled() && !cluster::demo_web_allows(cmd))) {
            cluster::web_detail::json_(conn, 400, {{"ok", false}, {"error", cluster::demo_enabled() && known ? "the demo is read only from the web: '" + cmd + "' is not available"
                : "command not allowed from the web: '" + cmd + "'"}});
        } else {
            const cluster::Json answer = cluster::Control::handle(this->_manager, command);
            // a prompt of this device: it is the one notified for this session (not the desktop here)
            if ((cmd == "send" || cmd == "allow" || cmd == "ask") && answer.value("ok", false) && command.contains("session") && command["session"].is_string()
                && command["session"].get<std::string>() != TASKS_ID) // the Tasks session: not a session to notify
                this->_manager.setOrigin(command["session"].get<std::string>(), "web:" + cluster::web_detail::cookie_(request, "xc_dev"));
            cluster::web_detail::json_(conn, 200, answer);
        }
    } else if (post && request.path == "/api/complete") {
        // the completion of the prompt (@file, /command, /cd, /mode, /model...) and of the folder of a new session
        const std::string session = field("session");
        if (field("kind") == "known") { // every name a /word may be, "#" + every label (the colours of the prompt)
            cluster::Json commands = cluster::Json::array(); // those read only at the start: the mode of the prompt
            for (const cluster::PromptCommand& c: cluster::prompt_commands(this->_manager, session).start)
                commands.push_back({{"name", c.name}, {"id", c.id}, {"cost", c.cost}, {"hint", c.hint}});
            cluster::web_detail::json_(conn, 200, {{"names", cluster::slash_known(this->_manager, session)}, {"commands", commands}});
            return;
        }
        if (field("kind") == "chat") { // the first /word of the chat of a question: its own commands (/clear, /model, /help)
            cluster::Json items = cluster::Json::array();
            for (const auto &[name, what]: cluster::CHAT_COMMANDS)
                if (name.starts_with(field("query"))) items.push_back({{"value", name}, {"label", name}, {"description", what}, {"directory", false}, {"source", "this chat"}, {"cost", ""}});
            cluster::web_detail::json_(conn, 200, {{"items", items}});
            return;
        }
        const cluster::CompletionProvider provider = cluster::completion_provider(this->_manager, [session]() {return session;});
        const bool told = field("kind") == "tell"; // the first /word of the line told to the session asking: its /clear (the view only), then the skills
        const cluster::CompletionKind kind = told ? cluster::CompletionKind::Skill : completion_kind_(field("kind"));
        cluster::Json items = cluster::Json::array();
        if (told && cluster::TELL_CLEAR.first.starts_with(field("query")))
            items.push_back({{"value", cluster::TELL_CLEAR.first}, {"label", cluster::TELL_CLEAR.first}, {"description", cluster::TELL_CLEAR.second}, {"directory", false},
                {"source", "this view"}, {"cost", ""}});
        if (kind != cluster::CompletionKind::None)
            for (const cluster::Candidate& c: provider(kind, field("query")))
                items.push_back({{"value", c.value}, {"label", c.label}, {"description", c.description}, {"directory", c.directory}, {"source", c.source}, {"cost", c.cost},
                    {"start_only", c.startOnly}});
        cluster::web_detail::json_(conn, 200, {{"items", items}});
    } else if (request.path.starts_with("/api/attach")) {
        this->attach_(connection, &request, body, peer);
    } else if (post && request.path == "/api/listen") {
        // a sentence recorded by the browser (wav): its text by the speech model of the settings, its voice word
        if (this->_speech == nullptr || this->_voice == nullptr) {
            cluster::web_detail::json_(conn, 400, {{"error", "no voice in this instance"}});
            return;
        }
        const std::string text = cluster::trim(this->_speech->transcribe(request.body));
        if (const std::string done = this->_manager.asking().spoken(text); !done.empty()) { // a question shown: its words
            cluster::web_detail::json_(conn, 200, {{"text", text}, {"word", ""}, {"question", done}});
            return;
        }
        // the words tolerate a near miss only while the page holds a transcription (?waiting=1)
        const cluster::VoiceMatch match = this->_voice->voiceWord(text, request.query.contains("waiting"));
        if (!match.action.empty() || cluster::voice_noise(text)) {
            cluster::web_detail::json_(conn, 200, {{"text", match.action.empty() ? std::string() : text}, {"word", match.action}, {"heard", match.exact ? std::string() : text}});
            return;
        }
        const cluster::VoiceRoute route = this->_voice->route(this->_voice->correct(text)); // target "": the session of the page
        std::string name;
        if (!route.target.empty())
            if (const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(route.target)) name = snap->spec.name;
        cluster::web_detail::json_(conn, 200, {{"text", route.text}, {"word", ""}, {"target", route.target}, {"name", name}});
    } else if (post && request.path == "/api/front") {
        // the page in front of the user: the session it shows, its focus, a key or a tap (the target of the voice)
        const std::string tab = field("tab");
        if (tab.empty() || tab.size() > 64) {
            cluster::web_detail::json_(conn, 400, {{"error", "no tab"}});
            return;
        }
        this->_manager.frontNote("web:" + tab, field("session").substr(0, 64), body.value("focused", false) ? 1 : 0, body.value("input", false));
        cluster::web_detail::json_(conn, 200, {{"ok", true}});
    } else if (post && request.path == "/api/say") {
        // the last answer of a session (or a text) as its spoken summary: a wav made by voice-say, or the text and its
        // language (the voice of the browser)
        std::string text = field("text");
        const std::optional<cluster::Snapshot> snap = text.empty() ? this->_manager.snapshot(field("session").empty() ? GLOBAL_ID : field("session"))
            : std::nullopt;
        if (snap)
            for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && text.empty(); ++it)
                if (it->kind == cluster::EntryKind::Assistant) text = it->text;
        const std::string summary = cluster::summary_of(text, this->_manager.config().voice.summaryChars);
        if (summary.empty() || !body.value("audio", false) || this->_speech == nullptr) cluster::web_detail::json_(conn, 200, {{"text", summary}, {"lang", cluster::language_of(summary)}});
        else cluster::web_detail::respond_(conn, 200, "audio/wav", this->_speech->speech(summary));
    } else {
        cluster::web_detail::json_(conn, 404, {{"error", "unknown"}});
    }
}

_cold void cluster::Web::login_(void* connection, const void* requestData, const std::string& peer, const std::string& secure)
{
    // a trusted device: in at once; else the code (5 wrong ones: a new code), then the host approves it ([web] approve);
    // GET: how its wait goes (connected: its trust cookie given once)
    cluster::web_detail::Conn& conn = *static_cast<cluster::web_detail::Conn*>(connection);
    const cluster::web_detail::Request& request = *static_cast<const cluster::web_detail::Request*>(requestData);
    const std::string year = "; Path=/; Max-Age=31536000; HttpOnly; SameSite=Strict" + secure + "\r\n";
    const std::string session = "; Path=/; HttpOnly; SameSite=Strict" + secure + "\r\n";
    std::string id = cluster::web_detail::cookie_(request, "xc_dev");
    const std::string agent = request.headers.contains("user-agent") ? request.headers.at("user-agent") : "";
    std::unique_lock<std::mutex> lock(this->_mutex);
    this->expire_();
    if (this->banned_(id, peer)) {
        cluster::web_detail::json_(conn, 403, {{"error", "this device is banned by the computer"}, {"banned", true}});
        return;
    }
    // from outside: always approved by the host; 5 wrong codes block the address 15 minutes (the LAN too: no code rotated on purpose)
    const bool outside = !cluster::web_detail::same_lan_(peer);
    if (request.method != "GET" && this->_blocked.contains(peer) && this->_blocked.at(peer).second > cluster::web_detail::now_ms_()) {
        cluster::web_detail::json_(conn, 429, {{"error", "too many wrong codes from this address: try again later"}});
        return;
    }
    if (request.method == "GET") {
        auto it = this->_access.find(id);
        if (it == this->_access.end() || !cluster::web_detail::same_secret_(cluster::web_detail::cookie_(request, "xc_web"), it->second.token)) {
            cluster::web_detail::json_(conn, 200, {{"state", "none"}});
            return;
        }
        std::string cookies;
        if (it->second.device.state == "connected" && it->second.giveTrust) {
            cookies = "Set-Cookie: xc_trust=" + it->second.secret + year;
            it->second.giveTrust = false;
        }
        cluster::web_detail::json_(conn, 200, {{"state", it->second.device.state}, {"name", it->second.device.name}, {"trusted", it->second.device.trusted}}, cookies);
        return;
    }
    const cluster::Json body = cluster::json_parse(request.body.empty() ? "{}" : request.body, nullptr, false);
    const std::string typed = body.is_object() ? body.value("pin", std::string()) : std::string();
    std::string name = body.is_object() ? cluster::one_line(cluster::trim(body.value("name", std::string())), 40) : std::string();
    if (name.empty()) name = cluster::web_detail::device_name_(agent);
    std::string digits;
    for (const char c: typed)
        if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
    // remembered: its secret
    auto trusted = this->_trusted.find(id);
    if (trusted != this->_trusted.end() && !cluster::web_detail::cookie_(request, "xc_trust").empty() && cluster::web_detail::same_secret_(cluster::web_detail::cookie_(request, "xc_trust"), trusted->second.secret)) {
        Access access = trusted->second;
        access.device.state = "connected";
        access.device.address = peer;
        access.device.agent = agent;
        access.device.since = access.device.seen = cluster::web_detail::now_ms_();
        access.token = cluster::web_detail::random_hex_(24);
        trusted->second.device.seen = cluster::web_detail::now_ms_();
        trusted->second.device.address = peer;
        this->saveTrusted_();
        this->_access[id] = access;
        this->_manager.notice(GLOBAL_ID, "web: " + access.device.name + " (" + peer + ") connected (trusted)");
        lock.unlock(); // a notification takes time (gdbus): never with every request and the status of the interfaces waiting on this lock
        (void)this->_manager.notify({"web-" + id, "web access", access.device.name + " connected (trusted) · " + peer, cluster::Face::Happy, false, "service-login"}, "web");
        cluster::web_detail::json_(conn, 200, {{"ok", true}, {"state", "connected"}, {"trusted", true}}, "Set-Cookie: xc_web=" + access.token + session);
        return;
    }
    if (digits.empty()) {
        cluster::web_detail::json_(conn, 401, {{"error", "the code"}, {"need", "code"}});
    } else if (!cluster::web_detail::same_secret_(digits, this->_pin)) {
        const bool blocked = ++this->_blocked[peer].first >= 5;
        if (blocked) {
            this->_blocked[peer] = {0, cluster::web_detail::now_ms_() + 15 * 60 * 1000};
            this->_manager.notice(GLOBAL_ID, "web: 5 wrong codes from " + peer + (outside ? " (outside the LAN)" : "") + ": blocked 15 min", true);
        }
        if (++this->_failures >= 5) {
            this->newPin_();
            this->_manager.notice(GLOBAL_ID, "web: 5 wrong codes (last from " + peer + "), new code " + this->_pin.substr(0, 3) + " "
                + this->_pin.substr(3), true);
        }
        lock.unlock();
        if (blocked) (void)this->_manager.notify({"web-blocked", "web access", "5 wrong codes from " + peer + (outside ? " (outside the LAN)" : "") + ": blocked 15 min",
            cluster::Face::Waiting, true, "dialog-warning"}, "web");
        std::this_thread::sleep_for(std::chrono::seconds(1));
        cluster::web_detail::json_(conn, 401, {{"error", "wrong code"}});
    } else {
        // the code right: this device waits for the host (or is in at once when [web] approve is off)
        this->_failures = 0;
        if (id.size() != 24 || id.find_first_not_of("0123456789abcdef") != std::string::npos) id = cluster::web_detail::random_hex_(12); // only what it was given here: it goes back in a header
        Access access;
        access.device = {id, name, agent, peer, "waiting", false, cluster::web_detail::now_ms_(), cluster::web_detail::now_ms_()};
        access.token = cluster::web_detail::random_hex_(24);
        const bool approve = this->_manager.config().web.approve || outside;
        this->_blocked.erase(peer);
        if (!approve) access.device.state = "connected";
        this->_access[id] = access;
        const std::string cookies = "Set-Cookie: xc_dev=" + id + year + "Set-Cookie: xc_web=" + access.token + session;
        if (approve) {
            this->ask_(id);
            cluster::web_detail::json_(conn, 202, {{"ok", true}, {"state", "waiting"}, {"name", name}}, cookies);
        } else {
            this->_manager.notice(GLOBAL_ID, "web: " + name + " (" + peer + ") connected");
            lock.unlock();
            (void)this->_manager.notify({"web-" + id, "web access", name + " connected · " + peer, cluster::Face::Happy, false, "service-login"}, "web");
            cluster::web_detail::json_(conn, 200, {{"ok", true}, {"state", "connected"}}, cookies);
        }
    }
}

/* functions */
_cold std::string cluster::web_line(const cluster::WebStatus& status)
{
    if (!status.on) return status.error.empty() ? "" : "web: port not opened (" + status.error + ")";
    std::size_t connected = 0;
    std::size_t waiting = 0;
    for (const cluster::WebDevice& d: status.devices) {
        connected += d.state == "connected" ? 1 : 0;
        waiting += d.state == "waiting" ? 1 : 0;
    }
    // reached from outside: its public address first (the one to give away from home), the LAN one after; asked but not
    // reached: told
    std::string where = status.url;
    if (!status.remoteUrl.empty() && status.remoteOk) {
        std::string lan = status.url.substr(status.url.find("://") == std::string::npos ? 0 : status.url.find("://") + 3);
        where = status.remoteUrl + " (LAN " + lan + ")";
    } else if (!status.remoteState.empty()) {
        where += " · outside ✕";
    }
    return "web " + where + " · code " + status.pin + " · " + (connected == 0 ? std::string("nobody") : std::to_string(connected) + " connected")
        + (status.ping >= 0 ? " · ping " + std::to_string(status.ping) + " ms" : "") + (waiting > 0 ? " · " + std::to_string(waiting) + " waiting for you" : "");
}

_cold static cluster::WebDevice device_json_(const cluster::Json& d)
{
    return {d.value("id", std::string()), d.value("name", std::string()), d.value("agent", std::string()), d.value("address", std::string()),
        d.value("state", std::string()), d.value("trusted", false), d.value("since", static_cast<std::int64_t>(0)) * 1000, d.value("seen", static_cast<std::int64_t>(0)) * 1000,
        d.value("ping", -1)};
}

static std::mutex web_cache_mutex_;

static std::int64_t web_cache_at_ = 0;

static std::optional<cluster::WebStatus> web_cache_;

_cold std::optional<cluster::WebStatus> cluster::web_status(cluster::Manager& manager)
{
    // here: its state; an interface of the core: asked to the core (once a second at most, the screen redraws often)
    if (manager.web() != nullptr) return manager.web()->status();
    if (!manager.replica()) return std::nullopt;
    std::lock_guard<std::mutex> lock(web_cache_mutex_);
    if (cluster::web_detail::now_ms_() - web_cache_at_ < 1000) return web_cache_;
    web_cache_at_ = cluster::web_detail::now_ms_();
    try {
        const cluster::Json data = manager.call({{"cmd", "web"}, {"action", "devices"}});
        cluster::WebStatus status;
        status.on = data.value("on", false);
        status.url = data.value("url", std::string());
        status.pin = data.value("pin", std::string());
        status.client = data.value("client", std::string());
        status.error = data.value("error", std::string());
        status.https = data.value("https", false);
        status.ttyPort = data.value("tty_port", 0);
        status.fingerprint = data.value("fingerprint", std::string());
        status.certificate = data.value("certificate", std::string());
        status.certificateWhy = data.value("certificate_why", std::string());
        status.remoteUrl = data.value("remote_url", std::string());
        status.remoteState = data.value("remote", std::string());
        status.remoteOk = data.value("remote_ok", false);
        status.ping = data.value("ping", -1);
        for (const char* list: {"devices", "trusted", "banned"})
            if (data.contains(list) && data[list].is_array())
                for (const cluster::Json& d: data[list])
                    (std::string(list) == "devices" ? status.devices : std::string(list) == "trusted" ? status.trusted : status.banned).push_back(device_json_(d));
        web_cache_ = status;
    } catch (const utils::exception::IException&) {
        web_cache_ = std::nullopt;
    }
    return web_cache_;
}

_cold void cluster::web_act(cluster::Manager& manager, const std::string& action, const std::vector<std::string>& ids, const std::string& id, const std::string& answer)
{
    if (cluster::Web* web = manager.web()) {
        if (action == "on" || action == "off") {
            web->setOn(action == "on");
            web->tick();
        } else if (action == "pin") web->renewPin();
        else if (action == "kick") web->kick(ids);
        else if (action == "approve") web->approve(id, answer);
        else if (action == "untrust") web->untrust(ids);
        else if (action == "ban") web->ban(ids);
        else if (action == "unban") web->unban(ids);
        return;
    }
    if (!manager.replica()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access here");
    std::string joined;
    for (const std::string& i: ids)
        joined += (joined.empty() ? "" : ",") + i;
    (void)manager.call({{"cmd", "web"}, {"action", action}, {"ids", joined}, {"id", id}, {"answer", answer}});
    std::lock_guard<std::mutex> lock(web_cache_mutex_);
    web_cache_at_ = 0; // its new state at the next look
}
