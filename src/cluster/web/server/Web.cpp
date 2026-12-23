/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Web.cpp

File Description:
##  The web access: opened, closed, its ports
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/app/Apk.hpp"
#include "cluster/app/Name.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/Templates.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Origin.hpp"
#include "cluster/desktop/Icons.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/base/Paths.hpp"
#include "cluster/app/Demo.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/web/Web.hpp"
#include "cluster/ui/Simple.hpp"
#ifdef CLUSTER_TLS
    #include <openssl/x509.h>
    #include <openssl/ssl.h>
    #include <openssl/pem.h>
    #include <openssl/err.h>
    #include <openssl/evp.h>
#endif
#include <netinet/tcp.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <functional>
#include <algorithm>
#include <cctype>
#include <ifaddrs.h>
#include <unistd.h>
#include <net/if.h>
#include <iterator>
#include <fcntl.h>
#include <cstring>
#include <sstream>
#include <fstream>
#include <poll.h>
#include <atomic>
#include <random>
#include <chrono>
#include <array>
#include <set>
#include <map>
#include <mutex>
#include "cluster/web/server/WebShared.hpp"

/* constructor */
_cold cluster::Web::Web(cluster::Manager& manager, cluster::Voice* voice, const std::optional<bool> force)
    : _manager(manager), _voice(voice), _speech(voice != nullptr ? std::make_unique<cluster::WebVoice>(manager, *voice) : nullptr), _force(force)
{
    // its trusted and banned devices: known (and edited) while it is closed too
    this->loadTrusted_();
    this->loadBanned_();
}

_cold cluster::Web::~Web()
{
    this->close_();
    if (this->_certThread.joinable()) this->_certThread.join();
}

/* port */
_cold void cluster::Web::tick(void)
{
    // the port follows [web] enabled (or web on / off for this run) and [web] port; the browser gone frees the place
    std::lock_guard<std::mutex> port(this->_portMutex);
    const cluster::Config& config = this->_manager.config();
    bool wanted = false;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        wanted = this->_force.value_or(config.web.enabled);
        this->expire_();
    }
    if (this->_speech) this->_speech->tick();
    const std::string remote = config.web.remote + "|" + config.web.remoteHost + "|" + std::to_string(config.web.remotePort);
    if (wanted && (this->_fd == -1 || this->_port != config.web.port || this->_httpsWanted != config.web.https || this->_remoteWanted != remote)) {
        this->close_();
        this->open_(config.web.port);
    } else if (!wanted && this->_fd != -1) {
        this->close_();
        this->_manager.notice(GLOBAL_ID, "web access closed");
    } else if (this->_fd != -1 && this->_tls != nullptr && !this->_sni.name.empty() && cluster::now() - this->_sniAt > 86400) {
        this->certAsync_(); // its certificate of the tailnet: renewed (swapped in, nobody disconnected)
    }
}

_cold int cluster::Web::listen_(const int port, std::string& error)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0); // xstyle: ignore LU-SOCKET (HTTP: one thread per request, the peer address)
    const int on = 1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);  // every interface, the peers outside the LAN refused (same_lan_)
    addr.sin_port = htons(static_cast<std::uint16_t>(port));
    if (fd == -1) error = std::strerror(errno);
    else if (::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) == -1 || ::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == -1
        || ::listen(fd, 8) == -1) error = std::strerror(errno);
    if (!error.empty() && fd != -1) {
        ::close(fd);
        return -1;
    }
    return fd;
}

_cold static int discovery_port_(void)
{
    const char* other = std::getenv("XCLUSTER_DISCOVERY_PORT");
    return other != nullptr && std::atoi(other) > 0 ? std::atoi(other) : DISCOVERY_PORT;
}

_cold static int find_socket_(void)
{
    // the app searching this network: its broadcast received on every interface (UDP); not opened (taken): its address typed in the app
    // (one core only: another one on it already, this one not found - never two sharing its datagrams)
    const int fd = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); // xstyle: ignore LU-SOCKET (UDP: a datagram, its sender answered)
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);  // the peers outside the LAN never answered (same_lan_)
    addr.sin_port = htons(static_cast<std::uint16_t>(discovery_port_()));
    if (fd == -1) return -1;
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == -1) {
        ::close(fd);
        return -1;
    }
    return fd;
}

