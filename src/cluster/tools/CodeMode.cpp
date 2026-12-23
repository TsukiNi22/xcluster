/**************************************************************\
 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 02/12/2026 by @author Tsukini

File Name:
##  @file CodeMode.cpp

File Description:
##  The code mode of the MCP of the global session: the profile of its calls and the rules learned from it, the script runner
##  (a Python prelude: xc, call, pmap, tools, a small MCP client for the custom servers) and the search of the tools
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>

/* project */
#include "cluster/tools/CodeMode.hpp"
#include "cluster/base/Tools.hpp"

/* type */
#include <algorithm>
#include <unistd.h>
#include <sstream>
#include <atomic>
#include <chrono>
#include <vector>
#include <map>
#include <set>

namespace {

// a script reads results and prints a digest: a direct call costs its result and a turn of the model (~150 tokens), a script its
// code and what it prints
constexpr std::int64_t TURN_COST = 150;
constexpr std::size_t WINDOW = 40;          // the last turns that used the tools
constexpr int SETTLE = 8;                   // turns before auto decides again
constexpr std::size_t LEARNED = 10;         // tools kept direct from use, at most

// the tools always direct in code mode: a question to the user, the sessions driven one at a time
const std::set<std::string> BASE = {"ask", "session_send", "session_spawn", "session_status", "session_wait", "notify"};

// the helpers of a script: xcluster's tools through `xcluster mcp-call`, the custom servers through a small MCP client (stdio, HTTP)
constexpr const char* PRELUDE = R"PY(import atexit, json, os, subprocess, sys, threading, time, urllib.request
from concurrent.futures import ThreadPoolExecutor

sys.stderr = sys.stdout
_EXE, _STATS_FILE = sys.argv[1], sys.argv[2]
_SERVERS = json.loads(os.environ.get("XCLUSTER_CODE_SERVERS") or "{}")
_STATS = {"calls": 0, "tokens": 0, "servers": {}, "tools": {}}
_LOCK = threading.Lock()
_START = threading.Lock()
_CLIENTS = {}

class ToolError(Exception):
    """A tool that failed: .server, .tool, .message."""

    def __init__(self, server, tool, message):
        super().__init__(f"{server}.{tool}: {message}")
        self.server, self.tool, self.message = server, tool, message

def _count(server, tool, text):
    with _LOCK:
        size = len(text) // 4
        _STATS["calls"] += 1
        _STATS["tokens"] += size
        one = _STATS["servers"].setdefault(server, {"calls": 0, "tokens": 0})
        one["calls"] += 1
        one["tokens"] += size
        sized = _STATS["tools"].setdefault(f"{server}.{tool}", [0, 0])
        sized[0] += 1
        sized[1] += size

def _decode(text):
    try:
        return json.loads(text)
    except ValueError:
        return text

def xc(tool, **args):
    """A tool of xcluster: its whole answer as data (dict, list or str)."""
    done = subprocess.run([_EXE, "mcp-call", tool], input=json.dumps(args), capture_output=True, text=True, timeout=900)
    try:
        result = json.loads(done.stdout)
    except ValueError:
        raise ToolError("xcluster", tool, (done.stdout + done.stderr).strip()[:500] or "no answer") from None
    text = "\n".join(block.get("text", "") for block in result.get("content", [])[:1])
    _count("xcluster", tool, text)
    if result.get("isError"):
        raise ToolError("xcluster", tool, text)
    return _decode(text)

class _Stdio:
    def __init__(self, name, spec):
        env = dict(os.environ)
        env.update(spec.get("env") or {})
        self.name, self.n, self.lock = name, 0, threading.Lock()
        self.proc = subprocess.Popen([spec["command"], *spec.get("args", [])], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, env=env, text=True, bufsize=1)
        self.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "xcluster-code", "version": "1"}})
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})

    def send(self, message):
        self.proc.stdin.write(json.dumps(message) + "\n")
        self.proc.stdin.flush()

    def request(self, method, params):
        with self.lock:
            self.n += 1
            self.send({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params})
            while True:
                line = self.proc.stdout.readline()
                if not line:
                    raise ToolError(self.name, method, "the server ended")
                try:
                    message = json.loads(line)
                except ValueError:
                    continue
                if "method" in message and "id" in message:  # a request of the server (sampling, roots): not here
                    self.send({"jsonrpc": "2.0", "id": message["id"], "error": {"code": -32601, "message": "not supported"}})
                elif message.get("id") == self.n:
                    if "error" in message:
                        raise ToolError(self.name, method, str(message["error"].get("message", message["error"])))
                    return message.get("result", {})

    def close(self):
        try:
            self.proc.stdin.close()
            self.proc.wait(2)
        except Exception:
            self.proc.kill()

