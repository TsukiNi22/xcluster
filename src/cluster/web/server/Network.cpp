/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Network.cpp

File Description:
##  The web access: the addresses of this computer, the clients per address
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

namespace cluster::web_detail { // namespace start

_cold bool ip_take_(const std::string& peer)
{
    std::lock_guard<std::mutex> lock(per_ip_mutex_);
    if (per_ip_[peer] >= 8) return false;
    ++per_ip_[peer];
    return true;
}

_cold void ip_give_(const std::string& peer)
{
    std::lock_guard<std::mutex> lock(per_ip_mutex_);
    if (--per_ip_[peer] <= 0) per_ip_.erase(peer);
}

_cold bool same_lan_(const std::string& peer)
{
    // the browser on this computer, or on the network of one of its interfaces (same subnet), with a private address only
    in_addr address{};
    if (::inet_pton(AF_INET, peer.c_str(), &address) != 1) return false;
    const std::uint32_t ip = ntohl(address.s_addr);
    if (!private_(ip)) return false;
    if ((ip >> 24) == 127) return true;
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) == -1) return false;
    bool found = false;
    for (const ifaddrs* it = list; it != nullptr && !found; it = it->ifa_next) {
        if (it->ifa_addr == nullptr || it->ifa_netmask == nullptr || it->ifa_addr->sa_family != AF_INET || !(it->ifa_flags & IFF_UP)) continue;
        // xstyle: ignore-next LU-SOCKET (the addresses of the interfaces read, no socket)
        const std::uint32_t own = ntohl(reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr.s_addr);
        const std::uint32_t mask = ntohl(reinterpret_cast<const sockaddr_in*>(it->ifa_netmask)->sin_addr.s_addr);
        found = (it->ifa_flags & IFF_LOOPBACK) == 0 && mask != 0 && (own & mask) == (ip & mask);
    }
    ::freeifaddrs(list);
    return found;
}

_cold bool tailnet_(const std::string& peer)
{
    // the addresses of a tailscale network: 100.64.0.0/10 (shared address space)
    in_addr address{};
    if (::inet_pton(AF_INET, peer.c_str(), &address) != 1) return false;
    return (ntohl(address.s_addr) & 0xFFC00000u) == 0x64400000u;
}

_cold std::string lan_address_(void)
{
    // the address the other devices of the LAN reach: 192.168.x first, then 10.x, then 172.16-31.x
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) == -1) return "127.0.0.1";
    std::string best;
    int rank = 9;
    for (const ifaddrs* it = list; it != nullptr; it = it->ifa_next) {
        if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET || !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK)) continue;
        const std::uint32_t ip = ntohl(reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr.s_addr);
        const int r = (ip >> 16) == 0xC0A8 ? 0 : (ip >> 24) == 10 ? 1 : (ip >> 20) == 0xAC1 ? 2 : 9;
        if (r < rank) {
            std::array<char, INET_ADDRSTRLEN> text{};
            ::inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr, text.data(), text.size());
            best = text.data();
            rank = r;
        }
    }
    ::freeifaddrs(list);
    return best.empty() ? "127.0.0.1" : best;
}

_cold std::vector<std::string> lan_addresses_(void)
{
    // every IPv4 address of this computer (the certificate names them all)
    std::vector<std::string> addresses;
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) == -1) return addresses;
    for (const ifaddrs* it = list; it != nullptr; it = it->ifa_next) {
        if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET || !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK)) continue;
        std::array<char, INET_ADDRSTRLEN> text{};
        // xstyle: ignore-next LU-SOCKET (the addresses of the interfaces read, no socket)
        ::inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr, text.data(), text.size());
        if (std::find(addresses.begin(), addresses.end(), text.data()) == addresses.end()) addresses.emplace_back(text.data());
    }
    ::freeifaddrs(list);
    std::sort(addresses.begin(), addresses.end());
    return addresses;
}

_cold bool host_clean_(const std::string& host)
{
    // a name and its port, nothing else: it goes back in a redirect and in a header of the page (no control character, no space, a port of digits)
    if (host.empty() || std::any_of(host.begin(), host.end(), [](const unsigned char c) {return c <= 0x20 || c >= 0x7F;})) return false;
    const std::size_t colon = host.rfind(':');
    return colon == std::string::npos || host.find_first_not_of("0123456789", colon + 1) == std::string::npos;
}

_cold bool host_ok_(const std::string& host)
{
    // an address, localhost or the name of this computer: a public name pointed at the LAN (DNS rebinding) refused
    std::string name = cluster::lower(host.substr(0, host.rfind(':') == std::string::npos ? host.size() : host.rfind(':')));
    in_addr address{};
    if (::inet_pton(AF_INET, name.c_str(), &address) == 1) return true;
    std::array<char, 256> own{};
    (void)::gethostname(own.data(), own.size() - 1);
    const std::string me = cluster::lower(own.data());
    return name == "localhost" || (!me.empty() && (name == me || name == me + ".local" || name == me + ".lan" || name == me + ".home"));
}

} // namespace end