_cold static std::string authority_(void)
{
    // the fingerprint of the authority of this computer (what the app pinned): SHA-256 of its certificate, AA:BB:... as the app shows it
    std::string out;
    #ifdef CLUSTER_TLS
        FILE* file = std::fopen((cluster::config_dir() / "web" / "ca.pem").c_str(), "r");
        if (file == nullptr) return out;
        X509* ca = ::PEM_read_X509(file, nullptr, nullptr, nullptr);
        (void)std::fclose(file);
        if (ca == nullptr) return out;
        std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
        unsigned int size = 0;
        if (::X509_digest(ca, ::EVP_sha256(), digest.data(), &size) == 1)
            for (unsigned int i = 0; i < size; ++i) {
                static const char* hex = "0123456789ABCDEF";
                out += std::string(i ? ":" : "") + hex[digest[i] >> 4] + hex[digest[i] & 15];
            }
        ::X509_free(ca);
    #endif
    return out;
}

_cold void cluster::Web::open_(const int port)
{
    std::string error;
    const int fd = cluster::Web::listen_(port, error);
    const bool inUse = errno == EADDRINUSE;
    cluster::debug("web", fd >= 0 ? "open on the port " + std::to_string(port) : "not opened on the port " + std::to_string(port) + ": " + error);
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_port = port;
        if (!error.empty()) {
            if (error != this->_error) {
                this->_manager.notice(GLOBAL_ID, "web access: port " + std::to_string(port) + " not opened (" + error + ")", true);
                // in use: a third choice, the next free port (saved in the settings, the access opened on it)
                int free = 0;
                for (int next = port + 1; inUse && free == 0 && next <= std::min(65535, port + 100); ++next) {
                    std::string busy;
                    const int probe = cluster::Web::listen_(next, busy);
                    if (probe < 0) continue;
                    ::close(probe);
                    if (next != this->_ttyPort) free = next;
                }
                const std::function<void(void)> moved = [m = &this->_manager, free]() {
                    (void)cluster::settings_set(m->config(), "web", "port", std::to_string(free));
                    (void)m->config().reload();
                    if (m->web() != nullptr) m->web()->reopen();
                };
                (void)this->_manager.fail("Open the web access", "port " + std::to_string(port) + " of this computer", error
                    + (inUse ? " (another program uses it: change Port in the settings, stop it, or take a free one)" : ""),
                    [m = &this->_manager]() {if (m->web() != nullptr) m->web()->reopen();}, free > 0 ? "Use port " + std::to_string(free) : std::string(),
                    free > 0 ? moved : std::function<void(void)>());
            }
            this->_error = error;
            return;
        }
        this->_error.clear();
    }
    // its steps in a popup (the router, the certificate: seconds), its lock free meanwhile: the interfaces read its state
    // (closed until its end), they never wait for it
    cluster::Busy busy(this->_manager, "Opening the web access");
    cluster::busy_step("port " + std::to_string(port) + " opened on this computer");
    // the terminal page: its own port (0: none); taken: told, the page without it
    this->_ttyPort = this->_manager.config().web.ttyPort;
    if (this->_ttyPort > 0 && this->_ttyPort != port) {
        std::string ttyError;
        this->_ttyFd = cluster::Web::listen_(this->_ttyPort, ttyError);
        if (this->_ttyFd == -1) this->_manager.notice(GLOBAL_ID, "web access: the terminal page port " + std::to_string(this->_ttyPort) + " not opened (" + ttyError + ")", true);
        else cluster::busy_step("port " + std::to_string(this->_ttyPort) + " opened for the terminal page");
    }
    this->_httpsWanted = this->_manager.config().web.https;
    this->remote_(); // its names first: in the certificate
    if (this->_httpsWanted) cluster::busy_step("its certificate (https)");
    const std::string tls = this->_httpsWanted ? this->tls_() : "";
    this->_authority = this->_tls != nullptr ? authority_() : "";
    this->_findFd = find_socket_();
    cluster::debug("web", this->_findFd >= 0 ? "found by the app: UDP " + std::to_string(discovery_port_()) : "UDP " + std::to_string(discovery_port_()) + " taken: not found by the app");
    if (!tls.empty()) cluster::debug("web", "no https: " + tls);
    if (!tls.empty()) this->_manager.notice(GLOBAL_ID, "web access: no https (" + tls + "), plain http: no microphone in the page", true);
    if (const std::string why = this->certWhy_(); !why.empty()) // tailscale without its real certificate: the authority of this computer meanwhile (a warning until it is trusted)
        (void)this->_manager.fail("Get the real certificate of the tailnet (no browser warning)", "tailscale cert", why, [m = &this->_manager]() {
            if (m->web() != nullptr) m->web()->reopen();
        });
    std::string pin; // a device or the interfaces may renew it as soon as the lock is free
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_fd = fd; // open now
        cluster::web_detail::hsts_on_ = this->_tls != nullptr;
        this->newPin_();
        pin = this->_pin;
        this->loadTrusted_();
        this->loadBanned_();
        this->_running = true;
        this->_thread = cluster::guarded(&cluster::Web::serve_, this);
    }
    this->_manager.notice(GLOBAL_ID, "web access open: " + std::string(this->_tls != nullptr ? "https://" : "http://") + cluster::web_detail::lan_address_() + ":"
        + std::to_string(port) + " code " + pin.substr(0, 3) + " " + pin.substr(3) + " (this network only; each new device approved here)");
    if (!this->_remoteState.empty()) this->_manager.notice(GLOBAL_ID, "web access from outside: " + this->_remoteState, !this->_remoteOk);
    const std::string remote = this->_manager.config().web.remote;
    // its result (outside not reached: ✗, then its failure popup after it)
    busy.end(remote == "off" || this->_remoteOk, "web access open: " + (this->_remoteOk && !this->_remoteUrl.empty() ? this->_remoteUrl + " (outside), " : std::string())
        + (this->_tls != nullptr ? "https://" : "http://") + cluster::web_detail::lan_address_() + ":" + std::to_string(port) + (remote != "off" && !this->_remoteOk ? " - not reached from outside" : ""));
    if (remote != "off" && !this->_remoteOk) // asked but not reached: its popup (Retry: the router asked again)
        (void)this->_manager.fail(remote == "router" ? "Open the port of the router (the web access from outside)" : "Reach this computer by tailscale (the web access from outside)",
            remote == "router" ? "the router (UPnP, upnpc)" : "tailscale", this->_remoteWhy, [m = &this->_manager]() {if (m->web() != nullptr) m->web()->reopen();});
}