class _Http:
    def __init__(self, name, spec):
        self.name, self.url, self.session, self.n = name, spec["url"], None, 0
        self.headers = dict(spec.get("headers") or {})
        self.lock = threading.Lock()
        self.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "xcluster-code", "version": "1"}})
        self.post({"jsonrpc": "2.0", "method": "notifications/initialized"})

    def post(self, message):
        headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream", **self.headers}
        if self.session:
            headers["Mcp-Session-Id"] = self.session
        request = urllib.request.Request(self.url, data=json.dumps(message).encode(), headers=headers, method="POST")
        with urllib.request.urlopen(request, timeout=300) as answer:
            self.session = answer.headers.get("Mcp-Session-Id") or self.session
            kind = answer.headers.get("Content-Type", "")
            body = answer.read().decode("utf-8", "replace")
        if "text/event-stream" in kind:
            return [json.loads(line[5:]) for line in body.splitlines() if line.startswith("data:") and line[5:].strip()]
        return [json.loads(body)] if body.strip() else []

    def request(self, method, params):
        with self.lock:
            self.n += 1
            n = self.n
        for message in self.post({"jsonrpc": "2.0", "id": n, "method": method, "params": params}):
            if isinstance(message, dict) and message.get("id") == n:
                if "error" in message:
                    raise ToolError(self.name, method, str(message["error"].get("message", message["error"])))
                return message.get("result", {})
        raise ToolError(self.name, method, "no answer")

    def close(self):
        pass

def _client(server):
    with _START:
        if server not in _CLIENTS:
            spec = _SERVERS.get(server)
            if spec is None:
                raise ToolError(server, "", "no such server here (" + ", ".join(["xcluster", *_SERVERS]) + ")")
            _CLIENTS[server] = (_Http if spec.get("type") == "http" else _Stdio)(server, spec)
        return _CLIENTS[server]

def call(server, tool, **args):
    """A tool of a server ("xcluster" or a custom one): its answer as data."""
    if server == "xcluster":
        return xc(tool, **args)
    result = _client(server).request("tools/call", {"name": tool, "arguments": args})
    text = "\n".join(block.get("text", "") for block in result.get("content", []) if block.get("type") == "text")
    _count(server, tool, text)
    if result.get("isError"):
        raise ToolError(server, tool, text)
    if result.get("structuredContent") is not None:
        return result["structuredContent"]
    return _decode(text)

def tools(server="xcluster"):
    """The tool definitions of a server: name, description, inputSchema."""
    if server == "xcluster":
        return json.loads(subprocess.run([_EXE, "mcp-call", ":list"], capture_output=True, text=True, timeout=60).stdout or "[]")
    return _client(server).request("tools/list", {}).get("tools", [])

def pmap(server, tool, items, limit=8):
    """One call per item (a dict of arguments), in parallel: one result each, a ToolError in place of each failed one."""
    def one(args):
        try:
            return call(server, tool, **args)
        except ToolError as error:
            return error
        except Exception as error:
            return ToolError(server, tool, str(error))
    with ThreadPoolExecutor(max_workers=max(1, min(int(limit), 16))) as pool:
        return list(pool.map(one, items))

def ok(results):
    return [result for result in results if not isinstance(result, ToolError)]

def failed(results):
    return [result for result in results if isinstance(result, ToolError)]

@atexit.register
def _end():
    for client in list(_CLIENTS.values()):
        client.close()
    with open(_STATS_FILE, "w", encoding="utf-8") as file:
        json.dump(_STATS, file)

if sys.argv[3] == "--list":
    try:
        print(json.dumps(tools(sys.argv[4])))
    except Exception as error:
        print(json.dumps({"error": str(error)}))
else:
    with open(sys.argv[3], encoding="utf-8") as source:
        code = compile(source.read(), "<script>", "exec")
    del source
    exec(code, {**{name: value for name, value in globals().items() if not name.startswith("_")}, "__builtins__": __builtins__, "__name__": "__main__"})
)PY";

