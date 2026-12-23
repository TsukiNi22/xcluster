/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Trust.cpp

File Description:
##  The web access: the PIN, the trusted and banned devices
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

_cold static std::string random_digits_(const std::size_t count)
{
    std::random_device device;
    std::uniform_int_distribution<int> digit(0, 9);
    std::string out;
    for (std::size_t i = 0; i < count; ++i)
        out += static_cast<char>('0' + digit(device));
    return out;
}

namespace cluster::web_detail { // namespace start

_cold std::string random_hex_(const std::size_t bytes)
{
    static const char* hex = "0123456789abcdef";
    std::random_device device;
    std::uniform_int_distribution<int> nibble(0, 15);
    std::string out;
    for (std::size_t i = 0; i < bytes * 2; ++i)
        out += hex[nibble(device)];
    return out;
}

} // namespace end

/* access */
_cold void cluster::Web::newPin_(void)
{
    this->_pin = random_digits_(6);
    this->_failures = 0;
}

_cold void cluster::Web::expire_(void)
{
    // connected: gone after 30 s without a request (its page asks every 15 s); waiting: 3 min; denied: told, then gone
    const std::int64_t now = cluster::web_detail::now_ms_();
    // the addresses blocked: forgotten once their time is over (never a map growing with every attacker)
    std::erase_if(this->_blocked, [now](const std::pair<const std::string, std::pair<int, std::int64_t>>& b) {return b.second.second != 0 && b.second.second < now;});
    if (this->_blocked.size() > 10000) std::erase_if(this->_blocked, [](const std::pair<const std::string, std::pair<int, std::int64_t>>& b) {return b.second.second == 0;});
    for (auto it = this->_access.begin(); it != this->_access.end();) {
        const cluster::WebDevice& d = it->second.device;
        const bool gone = (d.state == "connected" && now - d.seen > 30000) || (d.state == "waiting" && now - d.since > 180000) || (d.state == "denied" && now - d.since > 60000);
        if (gone && d.state == "connected") this->_manager.notice(GLOBAL_ID, "web: " + d.name + " (" + d.address + ") gone (nothing for 30 s)");
        if (gone && d.state == "waiting") this->_manager.notice(GLOBAL_ID, "web: " + d.name + " (" + d.address + ") not approved in time");
        it = gone ? this->_access.erase(it) : std::next(it);
    }
}

namespace cluster::web_detail { // namespace start

_cold std::string device_name_(const std::string& agent)
{
    // its browser and its system, from its user agent
    const std::function<bool(const char*)> has = [&agent](const char* word) {return agent.find(word) != std::string::npos;};
    const std::string browser = has("xcluster-app") ? "the app" : has("Edg/") ? "Edge" : has("Firefox/") ? "Firefox" : has("OPR/") ? "Opera"
        : has("Chrome/") ? "Chrome" : has("Safari/") ? "Safari" : "a browser";
    const std::string system = has("Android") ? "Android" : has("iPhone") ? "iPhone" : has("iPad") ? "iPad" : has("Windows") ? "Windows"
        : has("Mac OS") ? "macOS" : has("Linux") ? "Linux" : "";
    return browser + (system.empty() ? "" : " · " + system);
}

} // namespace end

_cold void cluster::Web::loadTrusted_(void)
{
    this->_trusted.clear();
    const std::optional<cluster::Json> saved = cluster::read_json(cluster::config_dir() / "web" / "trusted.json");
    if (!saved || !saved->is_array()) return;
    for (const cluster::Json& d: *saved) {
        Access access;
        access.device = {d.value("id", std::string()), d.value("name", std::string()), d.value("agent", std::string()), d.value("address", std::string()),
            "trusted", true, d.value("since", static_cast<std::int64_t>(0)), d.value("seen", static_cast<std::int64_t>(0))};
        access.secret = d.value("secret", std::string());
        if (!access.device.id.empty() && access.secret.size() >= 32) this->_trusted[access.device.id] = access;
    }
}

_cold void cluster::Web::saveTrusted_(void) const
{
    // the secrets of the trusted devices: this user only
    cluster::Json saved = cluster::Json::array();
    for (const auto &[id, access]: this->_trusted)
        saved.push_back({{"id", id}, {"name", access.device.name}, {"agent", access.device.agent}, {"address", access.device.address}, {"since", access.device.since},
            {"seen", access.device.seen}, {"secret", access.secret}});
    const std::filesystem::path path = cluster::config_dir() / "web" / "trusted.json";
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    cluster::write_json(path, saved);
    ::chmod(path.c_str(), S_IRUSR | S_IWUSR);
}

