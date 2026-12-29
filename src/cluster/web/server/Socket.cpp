/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file Socket.cpp

File Description:
##  The web access: the WebSocket: the state of the sessions sent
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
#include "cluster/ui/Background.hpp"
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

_cold int tty_size_(const cluster::Json& json, const char* key, const int fallback)
{
    // a number of the page, its default for anything else (never an exception out of the loop of its WebSocket); the terminal clamps it to what it takes
    if (!json.is_object() || !json.contains(key) || !json[key].is_number()) return fallback;
    return static_cast<int>(std::clamp(json[key].get<double>(), 0.0, 1000.0));
}

_cold std::string kind_name_(const cluster::EntryKind kind)
{
    switch (kind) {
        case cluster::EntryKind::User: return "user";
        case cluster::EntryKind::Assistant: return "assistant";
        case cluster::EntryKind::Thinking: return "thinking";
        case cluster::EntryKind::Tool: return "tool";
        case cluster::EntryKind::ToolResult: return "tool_result";
        case cluster::EntryKind::System: return "system";
        case cluster::EntryKind::Display: return "display";
        default: return "error";
    }
}

_cold cluster::Json light_display_(const cluster::Json& display)
{
    // its pictures left out (asked once by the page: /api/display), the rest whole
    cluster::Json light = display;
    for (const char* heavy: {"data", "svg", "png", "data_left", "svg_left", "png_left"}) // "_left": in the log of its session
        if (light.erase(heavy) > 0) light["heavy"] = true;
    if (light.contains("files") && light["files"].is_array())
        for (cluster::Json& f: light["files"])
            if (f.is_object() && f.erase("preview") + f.erase("preview_left") > 0) light["heavy"] = true;
    light.erase("left_in");
    light.erase("left_at");
    return light;
}

_cold cluster::Json sent_json_(const cluster::Config& config, const cluster::Entry& e, const std::size_t index)
{
    // a prompt sent as it was written: its pictures and long pastes as their labels ([Image #N], [Pasted text #N +L lines]), each a part the
    // page links (its bytes in the text, its picture or what was pasted), its pastes left inline as "paste:a-b" of that text
    const cluster::SentShown sent = cluster::sent_shown(e.text, e.tool, {}, config.pasteLines, config.pasteChars);
    std::size_t room = std::min<std::size_t>(sent.text.size(), 30000); // shown here, never cut inside a character
    while (room < sent.text.size() && room > 0 && (static_cast<unsigned char>(sent.text[room]) & 0xC0U) == 0x80U)
        --room;
    const std::string more = "\n[... the rest is not shown here: the whole prompt was sent]";
    std::string pastes;
    for (std::size_t at = 0; at < sent.text.size() && at < room;) {
        std::size_t end = at;
        while (end < sent.text.size() && end < room && (sent.marks[end] == 2) == (sent.marks[at] == 2))
            ++end;
        if (sent.marks[at] == 2) pastes += (pastes.empty() ? "paste:" : ",") + std::to_string(at) + "-" + std::to_string(end);
        at = end;
    }
    cluster::Json parts = cluster::Json::array();
    for (const cluster::SentPart& part: sent.parts) {
        if (part.end > room) break;
        cluster::Json item = {{"start", part.start}, {"end", part.end}, {"label", part.label}};
        if (part.path.empty()) item["text"] = cluster::head_utf8(part.text, 30000);
        else item["path"] = part.path;
        parts.push_back(std::move(item));
    }
    return {{"kind", "user"}, {"text", sent.text.size() > room ? sent.text.substr(0, room) + more : sent.text}, {"tool", pastes}, {"parts", parts},
        {"time", e.time}, {"index", index}, {"origin", cluster::prompt_origin(e.origin, e.text)}}; // user | mcp | task | schedule
}