// a counter of the batch or the profile (missing: 0)
std::int64_t n_(const cluster::Json& object, const char* key)
{
    const auto it = object.find(key);
    return it != object.end() && it->is_number() ? it->get<std::int64_t>() : 0;
}

void add_(cluster::Json& object, const char* key, const std::int64_t value) {object[key] = n_(object, key) + value;}

// what scripts saved: what they read, the turns they spared, less their code and what they printed
std::int64_t saved_(const cluster::Json& scripts) {return n_(scripts, "tokens") + TURN_COST * (n_(scripts, "calls") - n_(scripts, "n")) - n_(scripts, "printed") - n_(scripts, "script");}

// a custom server whose scripts made single small calls (5 scripts at least): code mode costs more than it saves there
bool quiet_(const cluster::Json& kept) {return n_(kept, "scripts") >= 5 && n_(kept, "calls") * 2 < n_(kept, "scripts") * 3 && n_(kept, "tokens") < 1000 * std::max<std::int64_t>(1, n_(kept, "calls"));}

// the prelude written where the scripts run, again when it changed
std::filesystem::path prelude_(void)
{
    const std::filesystem::path path = cluster::runtime_dir() / "code-prelude.py";
    std::error_code error;
    if (std::filesystem::file_size(path, error) != std::char_traits<char>::length(PRELUDE) || error) cluster::write_text(path, PRELUDE);
    return path;
}

// the first sentence of a description
std::string sentence_(const std::string& text)
{
    const std::size_t end = text.find(". ");
    return cluster::one_line(end == std::string::npos ? text : text.substr(0, end), 150);
}

std::string lower_(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    return text;
}

} // namespace

/* profile */
_cold void cluster::CodeMode::load(const std::filesystem::path& file)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_file = file;
    const std::optional<cluster::Json> data = cluster::read_json(file);
    this->_data = data && data->is_object() ? *data : cluster::Json::object();
}

_cold void cluster::CodeMode::record(const cluster::Json& event)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::string tool = event.value("tool", std::string());
    if (tool.empty()) return;
    if (tool == "execute") {
        // a script: what it read and printed, by server and tool (the sizes help search_tools)
        cluster::Json one = {{"n", 1}, {"calls", n_(event, "calls")}, {"tokens", n_(event, "tokens")}, {"printed", n_(event, "printed")}, {"script", n_(event, "script")}};
        for (const char* scope: {"scripts", "total"})
            for (const auto &[key, value]: one.items())
                add_(this->_data[scope], key.c_str(), value.get<std::int64_t>());
        add_(this->_open, "scripts", 1);
        const cluster::Json eachServer = event.value("servers", cluster::Json::object()); // kept: items() of a temporary would dangle
        for (const auto &[server, used]: eachServer.items()) {
            cluster::Json& kept = this->_data["servers"][server];
            add_(kept, "scripts", 1);
            add_(kept, "calls", n_(used, "calls"));
            add_(kept, "tokens", n_(used, "tokens"));
        }
        const cluster::Json eachName = event.value("tools", cluster::Json::object()); // kept: items() of a temporary would dangle
        for (const auto &[name, sized]: eachName.items())
            if (sized.is_array() && sized.size() == 2 && name.starts_with("xcluster.")) {
                cluster::Json& kept = this->_data["sizes"][name.substr(9)];
                add_(kept, "n", sized[0].get<std::int64_t>());
                add_(kept, "t", sized[1].get<std::int64_t>());
            }
        return;
    }
    const std::int64_t tokens = n_(event, "tokens");
    add_(this->_open, "calls", 1);
    add_(this->_open, "tokens", tokens);
    this->_open["biggest"] = std::max(n_(this->_open, "biggest"), tokens);
    add_(this->_open["tools"][tool], "n", 1);
    add_(this->_open["tools"][tool], "t", tokens);
    add_(this->_data["sizes"][tool], "n", 1);
    add_(this->_data["sizes"][tool], "t", tokens);
}