_cold void cluster::Web::loadBanned_(void)
{
    this->_banned.clear();
    const std::optional<cluster::Json> saved = cluster::read_json(cluster::config_dir() / "web" / "banned.json");
    if (!saved || !saved->is_array()) return;
    for (const cluster::Json& d: *saved)
        if (!d.value("id", std::string()).empty())
            this->_banned[d.value("id", std::string())] = {d.value("id", std::string()), d.value("name", std::string()), d.value("agent", std::string()),
                d.value("address", std::string()), "banned", false, d.value("since", static_cast<std::int64_t>(0)), 0};
}

_cold void cluster::Web::saveBanned_(void) const
{
    cluster::Json saved = cluster::Json::array();
    for (const auto &[id, d]: this->_banned)
        saved.push_back({{"id", id}, {"name", d.name}, {"agent", d.agent}, {"address", d.address}, {"since", d.since}});
    const std::filesystem::path path = cluster::config_dir() / "web" / "banned.json";
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    cluster::write_json(path, saved);
    ::chmod(path.c_str(), S_IRUSR | S_IWUSR);
}

_cold bool cluster::Web::banned_(const std::string& id, const std::string& peer) const
{
    // its device; from outside the LAN its address too (a new cookie does not get it back in); on the LAN the code still asked
    if (!id.empty() && this->_banned.contains(id)) return true;
    if (cluster::web_detail::same_lan_(peer)) return false;
    return std::any_of(this->_banned.begin(), this->_banned.end(), [&peer](const std::pair<const std::string, cluster::WebDevice>& b) {return b.second.address == peer;});
}

_cold void cluster::Web::ban(const std::vector<std::string>& ids)
{
    std::vector<std::string> out;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (const std::string& id: ids) {
            cluster::WebDevice d;
            if (auto a = this->_access.find(id); a != this->_access.end()) d = a->second.device;
            else if (auto t = this->_trusted.find(id); t != this->_trusted.end()) d = t->second.device;
            else continue;
            d.state = "banned";
            d.trusted = false;
            d.since = cluster::web_detail::now_ms_();
            this->_banned[id] = d;
            this->_trusted.erase(id);
            out.push_back(id);
            this->_manager.notice(GLOBAL_ID, "web: " + d.name + " (" + d.address + ") banned (Web devices: unban it)");
        }
        if (out.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no such device");
        this->saveTrusted_();
        this->saveBanned_();
    }
    this->kick(out);
}

_cold void cluster::Web::unban(const std::vector<std::string>& ids)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    for (auto it = this->_banned.begin(); it != this->_banned.end();) {
        if (!ids.empty() && std::find(ids.begin(), ids.end(), it->first) == ids.end()) {
            ++it;
            continue;
        }
        this->_manager.notice(GLOBAL_ID, "web: " + it->second.name + " unbanned (its code asked again)");
        it = this->_banned.erase(it);
    }
    this->saveBanned_();
}

_cold void cluster::Web::ping(const std::string& id, const int rtt)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto it = this->_access.find(id);
    if (it == this->_access.end() || rtt < 0 || rtt > 120000) return;
    int& ping = it->second.device.ping;
    ping = ping < 0 ? rtt : (ping * 2 + rtt) / 3; // smoothed: a slow request does not jump it
}

_cold void cluster::Web::ask_(const std::string& id)
{
    // a device gave the code: the host says yes, yes and remember it, or no (the popup of the interface, the notification)
    const Access& access = this->_access.at(id);
    const cluster::WebDevice d = access.device;
    this->_manager.notice(GLOBAL_ID, "web: " + d.name + " (" + d.address + ") asks to connect: allow it here (its popup, the palette, the notification)");
    cluster::Notification n{"web-" + id, "web access · " + d.name + " asks to connect", d.address + " · " + cluster::one_line(d.agent, 120), cluster::Face::Attentive, true,
        "message-new-instant", {{"allow", "Allow"}, {"trust", "Allow and trust"}, {"deny", "Deny"}}};
    n.onAction = [this, id](const std::string& answer) {this->approve(id, answer);};
    cluster::guarded([this, n]() {(void)this->_manager.notify(n, "web");}).detach();
}

_cold void cluster::Web::setOn(const bool on)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_force = on;
}

