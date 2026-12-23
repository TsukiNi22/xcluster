/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Io.cpp

File Description:
##  The web access: a connection read and written
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/session/Attachments.hpp"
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

namespace cluster::web_detail { // namespace start

_cold std::int64_t now_ms_(void)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); // a date: the devices keep it
}

_cold std::string safe_filename_(const std::string& name)
{
    // in a header: printable ASCII only, no quote (a name made by an agent: no header injected)
    std::string out;
    for (const char c: name)
        out += (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') ? c : '_';
    return out.empty() ? std::string("file") : out;
}

_cold std::string url_decode_(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') out += ' ';
        else if (text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])) && std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
            out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

_cold ssize_t conn_read_(Conn& conn, char* data, const std::size_t size)
{
    #ifdef CLUSTER_TLS
        if (conn.ssl != nullptr) return ::SSL_read(conn.ssl, data, static_cast<int>(size));
    #endif
    return ::recv(conn.fd, data, size, 0);
}

_cold bool send_all_(Conn& conn, const std::string& data)
{
    std::size_t sent = 0;
    while (sent < data.size()) {
        ssize_t size = 0;
        #ifdef CLUSTER_TLS
            if (conn.ssl != nullptr) size = ::SSL_write(conn.ssl, data.data() + sent, static_cast<int>(data.size() - sent));
            else size = ::send(conn.fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        #else
            size = ::send(conn.fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        #endif
        if (size <= 0) return false;
        sent += static_cast<std::size_t>(size);
    }
    return true;
}

_cold bool read_request_(Conn& conn, Request& request, const std::function<bool(const Request&)>& device, bool* stranger)
{
    // One request: its headers (16 KB at most, 10 s), its body (Content-Length: 1 MB, a recording 16 MB; 60 s and more by its size for a device
    // connected, the 10 s of its headers for a stranger's few KB); the socket reads time out by themselves (SO_RCVTIMEO)
    std::array<char, 16384> chunk{};
    std::string data;
    std::int64_t end = now_ms_() + 10000;
    std::size_t head = std::string::npos;
    std::size_t length = 0;

    while (true) {
        if (head == std::string::npos && (head = data.find("\r\n\r\n")) != std::string::npos) {
            std::istringstream lines(data.substr(0, head));
            std::string line;
            std::getline(lines, line);
            std::istringstream first(line);
            std::string target;
            first >> request.method >> target;
            const std::size_t mark = target.find('?');
            request.path = target.substr(0, mark);
            if (mark != std::string::npos)
                for (const std::string& pair: cluster::split(target.substr(mark + 1), '&')) {
                    const std::size_t equal = pair.find('=');
                    if (equal != std::string::npos) request.query[url_decode_(pair.substr(0, equal))] = url_decode_(pair.substr(equal + 1));
                }
            while (std::getline(lines, line)) {
                const std::size_t colon = line.find(':');
                if (colon != std::string::npos) request.headers[cluster::lower(cluster::trim(line.substr(0, colon)))] = cluster::trim(line.substr(colon + 1));
            }
            try {
                length = request.headers.contains("content-length") ? std::stoul(request.headers["content-length"]) : 0;
            } catch (const std::exception&) {
                return false;
            }
            if (length > (request.path == "/api/listen" ? 16000000U : request.path == "/api/attach" ? attach_cap_.load() + 8192U : 1000000U)) return false;
            // a big body (a recording, a prompt, a file): a device connected only (its real cookies, never made up ones, read before its body is); a stranger: a few KB, 10 s
            if (length > 4096 && !device(request)) {
                if (stranger != nullptr) *stranger = true;
                return false;
            }
            if (length > 4096) end = now_ms_() + 60000 + static_cast<std::int64_t>(length / 32); // from a phone on a slow link: 32 KB/s at least, its time accordingly
        }
        if (head != std::string::npos && data.size() >= head + 4 + length) {
            request.body = data.substr(head + 4, length);
            return !request.method.empty();
        }
        if (head == std::string::npos && data.size() > 16384) return false;
        if (now_ms_() > end) return false;
        const ssize_t size = conn_read_(conn, chunk.data(), chunk.size());
        if (size <= 0) return false;
        data.append(chunk.data(), static_cast<std::size_t>(size));
    }
}

/* the WebSocket of the terminal page: its socket non-blocking, read and written by one thread (a TLS connection
   never by two) */
_cold ssize_t conn_read_now_(Conn& conn, char* data, const std::size_t size)
{
    // what is there: n bytes, 0 nothing now, -1 closed / an error
    #ifdef CLUSTER_TLS
        if (conn.ssl != nullptr) {
            const int got = ::SSL_read(conn.ssl, data, static_cast<int>(size));
            if (got > 0) return got;
            const int error = ::SSL_get_error(conn.ssl, got);
            return error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE ? 0 : -1;
        }
    #endif
    const ssize_t got = ::recv(conn.fd, data, size, MSG_DONTWAIT);
    if (got > 0) return got;
    return got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
}

_cold bool conn_pending_(Conn& conn)
{
    // TLS: bytes already decrypted, the socket itself empty
    #ifdef CLUSTER_TLS
        if (conn.ssl != nullptr) return ::SSL_pending(conn.ssl) > 0;
    #endif
    (void)conn;
    return false;
}

_cold bool conn_write_now_(Conn& conn, const std::string& data)
{
    // all of it, waiting while the socket is full (5 s at most: a page that reads nothing is dropped)
    const std::int64_t end = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 5000;
    std::size_t sent = 0;
    while (sent < data.size()) {
        ssize_t size = 0;
        bool wait = false;
        bool written = false;   // by TLS
        #ifdef CLUSTER_TLS
            if (conn.ssl != nullptr) {
                written = true;
                size = ::SSL_write(conn.ssl, data.data() + sent, static_cast<int>(data.size() - sent));
                if (size <= 0) {
                    const int error = ::SSL_get_error(conn.ssl, static_cast<int>(size));
                    if (error != SSL_ERROR_WANT_WRITE && error != SSL_ERROR_WANT_READ) return false;
                    wait = true;
                }
            }
        #endif
        if (!written) {
            size = ::send(conn.fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL | MSG_DONTWAIT);
            if (size < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
            wait = size < 0;
        }
        if (wait) {
            if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() > end) return false;
            pollfd room{conn.fd, POLLOUT | POLLIN, 0};
            (void)::poll(&room, 1, 50);
            continue;
        }
        sent += static_cast<std::size_t>(size);
    }
    return true;
}

_cold bool ws_send_(Conn& conn, const int opcode, const std::string& payload)
{
    // one frame of the server (final, never masked)
    std::string frame(1, static_cast<char>(0x80 | opcode));
    const std::uint64_t size = payload.size();
    if (size < 126) {
        frame += static_cast<char>(size);
    } else if (size < 65536) {
        frame += static_cast<char>(126);
        frame += static_cast<char>((size >> 8) & 0xFF);
        frame += static_cast<char>(size & 0xFF);
    } else {
        frame += static_cast<char>(127);
        for (int i = 7; i >= 0; --i)
            frame += static_cast<char>((size >> (8 * i)) & 0xFF);
    }
    return conn_write_now_(conn, frame + payload);
}

_cold void respond_(Conn& conn, const int code, const std::string& type, const std::string& body, const std::string& extra)
{
    static const std::map<int, std::string> reasons = {{200, "OK"}, {202, "Accepted"}, {301, "Moved Permanently"}, {302, "Found"}, {400, "Bad Request"}, {401, "Unauthorized"}, {403, "Forbidden"},
        {404, "Not Found"}, {405, "Method Not Allowed"}, {413, "Content Too Large"}, {415, "Unsupported Media Type"}, {423, "Locked"}, {429, "Too Many Requests"}, {500, "Internal Server Error"},
        {501, "Not Implemented"}};
    const std::string reason = reasons.contains(code) ? reasons.at(code) : "Error";
    (void)send_all_(conn, "HTTP/1.1 " + std::to_string(code) + " " + reason + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size())
        + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
        + (hsts_on_ ? "Strict-Transport-Security: max-age=31536000\r\n" : "") + extra
        + "Connection: close\r\n\r\n" + body);
}

_cold void respond_file_(Conn& conn, const std::filesystem::path& path, const std::string& type, const std::string& extra)
{
    // a file sent as it is read: never a whole file in memory per request (512 MB, an app, several devices at once)
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    std::ifstream in(path, std::ios::binary);
    if (error || !in) {
        respond_(conn, 404, "text/plain", "no such file\n");
        return;
    }
    if (!send_all_(conn, "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(size)
        + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
        + (hsts_on_ ? "Strict-Transport-Security: max-age=31536000\r\n" : "") + extra + "Connection: close\r\n\r\n")) return;
    std::string chunk(1024 * 1024, '\0');
    for (std::uintmax_t left = size; left > 0;) {
        in.read(chunk.data(), static_cast<std::streamsize>(std::min<std::uintmax_t>(left, chunk.size())));
        const std::streamsize got = in.gcount();
        if (got <= 0 || !send_all_(conn, chunk.substr(0, static_cast<std::size_t>(got)))) return; // shorter than told: the connection closed says it
        left -= static_cast<std::uintmax_t>(got);
    }
}

_cold void json_(Conn& conn, const int code, const cluster::Json& body, const std::string& extra)
{
    respond_(conn, code, "application/json; charset=utf-8", body.dump(-1, ' ', false, cluster::Json::error_handler_t::replace), extra);
}

} // namespace end