_cold void cluster::CodeMode::close(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (n_(this->_open, "calls") == 0 && n_(this->_open, "scripts") == 0) return;
    cluster::Json batch = std::exchange(this->_open, cluster::Json::object());
    batch["mode"] = this->_data.value("auto", std::string("direct"));
    // the tools: how often, how big, how often the only call of their turn (a tool called alone and small stays direct)
    const bool alone = n_(batch, "calls") == 1;
    const cluster::Json eachTool = batch.value("tools", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[tool, used]: eachTool.items()) {
        cluster::Json& kept = this->_data["tools"][tool];
        add_(kept, "n", n_(used, "n"));
        add_(kept, "t", n_(used, "t"));
        add_(kept, "turns", 1);
        if (alone) add_(kept, "alone", 1);
    }
    batch.erase("tools");
    // an old habit fades: past 400 calls of a tool, every count halved
    bool old = false;
    for (const auto &[tool, kept]: this->_data["tools"].items())
        old = old || n_(kept, "n") > 400;
    if (old)
        for (auto &[tool, kept]: this->_data["tools"].items())
            for (const char* key: {"n", "t", "turns", "alone"})
                kept[key] = n_(kept, key) / 2;
    cluster::Json& window = this->_data["window"];
    if (!window.is_array()) window = cluster::Json::array();
    window.push_back(batch);
    while (window.size() > WINDOW)
        window.erase(window.begin());
    add_(this->_data, "since", 1);
    this->decide_();
    this->save_();
}

_cold void cluster::CodeMode::decide_(void)
{
    // auto: turned on when the turns made directly would have cost less as scripts (3+ calls or a big answer each: a quarter of what
    // they read, 3k tokens at least); off again when the scripts save less than a tenth of what they read, or are not used
    const std::int64_t since = n_(this->_data, "since");
    if (since < SETTLE) return;
    if (this->_data.value("auto", std::string("direct")) == "direct") {
        std::int64_t turns = 0;
        std::int64_t heavy = 0;
        std::int64_t spent = 0;
        std::int64_t saving = 0;
        for (const cluster::Json& batch: this->_data["window"]) {
            if (batch.value("mode", std::string()) != "direct" || n_(batch, "calls") == 0) continue;
            const std::int64_t calls = n_(batch, "calls");
            const std::int64_t tokens = n_(batch, "tokens");
            ++turns;
            spent += tokens;
            if (calls < 3 && n_(batch, "biggest") < 4000) continue;
            ++heavy;
            saving += tokens + TURN_COST * (calls - 1) - (350 + std::min(tokens, 500 + tokens / 8));
        }
        if (turns >= SETTLE && saving >= 3000 && saving * 4 >= spent)
            this->switch_("code", std::to_string(heavy) + " of its last " + std::to_string(turns) + " turns with xcluster's tools made 3+ calls or got a big answer: ~"
                + cluster::human_tokens(saving) + " tokens to save with scripts");
        return;
    }
    const cluster::Json scripts = this->_data.value("scripts", cluster::Json::object());
    const std::int64_t made = n_(scripts, "n");
    if (made >= 5 && saved_(scripts) * 10 < n_(scripts, "tokens"))
        this->switch_("direct", "its last " + std::to_string(made) + " scripts saved ~" + cluster::human_tokens(std::max<std::int64_t>(0, saved_(scripts))) + " tokens of ~"
            + cluster::human_tokens(n_(scripts, "tokens")) + " read: not worth it");
    else if (made == 0 && since >= 15)
        this->switch_("direct", std::to_string(since) + " turns in code mode without a script");
}

_cold void cluster::CodeMode::switch_(const std::string& mode, const std::string& reason)
{
    this->_data["auto"] = mode;
    this->_data["reason"] = reason;
    this->_data["since"] = 0;
    this->_data["switched"] = cluster::now();
    this->_data["scripts"] = cluster::Json::object();
    cluster::debug("mcp", "code mode " + std::string(mode == "code" ? "on" : "off") + " (auto): " + reason);
}

_cold void cluster::CodeMode::reset(void)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_data = cluster::Json::object();
    this->_open = cluster::Json::object();
    this->save_();
}

_cold void cluster::CodeMode::save_(void) const
{
    if (this->_file.empty()) return;
    try {
        cluster::write_json(this->_file, this->_data);
    } catch (const utils::exception::IException& e) {
        cluster::debug("mcp", std::string("the code mode profile not written: ") + e.info());
    }
}