_cold void cluster::Web::kick(const std::vector<std::string>& ids)
{
    // these devices out (their pages back to the code); all of them: a new code too
    std::lock_guard<std::mutex> lock(this->_mutex);
    std::vector<std::string> names;
    for (auto it = this->_access.begin(); it != this->_access.end();) {
        if (!ids.empty() && std::find(ids.begin(), ids.end(), it->first) == ids.end()) {
            ++it;
            continue;
        }
        names.push_back(it->second.device.name + " (" + it->second.device.address + ")");
        it = this->_access.erase(it);
    }
    if (ids.empty()) this->newPin_();
    std::string list;
    for (const std::string& name: names)
        list += (list.empty() ? "" : ", ") + name;
    this->_manager.notice(GLOBAL_ID, "web: " + (list.empty() ? std::string("nobody connected") : list + " disconnected from here")
        + (ids.empty() ? ", new code " + this->_pin.substr(0, 3) + " " + this->_pin.substr(3) : std::string()));
}

_cold void cluster::Web::approve(const std::string& id, const std::string& answer)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    auto it = this->_access.find(id);
    if (it == this->_access.end() || it->second.device.state != "waiting")
        throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no device waiting: " + id);
    cluster::WebDevice& d = it->second.device;
    if (answer == "deny") {
        d.state = "denied";
        d.since = cluster::web_detail::now_ms_();
        this->_manager.notice(GLOBAL_ID, "web: " + d.name + " (" + d.address + ") denied");
        return;
    }
    if (answer != "allow" && answer != "trust")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "allow | trust | deny");
    d.state = "connected";
    d.since = d.seen = cluster::web_detail::now_ms_();
    if (answer == "trust") { // remembered: no code, no approval next time (until removed)
        d.trusted = true;
        it->second.secret = cluster::web_detail::random_hex_(32);
        it->second.giveTrust = true;
        Access remembered = it->second;
        remembered.device.state = "trusted";
        this->_trusted[id] = remembered;
        this->saveTrusted_();
    }
    this->_manager.notice(GLOBAL_ID, "web: " + d.name + " (" + d.address + ") connected" + (d.trusted ? " and trusted" : ""));
}

_cold void cluster::Web::untrust(const std::vector<std::string>& ids)
{
    std::vector<std::string> removed;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        for (auto it = this->_trusted.begin(); it != this->_trusted.end();) {
            if (!ids.empty() && std::find(ids.begin(), ids.end(), it->first) == ids.end()) {
                ++it;
                continue;
            }
            removed.push_back(it->first);
            this->_manager.notice(GLOBAL_ID, "web: " + it->second.device.name + " trusted no more");
            it = this->_trusted.erase(it);
        }
        this->saveTrusted_();
    }
    if (!removed.empty()) this->kick(removed);
}

_cold void cluster::Web::renewPin(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->newPin_();
}

_cold cluster::WebStatus cluster::Web::status(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::WebStatus status;
    status.on = this->_fd != -1;
    status.error = this->_error;
    if (!status.on) { // closed: its trusted and banned devices still listed (edited while closed)
        for (const auto &[id, access]: this->_trusted)
            status.trusted.push_back(access.device);
        for (const auto &[id, d]: this->_banned)
            status.banned.push_back(d);
        return status;
    }
    status.url = std::string(this->_tls != nullptr ? "https://" : "http://") + cluster::web_detail::lan_address_() + ":" + std::to_string(this->_port);
    status.https = this->_tls != nullptr;
    status.ttyPort = this->_ttyFd != -1 ? this->_ttyPort : 0;
    status.fingerprint = this->_fingerprint;
    status.certificate = this->_tls == nullptr ? "none" : this->_sni.context.load() != nullptr ? "tailscale" : "authority";
    status.certificateWhy = this->_certWhy;
    status.remoteUrl = this->_remoteUrl;
    status.remoteState = this->_remoteState;
    status.remoteOk = this->_remoteOk;
    status.pin = this->_pin.substr(0, 3) + " " + this->_pin.substr(3);
    for (const auto &[id, access]: this->_access) {
        status.devices.push_back(access.device);
        if (access.device.state == "connected") status.client += (status.client.empty() ? "" : ", ") + access.device.name;
    }
    for (const auto &[id, access]: this->_trusted)
        status.trusted.push_back(access.device);
    for (const auto &[id, d]: this->_banned)
        status.banned.push_back(d);
    int sum = 0;
    int measured = 0;
    for (const cluster::WebDevice& d: status.devices)
        if (d.state == "connected" && d.ping >= 0) {
            sum += d.ping;
            ++measured;
        }
    status.ping = measured > 0 ? sum / measured : -1;
    return status;
}