_cold cluster::Json path_refs_(const cluster::Snapshot& snap, const std::size_t start)
{
    // the files and folders its answers and notices name (as written: their path, a picture, a folder); the page links them. Kept 10 s per
    // session and its last entry: the page asks every second
    static std::mutex lock;
    static std::map<std::string, std::tuple<std::string, std::int64_t, cluster::Json>> kept;
    std::vector<std::string> texts;
    for (std::size_t i = start; i < snap.entries.size(); ++i)
        if (snap.entries[i].kind == cluster::EntryKind::Assistant || snap.entries[i].kind == cluster::EntryKind::System || snap.entries[i].kind == cluster::EntryKind::Error)
            texts.push_back(snap.entries[i].text.substr(0, 30000));
    const std::string key = std::to_string(snap.entries.size()) + "/" + std::to_string(start) + "/" + std::to_string(std::hash<std::string>{}(texts.empty() ? "" : texts.back()));
    const std::int64_t now = cluster::now();
    {
        const std::lock_guard<std::mutex> guard(lock);
        const auto it = kept.find(snap.spec.id);
        if (it != kept.end() && std::get<0>(it->second) == key && now - std::get<1>(it->second) < 10) return std::get<2>(it->second);
    }
    cluster::Json refs = texts.empty() ? cluster::Json::object() : cluster::path_refs_json(texts, snap.spec.cwd);
    const std::lock_guard<std::mutex> guard(lock);
    if (kept.size() > 64) kept.clear();
    kept[snap.spec.id] = {key, now, refs};
    return refs;
}

_cold cluster::SessionNames session_names_(cluster::Manager& manager)
{
    // the ids and names of the sessions (s4 written: its current name shown), read again after 2 s
    static std::mutex lock;
    static cluster::SessionNames names;
    static std::int64_t at = -10000;
    const std::lock_guard<std::mutex> guard(lock);
    if (const std::int64_t now = cluster::now_ms(); now - at >= 2000) {
        at = now;
        names = cluster::session_names(manager);
    }
    return names;
}

_cold cluster::Json session_json_(cluster::Manager& manager, const std::string& id, const std::size_t count)
{
    // the session shown: its state, permissions, questions and the last entries of its transcript (count: more as the page scrolls up)
    const std::optional<cluster::Snapshot> snap = manager.snapshot(id);
    if (!snap) return nullptr;
    cluster::Json json = manager.toJson(*snap, false);
    if (snap->state == cluster::State::Working) json["turn"] = cluster::turn_state(*snap); // its step, the tools running, the tokens
    json["work_badge"] = cluster::background_badge(*snap, manager.jobsState(), true); // a counter per kind (the list asked when opened: work)
    json["messages"] = cluster::Json::array();
    const std::size_t start = snap->entries.size() > count ? snap->entries.size() - count : 0;
    json["above"] = start;          // in memory, not sent (a bigger count at its top)
    json["older"] = snap->older;    // in its log only (read again: cmd older)
    const cluster::SessionNames names = session_names_(manager);
    std::vector<std::string> texts;   // its prompts and answers as shown: their ::names linked below
    for (std::size_t i = start; i < snap->entries.size(); ++i) {
        const cluster::Entry& e = snap->entries[i];
        if (e.kind == cluster::EntryKind::Thinking) continue;
        if (e.kind == cluster::EntryKind::Display) {
            // its pictures left out (asked once by the page: /api/display), the rest whole
            cluster::Json light = cluster::json_parse(e.text, nullptr, false);
            if (!light.is_object()) continue;
            light = light_display_(light);
            if (manager.config().languageWeb && light.value("type", std::string()) == "file" && light.contains("files") && light["files"].is_array())
                for (cluster::Json& f: light["files"]) // a report (.md): its translation ready to open ([language] translate_reports)
                    if (f.is_object() && manager.translator().report(f.value("path", std::string()))) f["translated"] = cluster::translated_tag(manager.config().languageTarget, "");
            json["messages"].push_back({{"kind", "display"}, {"text", light.dump(-1, ' ', false, cluster::JSON_LENIENT)}, {"tool", ""}, {"time", e.time}, {"index", i}});
            continue;
        }
        if (e.origin == "warm" || (e.kind == cluster::EntryKind::User && e.text == KEEP_WARM_PROMPT)) { // a keep-warm wake-up: one dim line, its answer not drawn
            if (e.kind == cluster::EntryKind::User) json["messages"].push_back({{"kind", "warm"}, {"text", "♨ kept warm"}, {"tool", ""}, {"time", e.time}, {"index", i}});
            continue;
        }
        if (e.kind == cluster::EntryKind::User) { // its sessions by id or an old name: "::current-name (s4)" (a prompt with pastes: its byte marks kept)
            cluster::Entry shown = e;
            if (e.tool.empty()) shown.text = cluster::session_names_text(e.text, names);
            if (shown.text.find("::") != std::string::npos) texts.push_back(shown.text);
            json["messages"].push_back(sent_json_(manager.config(), shown, i));
            if (const std::string resume = cluster::resume_line(e.text); !resume.empty()) json["messages"].back()["resume"] = resume;
            continue;
        }
        const bool long_text = e.kind == cluster::EntryKind::Assistant;
        std::string text = e.text.size() > (long_text ? 30000 : 600) ? e.text.substr(0, long_text ? 30000 : 600) + " [...]" : e.text;
        if (long_text) text = cluster::session_names_text(text, names);
        if ((long_text || (e.kind == cluster::EntryKind::ToolResult && cluster::answers_result(e.text))) && text.find("::") != std::string::npos) texts.push_back(text);
        json["messages"].push_back({{"kind", kind_name_(e.kind)}, {"text", text}, {"tool", e.tool}, {"time", e.time}, {"index", i}});
        if (long_text) // the translated view: its translation once known (asked meanwhile), tagged
            if (const std::optional<std::string> translated = manager.config().languageWeb ? manager.translator().get(e.text, "answers") : std::nullopt) {
                json["messages"].back()["translated"] = *translated;
                json["messages"].back()["tag"] = cluster::translated_tag(manager.config().languageTarget, manager.translator().engineOf(e.text));
            }
    }
    {
        // the ::names of its prompts, its answers and the answers to its questions that point at a session: their links and the cards shown on hover
        json["session_refs"] = texts.empty() ? cluster::Json::object() : cluster::session_cards_json(manager, texts);
    }
    json["path_refs"] = path_refs_(*snap, start);
    // the pinned item, drawn at the bottom of the view: the display as it is now (its entry index for a picture), or the message
    if (const cluster::Json block = cluster::display_pinned(*snap); block.is_object()) {
        json["pin_block"] = light_display_(block);
        if (snap->spec.pin.value("kind", std::string()) == "display")
            for (std::size_t i = snap->entries.size(); i > 0; --i)
                if (snap->entries[i - 1].kind == cluster::EntryKind::Display && snap->entries[i - 1].text.find("\"id\":\"" + snap->spec.pin.value("id", std::string()) + "\"") != std::string::npos) {
                    json["pin_index"] = i - 1;
                    break;
                }
    }
    return json;
}

} // namespace end