_cold cluster::Json cluster::CodeMode::state(const std::string& setting, const bool bypass) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::Json out = {{"setting", setting}, {"mode", "direct"}, {"execute", true}};
    cluster::Json sizes = cluster::Json::object();
    const cluster::Json measured = this->_data.value("sizes", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[tool, sized]: measured.items())
        if (n_(sized, "n") > 0) sizes[tool] = n_(sized, "t") / n_(sized, "n");
    out["sizes"] = sizes;
    // the tools kept direct in code mode: the base, then the ones called alone and small (3 turns at least), the most used first
    std::vector<std::pair<std::int64_t, std::string>> learned;
    const cluster::Json eachTool = this->_data.value("tools", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[tool, kept]: eachTool.items()) {
        const std::int64_t calls = n_(kept, "n");
        const std::int64_t turns = n_(kept, "turns");
        if (!BASE.contains(tool) && tool != "execute" && tool != "search_tools" && turns >= 3 && calls > 0 && n_(kept, "t") / calls <= 800 && n_(kept, "alone") * 2 >= turns)
            learned.emplace_back(calls, tool);
    }
    std::sort(learned.begin(), learned.end(), std::greater<>());
    cluster::Json direct = cluster::Json::array();
    for (const std::string& tool: BASE)
        direct.push_back(tool);
    for (std::size_t i = 0; i < learned.size() && i < LEARNED; ++i)
        direct.push_back(learned[i].second);
    out["direct"] = direct;
    if (setting == "off") {
        out["execute"] = false;
        out["reason"] = "off in the settings";
    } else if (!bypass) {
        out["execute"] = false;
        out["reason"] = "the global session does not run in bypassPermissions: no script runs with your rights";
    } else if (setting == "on") {
        out["mode"] = "code";
        out["reason"] = "on in the settings";
    } else {
        out["mode"] = this->_data.value("auto", std::string("direct"));
        out["reason"] = "auto: " + this->_data.value("reason", std::string("direct until its turns show scripts would save tokens"));
    }
    return out;
}

_cold cluster::Json cluster::CodeMode::report(void) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    cluster::Json out = {{"auto", this->_data.value("auto", std::string("direct"))}, {"reason", this->_data.value("reason", std::string())},
        {"turns_since_switch", n_(this->_data, "since")}};
    const cluster::Json total = this->_data.value("total", cluster::Json::object());
    out["scripts"] = {{"n", n_(total, "n")}, {"calls", n_(total, "calls")}, {"read", n_(total, "tokens")}, {"printed", n_(total, "printed")}, {"saved", saved_(total)}};
    std::int64_t heavy = 0;
    std::int64_t turns = 0;
    for (const cluster::Json& batch: this->_data.value("window", cluster::Json::array())) {
        ++turns;
        if (n_(batch, "calls") >= 3 || n_(batch, "biggest") >= 4000) ++heavy;
    }
    out["window"] = {{"turns", turns}, {"heavy", heavy}};
    std::vector<std::pair<std::int64_t, std::string>> order;
    const cluster::Json eachTool = this->_data.value("tools", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[tool, kept]: eachTool.items())
        order.emplace_back(n_(kept, "t"), tool);
    std::sort(order.begin(), order.end(), std::greater<>());
    cluster::Json tools = cluster::Json::array();
    for (std::size_t i = 0; i < order.size() && i < 15; ++i) {
        const cluster::Json& kept = this->_data["tools"][order[i].second];
        const std::int64_t calls = std::max<std::int64_t>(1, n_(kept, "n"));
        tools.push_back({{"tool", order[i].second}, {"calls", n_(kept, "n")}, {"avg", n_(kept, "t") / calls}, {"alone", n_(kept, "turns") > 0 ? n_(kept, "alone") * 100 / n_(kept, "turns") : 0}});
    }
    out["tools"] = tools;
    cluster::Json servers = cluster::Json::object();
    const cluster::Json eachServer = this->_data.value("servers", cluster::Json::object()); // kept: items() of a temporary would dangle
    for (const auto &[server, kept]: eachServer.items())
        servers[server] = {{"scripts", n_(kept, "scripts")}, {"calls", n_(kept, "calls")}, {"tokens", n_(kept, "tokens")}, {"direct", quiet_(kept)}};
    out["servers"] = servers;
    return out;
}

_cold std::string cluster::CodeMode::brief(const std::string& setting) const
{
    const cluster::Json r = this->report();
    std::string text = setting + " · " + (setting == "on" ? std::string("code mode") : setting == "off" ? std::string("direct") : r.value("auto", std::string("direct")) == "code" ? std::string("code mode (learned)") : std::string("direct (learned)"));
    if (r["scripts"].value("n", 0) > 0) text += " · " + std::to_string(r["scripts"].value("n", 0)) + " scripts saved ~" + cluster::human_tokens(std::max<std::int64_t>(0, r["scripts"].value("saved", std::int64_t{0}))) + " tokens";
    if (r["window"].value("turns", 0) > 0) text += " · " + std::to_string(r["window"].value("heavy", 0)) + "/" + std::to_string(r["window"].value("turns", 0)) + " heavy turns";
    return text;
}