_cold void cluster::Web::stop(void)
{
    // the quit: the port closed, what listens stopped (the object stays: a request still ending uses it)
    std::lock_guard<std::mutex> port(this->_portMutex);
    if (this->_speech) this->_speech->halt(); // first: a recording being recognized ends its request, close_ then does not wait for it
    this->close_();
}

_cold void cluster::Web::reopen(void)
{
    std::lock_guard<std::mutex> port(this->_portMutex);
    this->_remoteWanted.clear(); // its next tick: opened again
    this->_error.clear();
}

_cold static std::string upnp_why_(const cluster::Captured& map)
{
    // why the router did not open its port: the line of upnpc telling it
    for (const std::string& line: cluster::split(map.out, '\n')) {
        const std::string lower = cluster::lower(line);
        if (lower.find("failed") != std::string::npos || lower.find("no igd") != std::string::npos || lower.find("no valid") != std::string::npos
            || lower.find("error") != std::string::npos)
            return cluster::trim(line) + (lower.find("no igd") != std::string::npos ? " (UPnP off in the box: turn it on in its admin page)" : "");
    }
    return map.code != 0 ? "upnpc exit " + std::to_string(map.code) : "the router answered without opening it (its UPnP refused)";
}

_cold void cluster::Web::remote_(void)
{
    // tailscale: its address and its name (MagicDNS); router: the port opened by UPnP, its public address (or the name given)
    const cluster::WebConf& conf = this->_manager.config().web;
    this->_remoteWanted = conf.remote + "|" + conf.remoteHost + "|" + std::to_string(conf.remotePort);
    this->_remoteNames.clear();
    this->_remoteUrl.clear();
    this->_remoteState.clear();
    this->_remoteOk = false;
    this->_remoteWhy.clear();
    this->_sni.name.clear();
    this->certWhy_("");
    if (conf.remote == "tailscale") {
        cluster::busy_step("tailscale: its address");
        if (!cluster::has_command("tailscale")) {
            this->_remoteState = "tailscale is not installed: install it on this computer and on the phone, log both in (tailscale up)";
            this->_remoteWhy = this->_remoteState;
            return;
        }
        const std::string ip = cluster::trim(cluster::split(cluster::capture({"tailscale", "ip", "-4"}, "", 10).out + "\n", '\n')[0]);
        if (ip.empty() || !cluster::web_detail::tailnet_(ip)) {
            this->_remoteState = "tailscale is not connected (tailscale up)";
            this->_remoteWhy = "tailscale is not connected: log this computer in (sudo tailscale up)";
            return;
        }
        this->_remoteNames.push_back(ip);
        const cluster::Json status = cluster::json_parse(cluster::capture({"tailscale", "status", "--json"}, "", 10).out, nullptr, false);
        std::string name = status.is_object() && status.contains("Self") && status["Self"].is_object() ? status["Self"].value("DNSName", std::string()) : "";
        while (name.ends_with(".")) name.pop_back();
        const cluster::Json domains = status.is_object() ? status.value("CertDomains", cluster::Json::array()) : cluster::Json::array();
        this->_sni.name = domains.is_array() && !domains.empty() && domains[0].is_string() ? cluster::lower(domains[0].get<std::string>()) : "";
        this->certWhy_(this->_sni.name.empty() ? "the HTTPS certificates of your tailnet are off: turn them on (login.tailscale.com › DNS › HTTPS Certificates), "
            "then Ask the router again (Services › Outside)" : "");
        if (!name.empty()) this->_remoteNames.push_back(cluster::lower(name));
        this->_remoteUrl = "https://" + (name.empty() ? ip : cluster::lower(name)) + ":" + std::to_string(this->_port);
        this->_remoteState = this->_remoteUrl + " (tailscale: the devices of your tailnet, end to end)";
        this->_remoteOk = true;
    } else if (conf.remote == "router") {
        const int outside = conf.remotePort > 0 ? conf.remotePort : this->_port;
        std::string address;
        if (cluster::has_command("upnpc")) {
            cluster::busy_step("asking the router to open its port " + std::to_string(outside) + " (UPnP)");
            const cluster::Captured map = cluster::capture({"upnpc", "-e", "xcluster", "-r", std::to_string(this->_port), std::to_string(outside), "TCP"}, "", 20);
            for (const std::string& line: cluster::split(map.out, '\n'))
                cluster::busy_log(line);
            if (map.code == 0 && map.out.find("is redirected") != std::string::npos) this->_mapped = outside;
            else this->_remoteWhy = upnp_why_(map);
            if (conf.ttyPort > 0 && map.code == 0) { // the terminal page too
                const int ttyOutside = conf.ttyRemotePort > 0 ? conf.ttyRemotePort : conf.ttyPort;
                cluster::busy_step("asking the router to open its port " + std::to_string(ttyOutside) + " for the terminal page");
                const cluster::Captured tty = cluster::capture({"upnpc", "-e", "xcluster tty", "-r", std::to_string(conf.ttyPort), std::to_string(ttyOutside), "TCP"}, "", 20);
                if (tty.code == 0 && tty.out.find("is redirected") != std::string::npos) this->_mappedTty = ttyOutside;
            }
            cluster::busy_step("its public address (UPnP)");
            for (const std::string& line: cluster::split(cluster::capture({"upnpc", "-s"}, "", 20).out, '\n'))
                if (line.starts_with("ExternalIPAddress = ")) address = cluster::trim(line.substr(20));
        } else {
            this->_remoteWhy = "upnpc missing: the port of the router can't be opened by itself (install miniupnpc, or open it by hand in the box)";
        }
        if (!conf.remoteHost.empty()) this->_remoteNames.push_back(cluster::lower(conf.remoteHost));
        if (!address.empty()) this->_remoteNames.push_back(address);
        const std::string name = !conf.remoteHost.empty() ? cluster::lower(conf.remoteHost) : address;
        if (!name.empty()) this->_remoteUrl = "https://" + name + ":" + std::to_string(outside);
        this->_remoteState = (this->_remoteUrl.empty() ? std::string("no public address known (upnpc missing or refused; [web] remote_host: a dynamic DNS name)")
            : this->_remoteUrl) + (this->_mapped > 0 ? " (the router opened its port " + std::to_string(outside) + " to this computer by UPnP)"
            : " (the router did not open its port" + (this->_remoteWhy.empty() ? std::string() : ": " + this->_remoteWhy) + "; open the port " + std::to_string(outside)
            + " of your router to " + cluster::web_detail::lan_address_() + ":" + std::to_string(this->_port) + ")") + "; open to the Internet: each new device approved here";
        this->_remoteOk = this->_mapped > 0 || !conf.remoteHost.empty(); // a name given: its port opened by hand
        if (!this->_remoteOk && this->_remoteWhy.empty()) this->_remoteWhy = "no public address known";
        if (!this->_remoteOk) this->_remoteWhy += "; open the port " + std::to_string(outside) + " of the router to " + cluster::web_detail::lan_address_() + ":" + std::to_string(this->_port)
            + " in its admin page, or give its name (Name from outside) once done";
        if (!this->_remoteOk) this->_remoteState = "not reached from outside: " + this->_remoteWhy;
    }
}