/* the WebSocket of the terminal page */
_cold void cluster::Web::ws_(void* connection, const void* data, const std::string& device, const std::string& peer)
{
    // its upgrade: from the page of this computer only (its Origin: a WebSocket is never stopped by the browser for
    // another site), a WebSocket of version 13; its terminal opened (or kept), then its frames
    cluster::web_detail::Conn& conn = *static_cast<cluster::web_detail::Conn*>(connection);
    const cluster::web_detail::Request& request = *static_cast<const cluster::web_detail::Request*>(data);
    const std::function<std::string(const char*)> header = [&request](const char* name) {
        return request.headers.contains(name) ? request.headers.at(name) : std::string();
    };
    const std::string scheme = this->_tls == nullptr ? "http://" : "https://";
    if (header("origin") != scheme + header("host")) {
        cluster::web_detail::json_(conn, 403, {{"error", "another site"}});
        return;
    }
    if (cluster::lower(header("upgrade")) != "websocket" || cluster::lower(header("connection")).find("upgrade") == std::string::npos
        || header("sec-websocket-version") != "13" || header("sec-websocket-key").size() != 24) {
        cluster::web_detail::json_(conn, 400, {{"error", "a WebSocket (version 13) only"}});
        return;
    }
    #ifndef CLUSTER_TLS
        cluster::web_detail::json_(conn, 501, {{"error", "no WebSocket in this build: the page polls"}});
        (void)device;
        (void)peer;
    #else
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (this->_sockets[device] >= 4) {
                cluster::web_detail::json_(conn, 429, {{"error", "4 terminal pages of this device at once at most"}});
                return;
            }
            ++this->_sockets[device];
        }
        bool upgraded = false;
        try {
            int cols = 120;
            int rows = 36;
            try {
                if (request.query.contains("cols")) cols = std::stoi(request.query.at("cols"));
                if (request.query.contains("rows")) rows = std::stoi(request.query.at("rows"));
            } catch (const std::exception&) {}
            (void)this->_ttys.open(device, cols, rows);
            // Sec-WebSocket-Accept: base64(SHA-1(key + the GUID of RFC 6455))
            const std::string text = header("sec-websocket-key") + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
            std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
            unsigned int size = 0;
            if (::EVP_Digest(text.data(), text.size(), digest.data(), &size, ::EVP_sha1(), nullptr) == 1) {
                const std::string accept = utils::smanip::codec::Base64Codec().encode(std::string(reinterpret_cast<const char*>(digest.data()), size));
                upgraded = cluster::web_detail::send_all_(conn, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
                if (upgraded) this->wsLoop_(connection, device, peer, cluster::web_detail::cookie_(request, "xc_web"));
            }
        } catch (const std::exception& e) {
            // its upgrade done, this connection speaks WebSocket: a close frame (1011), never an HTTP answer in the middle of its frames
            if (upgraded) (void)cluster::web_detail::ws_send_(conn, 0x8, std::string("\x03\xF3", 2));
            else cluster::web_detail::json_(conn, 500, {{"error", e.what()}});
        }
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (--this->_sockets[device] <= 0) this->_sockets.erase(device);
    #endif
}