_cold bool cluster::CodeMode::serverDirect(const std::string& server) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_data.contains("servers") && this->_data["servers"].contains(server) && quiet_(this->_data["servers"][server]);
}

/* runner */
_cold cluster::Json cluster::code_execute(const std::string& script, const int timeout, const cluster::Json& servers)
{
    (void)servers; // reached through XCLUSTER_CODE_SERVERS, given to this process by its MCP config
    if (!cluster::has_command("python3")) return {{"output", "python3 is not installed: no script runs here"}, {"code", 127}};
    static std::atomic<std::uint64_t> counter{0};
    const std::string tag = std::to_string(::getpid()) + "-" + std::to_string(++counter);
    const std::filesystem::path source = cluster::private_temp("code-" + tag + ".py");
    const std::filesystem::path stats = cluster::private_temp("code-" + tag + ".json");
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    cluster::Captured done;
    try {
        cluster::write_text(source, script);
        done = cluster::capture_big({"python3", "-I", prelude_().string(), cluster::self_exe().string(), stats.string(), source.string()}, timeout, 400000, [](std::size_t) {});
    } catch (const utils::exception::IException& e) {
        done.out = e.info();
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const cluster::Json counted = cluster::read_json(stats).value_or(cluster::Json::object());
    std::error_code error;
    std::filesystem::remove(source, error);
    std::filesystem::remove(stats, error);
    return {{"output", done.out}, {"code", done.code}, {"calls", counted.value("calls", 0)}, {"tokens", counted.value("tokens", std::int64_t{0})},
        {"servers", counted.value("servers", cluster::Json::object())}, {"tools", counted.value("tools", cluster::Json::object())}, {"seconds", seconds}};
}

_cold cluster::Json cluster::code_server_tools(const std::string& server, std::string& error)
{
    // asked once per server for the life of this process
    static std::mutex mutex;
    static std::map<std::string, cluster::Json> known;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (known.contains(server)) return known[server];
    }
    if (!cluster::has_command("python3")) {
        error = "python3 is not installed";
        return cluster::Json::array();
    }
    const std::filesystem::path stats = cluster::private_temp("code-list-" + std::to_string(::getpid()) + ".json");
    cluster::Captured done;
    try {
        done = cluster::capture({"python3", "-I", prelude_().string(), cluster::self_exe().string(), stats.string(), "--list", server}, "", 60);
    } catch (const utils::exception::IException& e) {
        error = e.info();
        return cluster::Json::array();
    }
    std::error_code removed;
    std::filesystem::remove(stats, removed);
    cluster::Json tools;
    try {
        tools = cluster::json_parse(done.out);
    } catch (const cluster::Json::exception&) {
        error = cluster::one_line(done.out, 300);
        return cluster::Json::array();
    }
    if (!tools.is_array()) {
        error = tools.is_object() ? tools.value("error", std::string("no tool list")) : std::string("no tool list");
        return cluster::Json::array();
    }
    std::lock_guard<std::mutex> lock(mutex);
    known[server] = tools;
    return tools;
}