_cold bool cluster::Web::allowed_(const std::string& peer) const
{
    // this LAN; from outside: the tailnet (tailscale), any address (router), https only
    if (cluster::web_detail::same_lan_(peer)) return true;
    const std::string& remote = this->_manager.config().web.remote;
    if (this->_tls == nullptr || remote == "off") return false;
    return remote == "router" || (remote == "tailscale" && cluster::web_detail::tailnet_(peer));
}

_cold void cluster::Web::close_(void)
{
    if (this->_fd == -1) return;
    cluster::debug("web", "closed");
    this->_running = false;
    if (this->_thread.joinable()) this->_thread.join();
    for (int i = 0; i < 50 && this->_busy > 0; ++i) // the requests being served end (a waiting state returns within 0.2 s)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (this->_mapped > 0) { // the port of the router closed again
        (void)cluster::capture({"upnpc", "-d", std::to_string(this->_mapped), "TCP"}, "", 20);
        this->_mapped = 0;
    }
    if (this->_mappedTty > 0) {
        (void)cluster::capture({"upnpc", "-d", std::to_string(this->_mappedTty), "TCP"}, "", 20);
        this->_mappedTty = 0;
    }
    this->_ttys.closeAll(); // the terminals of the page: gone with the port
    if (this->_ttyFd != -1) ::close(this->_ttyFd);
    this->_ttyFd = -1;
    if (this->_findFd != -1) ::close(this->_findFd);
    this->_findFd = -1;
    this->_foundAt.clear();
    std::lock_guard<std::mutex> lock(this->_mutex);
    ::close(this->_fd);
    this->_fd = -1;
    #ifdef CLUSTER_TLS
        if (this->_tls != nullptr) ::SSL_CTX_free(static_cast<SSL_CTX*>(this->_tls));
        if (void* old = this->_sni.context.exchange(nullptr)) ::SSL_CTX_free(static_cast<SSL_CTX*>(old));
    #endif
    this->_tls = nullptr;
    this->_access.clear();
}