_cold void cluster::Web::wsLoop_(void* connection, const std::string& device, const std::string& peer, const std::string& token)
{
    // one thread: the keys and the messages of the page read, the frames of its terminal sent (the rows changed, 60
    // fps at most, at once after a quiet time); its device checked every second, the page silent 30 s: closed
    cluster::web_detail::Conn& conn = *static_cast<cluster::web_detail::Conn*>(connection);
    const int flags = ::fcntl(conn.fd, F_GETFL, 0);
    (void)::fcntl(conn.fd, F_SETFL, flags | O_NONBLOCK);
    const std::function<std::int64_t()> now = []() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    // given back however this loop ends, an exception too: its descriptor and its terminal never left behind
    struct Watcher {
        cluster::WebTty& ttys;
        const std::string& device;
        int fd;
        ~Watcher() {this->ttys.unwatch(this->device, this->fd);}
    } watcher{this->_ttys, device, this->_ttys.watch(device)};
    std::vector<std::string> sent;
    bool full = true;
    bool dirty = true;
    std::int64_t dirtySince = now();  // its first output not sent yet
    std::int64_t nextFrame = 0;
    std::int64_t heard = now();
    std::int64_t checked = now();
    std::int64_t pinged = now();
    std::string in;
    std::string message;    // a message in fragments
    int messageOp = 0;
    std::array<char, 16384> chunk{};
    const std::function<void(int, const std::string&)> close = [&conn](const int code, const std::string& why) {
        std::string payload(1, static_cast<char>((code >> 8) & 0xFF));
        payload += static_cast<char>(code & 0xFF);
        payload += why.substr(0, 100);
        (void)cluster::web_detail::ws_send_(conn, 0x8, payload);
    };
    // one message of the page: its keys (binary), {t: resize | ping | full} (text); not of that shape: not one of the page, ignored
    const std::function<bool(int, const std::string&)> handle = [&](const int op, const std::string& payload) {
        if (op == 0x2) {
            this->_ttys.write(device, payload);
            return true;
        }
        const cluster::Json json = cluster::json_parse(payload, nullptr, false);
        if (!json.is_object() || !json.contains("t") || !json["t"].is_string()) return true;
        const std::string type = json["t"].get<std::string>();
        if (type == "resize") {
            this->_ttys.resize(device, cluster::web_detail::tty_size_(json, "cols", 120), cluster::web_detail::tty_size_(json, "rows", 36));
            dirty = true;
        } else if (type == "ping") { // the page measures its latency: answered at once
            const double n = json.contains("n") && json["n"].is_number() ? json["n"].get<double>() : 0.0;
            return cluster::web_detail::ws_send_(conn, 0x1, cluster::Json{{"t", "pong"}, {"n", n}}.dump(-1, ' ', false, cluster::JSON_LENIENT));
        } else if (type == "full") {
            full = true;
            dirty = true;
        }
        return true;
    };
    while (this->_running) {
        // the device still connected (kicked, logged out, banned, another address: closed); seen: kept
        if (now() - checked >= 1000) {
            checked = now();
            bool still = false;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                auto it = this->_access.find(device);
                still = it != this->_access.end() && it->second.device.state == "connected" && !token.empty() && cluster::web_detail::same_secret_(it->second.token, token)
                    && it->second.device.address == peer;
                if (still) it->second.device.seen = cluster::web_detail::now_ms_();
            }
            if (!still) {
                close(4001, "not connected");
                break;
            }
            if (now() - heard > 30000) { // the page gone without a word (its pongs included)
                close(4002, "silent");
                break;
            }
            this->_ttys.touch(device); // the page is there, its screen quiet (no frame to send) or not: its terminal stays
            if (now() - pinged >= 10000) { // a ping of the server: a page in a background tab answers it, throttled or not
                pinged = now();
                if (!cluster::web_detail::ws_send_(conn, 0x9, "")) break;
            }
            if (watcher.fd < 0) watcher.fd = this->_ttys.watch(device); // its terminal opened again elsewhere
        }
        // a frame waiting: sent once the terminal ended its update (at once), 2 ms polls meanwhile
        const int wait = cluster::web_detail::conn_pending_(conn) ? 0 : dirty ? std::max(1, static_cast<int>(std::max<std::int64_t>(0, nextFrame - now()))) : 250;
        std::array<pollfd, 2> fds{pollfd{conn.fd, POLLIN, 0}, pollfd{watcher.fd, POLLIN, 0}};
        (void)::poll(fds.data(), watcher.fd >= 0 ? 2 : 1, wait);
        if (watcher.fd >= 0 && (fds[1].revents & POLLIN) != 0) {
            std::uint64_t count = 0;
            (void)!::read(watcher.fd, &count, sizeof(count));
            if (!dirty) dirtySince = now();
            dirty = true;
        }
        if ((fds[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0 || cluster::web_detail::conn_pending_(conn)) {
            bool gone = false;
            while (true) {
                const ssize_t got = cluster::web_detail::conn_read_now_(conn, chunk.data(), chunk.size());
                if (got < 0) gone = true;
                if (got <= 0) break;
                in.append(chunk.data(), static_cast<std::size_t>(got));
                if (in.size() > 2000000) break; // its frames handled first (1 MB each at most: a big paste, never the connection closed), the rest read after
            }
            // its frames: masked (a page), 1 MB at most, no extension bit
            bool stop = gone;
            while (!stop && in.size() >= 2) {
                const unsigned char b0 = static_cast<unsigned char>(in[0]);
                const unsigned char b1 = static_cast<unsigned char>(in[1]);
                const bool fin = (b0 & 0x80) != 0;
                const int op = b0 & 0x0F;
                std::uint64_t length = b1 & 0x7F;
                std::size_t at = 2;
                if ((b0 & 0x70) != 0 || (b1 & 0x80) == 0) {
                    close(1002, "protocol");
                    stop = true;
                    break;
                }
                if (length == 126) {
                    if (in.size() < 4) break;
                    length = (static_cast<std::uint64_t>(static_cast<unsigned char>(in[2])) << 8) | static_cast<unsigned char>(in[3]);
                    at = 4;
                } else if (length == 127) {
                    if (in.size() < 10) break;
                    length = 0;
                    for (std::size_t i = 2; i < 10; ++i)
                        length = (length << 8) | static_cast<unsigned char>(in[i]);
                    at = 10;
                }
                if (length > 1000000 || message.size() + length > 1000000) {
                    close(1009, "too big");
                    stop = true;
                    break;
                }
                if (in.size() < at + 4 + length) break;
                std::string payload = in.substr(at + 4, static_cast<std::size_t>(length));
                for (std::size_t i = 0; i < payload.size(); ++i)
                    payload[i] = static_cast<char>(payload[i] ^ in[at + (i % 4)]);
                in.erase(0, at + 4 + static_cast<std::size_t>(length));
                heard = now();
                if (op == 0x8) { // closed by the page
                    close(1000, "bye");
                    stop = true;
                } else if (op == 0x9) {
                    stop = !cluster::web_detail::ws_send_(conn, 0xA, payload);
                } else if (op == 0xA) { // the pong of our ping: heard (above), nothing else
                } else if (op == 0x0) { // the next fragment
                    message += payload;
                    if (fin) {
                        stop = !handle(messageOp, message);
                        message.clear();
                    }
                } else if (op == 0x1 || op == 0x2) {
                    if (fin) {
                        stop = !handle(op, payload);
                    } else {
                        messageOp = op;
                        message = payload;
                    }
                }
            }
            if (stop) break;
        }
        // the screen whole (its update ended) or waited 50 ms; 4 ms between two frames at least (250 / s)
        if (dirty && now() >= nextFrame && (this->_ttys.settled(device) || now() - dirtySince > 50)) {
            const cluster::Json frame = this->_ttys.frame(device, sent, full);
            full = false;
            dirty = false;
            nextFrame = now() + 4;
            if (!frame.is_null()) {
                if (!cluster::web_detail::ws_send_(conn, 0x1, frame.dump(-1, ' ', false, cluster::Json::error_handler_t::replace))) break;
                if (!frame.value("alive", true)) { // the terminal quit: told, closed
                    close(1000, "the terminal quit");
                    break;
                }
            }
        }
    }
}