_cold std::string cluster::code_search(const cluster::Json& arguments, const cluster::Json& state, const cluster::Json& tools, const cluster::Json& servers)
{
    std::vector<std::string> words;
    std::istringstream query(lower_(arguments.value("query", std::string())));
    for (std::string word; query >> word;)
        words.push_back(word);
    const std::string only = arguments.value("server", std::string());
    const bool detail = arguments.value("detail", false) == true;
    const cluster::Json direct = state.value("direct", cluster::Json::array());
    const cluster::Json sizes = state.value("sizes", cluster::Json::object());
    std::ostringstream out;
    out << "code mode: " << (state.value("mode", std::string()) == "code" ? "on" : "off") << " (" << state.value("reason", std::string()) << ")";
    if (state.value("mode", std::string()) == "code") {
        out << " · direct here:";
        for (const cluster::Json& tool: direct)
            out << " " << tool.get<std::string>();
        out << " · the others through execute: xc(\"tool\", **args)";
    }
    out << "\n";
    // one server: its tools as lines (or names only, without a query)
    std::size_t shown = 0;
    std::size_t detailed = 0;
    const std::function<void(const std::string&, const cluster::Json&)> list = [&](const std::string& server, const cluster::Json& defined) {
        std::vector<const cluster::Json*> matched;
        for (const cluster::Json& tool: defined) {
            const std::string haystack = lower_(tool.value("name", std::string()) + " " + tool.value("description", std::string()));
            if (std::all_of(words.begin(), words.end(), [&haystack](const std::string& word) {return haystack.find(word) != std::string::npos;})) matched.push_back(&tool);
        }
        if (words.empty() && only.empty()) {
            out << server << " (" << defined.size() << " tools):";
            for (const cluster::Json* tool: matched)
                out << " " << tool->value("name", std::string());
            out << "\n";
            return;
        }
        for (const cluster::Json* tool: matched) {
            if (++shown > 40) break;
            const std::string name = tool->value("name", std::string());
            std::string args;
            const cluster::Json eachArg = tool->value("inputSchema", cluster::Json::object()).value("properties", cluster::Json::object()); // kept: items() of a temporary would dangle
            for (const auto &[arg, spec]: eachArg.items())
                args += (args.empty() ? "" : ", ") + arg;
            out << server << "." << name << "(" << args << ") - " << sentence_(tool->value("description", std::string()));
            if (server == "xcluster" && sizes.contains(name)) out << " [~" << cluster::human_tokens(sizes[name].get<std::int64_t>()) << " tok]";
            if (server == "xcluster" && std::find(direct.begin(), direct.end(), name) != direct.end() && state.value("mode", std::string()) == "code") out << " [direct]";
            out << "\n";
            if (detail && detailed++ < 5) out << "  " << tool->value("inputSchema", cluster::Json::object()).dump(-1, ' ', false, cluster::JSON_LENIENT) << "\n";
        }
    };
    if (only.empty() || only == "xcluster") list("xcluster", tools);
    for (const auto &[server, spec]: servers.items()) {
        if (!only.empty() && only != server) continue;
        std::string error;
        const cluster::Json defined = cluster::code_server_tools(server, error);
        if (!error.empty()) out << server << ": not reached (" << error << ")\n";
        else list(server, defined);
    }
    if (!only.empty() && only != "xcluster" && !servers.contains(only)) out << only << ": no such server here\n";
    if (shown > 40) out << "(more: narrow the query)\n";
    return out.str();
}

_cold cluster::Json cluster::code_tools(const cluster::Json& servers)
{
    std::string names;
    for (const auto &[server, spec]: servers.items())
        names += (names.empty() ? "" : ", ") + server;
    const std::string custom = names.empty() ? std::string() : " The custom servers reached this way only: " + names + ".";
    return cluster::Json::array({
        {{"name", "execute"}, {"description", "Code mode: one Python script calls the tools and only what it prints comes back (one call instead of many, the big "
            "results stay out of your context). Use it for 3+ calls, a loop over sessions or items, a chain where a result feeds the next call, a big answer to "
            "filter or count; 1-2 small calls: the tool directly. Helpers: xc(tool, **args) -> the whole answer of a tool of xcluster as data (dict / list / "
            "str); call(server, tool, **args) for a custom server or \"xcluster\"; pmap(server, tool, [args, ...], limit=8) -> one result per item, a ToolError "
            "in place of each failed one; ok(results) / failed(results); tools(server) -> its definitions; ToolError (.server, .tool, .message). Any import. "
            "Print only what the answer needs (counts, a short table, ids, errors), never raw results. Each run is a fresh process." + custom},
         {"inputSchema", {{"type", "object"}, {"properties", {{"code", {{"type", "string"}, {"description", "the Python script"}}},
             {"timeout", {{"type", "integer"}, {"description", "seconds (default 120, at most 600)"}}}}}, {"required", {"code"}}}}},
        {{"name", "search_tools"}, {"description", "The tools execute reaches (xcluster's and the custom servers'): no query: their names by server; query (every "
            "word, any case): server.tool(args) - what it does [~N tokens its answers weigh]; server: one server; detail: true for the arguments (5 tools at "
            "most). Its first line says whether code mode is on and why."},
         {"inputSchema", {{"type", "object"}, {"properties", {{"query", {{"type", "string"}, {"description", "words of the name or of what it does"}}},
             {"server", {{"type", "string"}, {"description", "xcluster or a custom server"}}}, {"detail", {{"type", "boolean"}, {"description", "their arguments"}}}}}}}},
    });
}