_cold void cluster::Web::serve_(void)
{
    utils::encapsulation::Poll poll;
    poll.link(this->_fd, EPOLLIN);
    if (this->_ttyFd != -1) poll.link(this->_ttyFd, EPOLLIN);
    if (this->_findFd != -1) poll.link(this->_findFd, EPOLLIN);
    std::int64_t expired = 0;
    while (this->_running) {
        const std::vector<epoll_event> ready = poll.wait(300);
        if (cluster::now_ms() - expired > 10000) { // the terminals of the page nobody reads any more
            expired = cluster::now_ms();
            this->_ttys.expire();
        }
        // each socket ready served, one thing each: a flood of the discovery (always readable) never starves the ports of TCP
        for (const epoll_event& event: ready) {
            if (this->_findFd != -1 && event.data.fd == this->_findFd) {
                this->found_();
                continue;
            }
            const bool tty = this->_ttyFd != -1 && event.data.fd == this->_ttyFd;
            sockaddr_in peer{};
            socklen_t size = sizeof(peer);
            const int client = ::accept4(tty ? this->_ttyFd : this->_fd, reinterpret_cast<sockaddr*>(&peer), &size, SOCK_CLOEXEC);
            if (client == -1) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50)); // no descriptor left: never a loop at full speed
                continue;
            }
            std::array<char, INET_ADDRSTRLEN> text{};
            ::inet_ntop(AF_INET, &peer.sin_addr, text.data(), text.size());
            if (this->_busy >= 64 || !cluster::web_detail::ip_take_(text.data())) { // full, or this address alone takes too many: told, closed
                static const std::string full = "HTTP/1.1 503 Service Unavailable\r\nContent-Type: text/plain\r\nContent-Length: 20\r\nConnection: close\r\n\r\nxcluster: busy\n";
                (void)::send(client, full.data(), full.size(), MSG_NOSIGNAL);
                ::close(client);
                continue;
            }
            ++this->_busy;
            try {
                cluster::guarded(&cluster::Web::client_, this, client, std::string(text.data()), tty).detach();
            } catch (const std::system_error&) { // no thread left: this request refused, never the end of the core
                cluster::web_detail::ip_give_(text.data());
                --this->_busy;
                ::close(client);
            }
        }
    }
}

_cold void cluster::Web::found_(void)
{
    // the app searching this network (its broadcast): this computer told to it - its name, its port, the authority it trusts; this LAN
    // only, one answer per address every 0.5 s, nothing secret (its code and your yes are still asked at its connection)
    std::array<char, 64> packet{};
    sockaddr_in peer{};
    socklen_t size = sizeof(peer);
    const ssize_t got = ::recvfrom(this->_findFd, packet.data(), packet.size(), 0, reinterpret_cast<sockaddr*>(&peer), &size);
    if (got <= 0 || !this->_manager.config().web.discovery || !std::string(packet.data(), static_cast<std::size_t>(got)).starts_with(DISCOVERY_ASK)) return;
    std::array<char, INET_ADDRSTRLEN> text{};
    ::inet_ntop(AF_INET, &peer.sin_addr, text.data(), text.size());
    if (this->_foundAt.size() > 256) this->_foundAt.clear();
    std::int64_t& last = this->_foundAt[text.data()];
    if (cluster::now_ms() - last < 500) return; // before same_lan_ (it reads the interfaces): a flood costs a look in this map per datagram
    last = cluster::now_ms();
    if (!cluster::web_detail::same_lan_(text.data())) return;
    const std::string answer = cluster::Json{{"app", "xcluster"}, {"name", cluster::host_name()}, {"port", this->_port}, {"https", this->_tls != nullptr},
        {"authority", this->_authority}, {"version", CLUSTER_VERSION}}.dump(-1, ' ', false, cluster::JSON_LENIENT); // a host name of any bytes: never its thread ended
    (void)::sendto(this->_findFd, answer.data(), answer.size(), MSG_NOSIGNAL, reinterpret_cast<const sockaddr*>(&peer), size);
}
