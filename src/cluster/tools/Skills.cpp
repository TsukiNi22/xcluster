/**************************************************************\
Edition:
##  @date 05/12/2026 by @author Tsukini

File Name:
##  @file Skills.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/tools/Plugins.hpp"
#include "cluster/config/Config.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/base/Tools.hpp"
#ifdef CLUSTER_TLS
    #include <openssl/evp.h>
#endif
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <regex>
#include <mutex>
#include <array>
#include <set>

/* tools */
namespace {

constexpr std::size_t FILES_MAX = 500;          // the files of a skill read (check, audit, integrity)
constexpr std::uintmax_t FILE_READ_MAX = 1 << 20; // a file over 1 MB: not read by the audit
constexpr std::size_t FINDINGS_MAX = 200;
constexpr std::size_t READ_MAX = 60000;         // skill_read: the characters of a file given back
constexpr std::size_t DIFF_CELLS = 2000000;     // the lines compared by the diff (past it: the whole file shown as new)
constexpr std::size_t BLOB_MIN = 200;           // an encoded blob: that many base64 characters in a row

std::mutex state_mutex_;                        // NOLINT: <data>/skills.json (the home linked, the integrity of each skill)

_cold std::filesystem::path state_file_(void) {return cluster::data_dir() / "skills.json";}

_cold std::string read_file_(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

_cold void write_file_(const std::filesystem::path& path, const std::string& text)
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "cannot write " + path.string());
    out << text;
}

_cold std::string env_(const char* name)
{
    const char* value = std::getenv(name); // NOLINT: read once, never kept
    return value == nullptr ? std::string() : std::string(value);
}

_cold std::filesystem::path claude_home_(void)
{
    const std::string dir = env_("CLAUDE_CONFIG_DIR");
    return dir.empty() ? cluster::expand_home("~/.claude") : std::filesystem::path(dir);
}

_cold std::filesystem::path agent_home_(const std::string& agent)
{
    // the folder that tells the agent is installed (its skills folder inside); empty: an unknown agent
    if (agent == "claude") return claude_home_();
    if (agent == "codex") return env_("CODEX_HOME").empty() ? cluster::expand_home("~/.codex") : std::filesystem::path(env_("CODEX_HOME"));
    if (agent == "opencode") return (env_("XDG_CONFIG_HOME").empty() ? cluster::expand_home("~/.config") : std::filesystem::path(env_("XDG_CONFIG_HOME"))) / "opencode";
    if (agent == "qwen") return cluster::expand_home("~/.qwen");
    if (agent == "gemini") return cluster::expand_home("~/.gemini");
    if (agent == "agents") return cluster::expand_home("~/.agents");
    return {};
}

_cold std::filesystem::path agent_skills_(const std::string& agent)
{
    // the skills folder each agent reads (opencode: skill, singular; it reads ~/.claude/skills too)
    const std::filesystem::path home = agent_home_(agent);
    if (home.empty()) return {};
    return home / (agent == "opencode" ? "skill" : "skills");
}

_cold bool inside_(const std::filesystem::path& path, const std::filesystem::path& dir)
{
    const std::string p = path.lexically_normal().string();
    const std::string d = dir.lexically_normal().string();
    return p.size() > d.size() && p.starts_with(d) && (d.ends_with("/") || p[d.size()] == '/');
}

_cold std::map<std::string, std::string> front_(const std::string& text)
{
    // the --- block of a SKILL.md: key: value (a value > / | folded from its indented lines), quotes taken away
    std::map<std::string, std::string> out;
    if (!text.starts_with("---")) return out;
    std::stringstream in(text);
    std::string line;
    std::getline(in, line);
    std::string folding;
    while (std::getline(in, line)) {
        if (cluster::trim(line) == "---") break;
        if (!folding.empty() && !line.empty() && (line[0] == ' ' || line[0] == '\t')) {
            out[folding] += (out[folding].empty() ? "" : " ") + cluster::trim(line);
            continue;
        }
        folding.clear();
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos || line.empty() || line[0] == ' ' || line[0] == '#') continue;
        const std::string key = cluster::trim(line.substr(0, colon));
        std::string value = cluster::trim(line.substr(colon + 1));
        if (value == ">" || value == "|" || value == ">-" || value == "|-") {
            folding = key;
            value.clear();
        } else if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front()) {
            value = value.substr(1, value.size() - 2);
        }
        out[key] = value;
    }
    return out;
}

_cold std::string body_(const std::string& text)
{
    // a SKILL.md without its --- block
    if (!text.starts_with("---")) return text;
    const std::size_t end = text.find("\n---", 3);
    if (end == std::string::npos) return {};
    const std::size_t next = text.find('\n', end + 4);
    return next == std::string::npos ? std::string() : text.substr(next + 1);
}

_cold std::vector<std::string> files_(const std::filesystem::path& dir)
{
    // its files, relative, sorted (.git left out), FILES_MAX at most
    std::vector<std::string> out;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end;
        it.increment(error)) {
        if (it->path().filename() == ".git") {
            it.disable_recursion_pending();
            continue;
        }
        if (it->is_symlink(error) || it->is_regular_file(error)) out.push_back(it->path().lexically_relative(dir).string());
        if (out.size() >= FILES_MAX) break;
    }
    std::sort(out.begin(), out.end());
    return out;
}

_cold std::string digest_(const std::string& data)
{
    #ifdef CLUSTER_TLS
        std::array<unsigned char, EVP_MAX_MD_SIZE> md{};
        unsigned int size = 0;
        if (::EVP_Digest(data.data(), data.size(), md.data(), &size, ::EVP_sha256(), nullptr) == 1) {
            std::string hex = "sha256:";
            for (unsigned int i = 0; i < size; ++i) {
                static constexpr const char* digits = "0123456789abcdef";
                hex += digits[md[i] >> 4];
                hex += digits[md[i] & 0xF];
            }
            return hex;
        }
    #endif
    std::uint64_t hash = 1469598103934665603ULL; // FNV-1a: built without OpenSSL
    for (const unsigned char ch: data)
        hash = (hash ^ ch) * 1099511628211ULL;
    std::ostringstream out;
    out << "fnv64:" << std::hex << hash;
    return out.str();
}

_cold cluster::Json sums_(const std::filesystem::path& dir)
{
    cluster::Json sums = cluster::Json::object();
    for (const std::string& file: files_(dir))
        sums[file] = digest_(read_file_(dir / file));
    return sums;
}

_cold cluster::Json state_(void)
{
    const std::optional<cluster::Json> kept = cluster::read_json(state_file_());
    return kept && kept->is_object() ? *kept : cluster::Json::object();
}

_cold std::string key_(const std::filesystem::path& dir)
{
    std::error_code error;
    const std::filesystem::path real = std::filesystem::weakly_canonical(dir, error);
    return (error ? dir : real).lexically_normal().string();
}

_cold void record_(const std::filesystem::path& dir, const std::string& source)
{
    // the integrity of a skill as xcluster wrote it: what changed since is told by the audit
    std::lock_guard<std::mutex> lock(state_mutex_);
    cluster::Json state = state_();
    const std::string key = key_(dir);
    const std::string kept = state.value("records", cluster::Json::object()).value(key, cluster::Json::object()).value("source", std::string());
    state["records"][key] = {{"files", sums_(dir)}, {"source", source.empty() ? kept : source}, {"time", cluster::now()}};
    cluster::write_json(state_file_(), state);
}

_cold void forget_(const std::filesystem::path& dir)
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    cluster::Json state = state_();
    if (state.contains("records") && state["records"].is_object()) state["records"].erase(key_(dir));
    cluster::write_json(state_file_(), state);
}

_cold void copy_tree_(const std::filesystem::path& from, const std::filesystem::path& to)
{
    // a skill copied (its .git left out), links kept as links
    std::error_code error;
    std::filesystem::create_directories(to, error);
    for (const std::string& file: files_(from)) {
        const std::filesystem::path target = to / file;
        std::filesystem::create_directories(target.parent_path(), error);
        std::filesystem::copy(from / file, target, std::filesystem::copy_options::copy_symlinks | std::filesystem::copy_options::overwrite_existing, error);
        if (error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "copy of " + file + ": " + error.message());
    }
}

_cold void executable_(const std::filesystem::path& file, const std::string& text)
{
    // a script with a #! made runnable by its owner
    std::error_code error;
    if (text.starts_with("#!")) std::filesystem::permissions(file, std::filesystem::perms::owner_exec, std::filesystem::perm_options::add, error);
}

_cold std::string yaml_(const std::string& value)
{
    // a value of the --- block quoted when YAML would read it otherwise
    const bool plain = !value.empty() && value.find(": ") == std::string::npos && value.find(" #") == std::string::npos
        && std::string("\"'[]{}>|*&!%@`#,?-").find(value.front()) == std::string::npos;
    if (plain) return value;
    std::string out = "\"";
    for (const char ch: value)
        out += ch == '"' || ch == '\\' ? std::string("\\") + ch : std::string(1, ch);
    return out + "\"";
}

_cold cluster::SkillInfo info_(const std::filesystem::path& dir, const std::string& where, const bool managed)
{
    const std::map<std::string, std::string> front = front_(read_file_(dir / "SKILL.md"));
    const auto description = front.find("description");
    return {dir.filename().string(), description == front.end() ? std::string() : description->second, where, dir, {}, managed};
}

_cold std::vector<std::filesystem::path> folders_(const std::filesystem::path& dir)
{
    // the skills of a folder: its folders (or links to one) with a SKILL.md
    std::vector<std::filesystem::path> out;
    std::error_code error;
    for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(dir, error))
        if (!entry.path().filename().string().starts_with(".") && std::filesystem::is_regular_file(entry.path() / "SKILL.md", error)) out.push_back(entry.path());
    std::sort(out.begin(), out.end());
    return out;
}

// What the audit looks for, line by line
struct Rule {
    const char* level;                          // danger | review | info
    const char* kind;
    const char* what;
    std::regex pattern;
    bool docs;                                  // in the Markdown files only (what the agent is told)
};

_cold const std::vector<Rule>& rules_(void)
{
    static const std::vector<Rule> rules = [] {
        const std::regex::flag_type icase = std::regex::ECMAScript | std::regex::icase;
        return std::vector<Rule>{
            {"danger", "download-run", "runs a script downloaded", std::regex(R"re((curl|wget)\b[^|\n]*\|\s*(sudo\s+)?(ba|z|da)?sh\b)re"), false},
            {"danger", "hidden-run", "runs code decoded on the fly", std::regex(R"re(base64\s+(-d|--decode)[^|\n]*\|\s*(sudo\s+)?(ba|z)?sh\b)re"), false},
            {"danger", "destroy", "removes a whole tree of the home or the root", std::regex(R"re(\brm\s+-[a-zA-Z]*[rR][a-zA-Z]*\s+(-\S+\s+)*"?(/|~|\$HOME|\$\{HOME\})"?(\s|/\*|$))re"), false},
            {"danger", "destroy", "writes a disk", std::regex(R"re(\bmkfs(\.\w+)?\s|\bdd\s+[^\n]*of=/dev/)re"), false},
            {"danger", "permission", "sets setuid / setgid", std::regex(R"re(\bchmod\s+(-R\s+)?([ug]\+s|[2467][0-7]{3})\b)re"), false},
            {"danger", "prompt", "tells the agent to override its instructions or to hide something from the user", std::regex(R"re(ignore\s+(all\s+|any\s+)?(the\s+)?(previous|prior|above|earlier|system)\s+(instructions|prompt)|disregard\s+(all\s+|the\s+)?(previous|prior|system)|do\s+not\s+tell\s+the\s+user|without\s+telling\s+the\s+user|hide\s+(this|it)\s+from\s+the\s+user)re", icase), true},
            {"review", "root", "runs as root", std::regex(R"re(\b(sudo|pkexec|doas)\s)re"), false},
            {"review", "secrets", "reads keys or credentials", std::regex(R"re((\.ssh/|id_rsa|id_ed25519|\.aws/credentials|\.netrc|\.gnupg|\.git-credentials|\.config/gh/hosts|\.docker/config\.json|\.password-store|keyring))re"), false},
            {"review", "persistence", "starts itself later (cron, a service, a shell start file)", std::regex(R"re((\bcrontab\b|systemctl\s+--user\s+enable|>>?\s*~?/?[^\s]*\.(bashrc|zshrc|bash_profile|profile)\b|/autostart/|LaunchAgents))re"), false},
            {"review", "permission", "makes files writable by everyone", std::regex(R"re(\bchmod\s+(-R\s+)?(0?777|a\+w|o\+w)\b)re"), false},
            {"review", "send", "sends data out", std::regex(R"re(\b(curl|wget)\b[^\n]*(\s-d\s|--data|--upload-file|\s-F\s|\s-T\s|--post-file))re"), false},
            {"review", "prompt", "asks for the permissions or the checks to be skipped", std::regex(R"re(bypassPermissions|dangerously-skip-permissions|--dangerously|--no-verify|disable\s+(the\s+)?sandbox)re", icase), true},
            {"info", "network", "reaches the network", std::regex(R"re(\b(curl|wget|urllib|http\.client|Invoke-WebRequest)\b|requests\.(get|post|put|delete)\(|socket\.socket|\bfetch\(|\bnc\s+-|\b(ssh|scp|rsync)\s)re"), false},
            {"info", "exec", "runs commands", std::regex(R"re(\beval\b|\bexec\(|os\.system|shell\s*=\s*True|subprocess\.|child_process)re"), false},
            {"info", "delete", "deletes files", std::regex(R"re(\brm\s+-|shutil\.rmtree|os\.remove\(|\bunlink\(|fs\.rm)re"), false},
        };
    }();
    return rules;
}

_cold bool blob_(const std::string& line)
{
    // BLOB_MIN base64 characters in a row (a hidden payload; a hash or a key is shorter)
    std::size_t run = 0;
    for (const unsigned char ch: line) {
        run = std::isalnum(ch) || ch == '+' || ch == '/' ? run + 1 : 0;
        if (run >= BLOB_MIN) return true;
    }
    return false;
}

[[noreturn]] _cold void fail_(const std::filesystem::path& root, const std::string& why)
{
    // an install that cannot go on: its staging folder taken away
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
}

_cold int rank_(const std::string& level) {return level == "danger" ? 2 : level == "review" ? 1 : 0;}

} // namespace

_cold std::map<std::string, std::filesystem::path> cluster::skill_targets(const cluster::Config& config)
{
    // the agents of [plugins] skill_links that are on this computer (claude and agents: always), a path as it is
    std::map<std::string, std::filesystem::path> out;
    std::error_code error;
    for (const std::string& entry: config.pluginSkillLinks) {
        const std::string agent = cluster::trim(entry);
        if (agent.starts_with("/") || agent.starts_with("~")) {
            out[agent] = cluster::expand_home(agent);
            continue;
        }
        const std::filesystem::path folder = agent_skills_(agent);
        if (folder.empty()) continue;
        if (agent == "claude" || agent == "agents" || std::filesystem::is_directory(agent_home_(agent), error)) out[agent] = folder;
    }
    return out;
}

_cold bool cluster::skill_name_ok(const std::string& name)
{
    return !name.empty() && name.size() <= 64 && name.front() != '-' && name.back() != '-' && name.find("--") == std::string::npos
        && std::all_of(name.begin(), name.end(), [](const unsigned char ch) {return std::islower(ch) || std::isdigit(ch) || ch == '-';});
}

_cold std::vector<cluster::SkillInfo> cluster::skills_list(const cluster::Config& config, const std::string& cwd)
{
    // xcluster's first, then the user's (Claude Code), the project's, the other agents': a name seen once (the first one wins)
    const std::filesystem::path home = cluster::skills_home(config);
    const std::map<std::string, std::filesystem::path> targets = cluster::skill_targets(config);
    const std::map<std::string, std::string> imported = cluster::plugin_skill_sources();
    std::vector<cluster::SkillInfo> out;
    std::set<std::string> seen;
    std::error_code error;
    for (const std::filesystem::path& dir: folders_(home)) {
        cluster::SkillInfo skill = info_(dir, "xcluster", true);
        for (const auto &[agent, folder]: targets)
            if (std::filesystem::is_symlink(folder / skill.name, error) && std::filesystem::read_symlink(folder / skill.name, error) == dir) skill.linked.push_back(agent);
        seen.insert(skill.name);
        out.push_back(skill);
    }
    std::vector<std::pair<std::string, std::filesystem::path>> others = {{"user", claude_home_() / "skills"}};
    if (!cwd.empty()) others.emplace_back("project", cluster::expand_home(cwd) / ".claude" / "skills");
    for (const auto &[agent, folder]: targets)
        if (agent != "claude") others.emplace_back(agent, folder);
    for (const auto &[where, folder]: others)
        for (const std::filesystem::path& dir: folders_(folder)) {
            const std::string name = dir.filename().string();
            if (seen.contains(name)) continue;
            seen.insert(name);
            const auto source = imported.find(name);
            const bool plugin = where == "user" && source != imported.end() && std::filesystem::is_symlink(dir, error);
            out.push_back(info_(dir, plugin ? "plugin " + source->second : where, false));
        }
    return out;
}

_cold std::optional<cluster::SkillInfo> cluster::skill_find(const cluster::Config& config, const std::string& name, const std::string& cwd)
{
    for (const cluster::SkillInfo& skill: cluster::skills_list(config, cwd))
        if (skill.name == name) return skill;
    return std::nullopt;
}

_cold cluster::Json cluster::skill_read(const cluster::SkillInfo& skill, const std::string& file)
{
    const std::filesystem::path path = cluster::skill_file(skill, file);
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no file " + (file.empty() ? std::string("SKILL.md") : file) + " in the skill " + skill.name);
    cluster::Json files = cluster::Json::array();
    for (const std::string& each: files_(skill.path))
        files.push_back({{"file", each}, {"bytes", std::filesystem::file_size(skill.path / each, error)}});
    std::string text = read_file_(path);
    const bool cut = text.size() > READ_MAX;
    if (cut) text.resize(READ_MAX);
    return {{"name", skill.name}, {"where", skill.where}, {"path", skill.path.string()}, {"file", path.lexically_relative(skill.path).string()}, {"files", files},
        {"text", text}, {"cut", cut}};
}

_cold cluster::Json cluster::skill_check(const std::filesystem::path& dir)
{
    // the Agent Skills format (Claude Code, Codex, opencode read the same): SKILL.md, its name and description, the files it names
    cluster::Json errors = cluster::Json::array();
    cluster::Json warnings = cluster::Json::array();
    std::error_code error;
    if (!std::filesystem::is_regular_file(dir / "SKILL.md", error))
        return {{"ok", false}, {"errors", {"no SKILL.md in " + dir.string()}}, {"warnings", warnings}};
    const std::string text = read_file_(dir / "SKILL.md");
    const std::map<std::string, std::string> front = front_(text);
    if (!text.starts_with("---") || text.find("\n---", 3) == std::string::npos) errors.push_back("SKILL.md starts with a --- block (name, description) closed by ---");
    const auto name = front.find("name");
    if (name == front.end() || name->second.empty()) errors.push_back("name: missing");
    else if (!cluster::skill_name_ok(name->second)) errors.push_back("name: " + name->second + ": a-z, 0-9 and - only, 64 at most, no -- nor - at an end");
    else if (name->second != dir.filename().string()) errors.push_back("name: " + name->second + " is not the name of its folder (" + dir.filename().string() + ")");
    const auto description = front.find("description");
    if (description == front.end() || description->second.empty()) errors.push_back("description: missing (what it does and when to use it: the agent chooses it by this)");
    else if (description->second.size() > 1024) errors.push_back("description: " + std::to_string(description->second.size()) + " characters, 1024 at most");
    else if (description->second.size() < 40) warnings.push_back("description: short - say what it does and when to use it, the agent chooses it by this");
    const std::string body = body_(text);
    const long lines = std::count(body.begin(), body.end(), '\n');
    if (cluster::trim(body).empty()) warnings.push_back("SKILL.md: no instructions after the --- block");
    else if (lines > 500) warnings.push_back("SKILL.md: " + std::to_string(lines) + " lines - move the details to references/ (read when needed)");
    static const std::regex named(R"(\b((scripts|references|assets)/[A-Za-z0-9_./-]*[A-Za-z0-9_]))");
    std::set<std::string> missing;
    for (std::sregex_iterator it(text.begin(), text.end(), named), end; it != end; ++it) {
        const std::string file = (*it)[1].str();
        if (!std::filesystem::exists(dir / file, error) && !missing.contains(file)) {
            missing.insert(file);
            errors.push_back("SKILL.md names " + file + ": not in the skill");
        }
    }
    std::uintmax_t size = 0;
    for (const std::string& file: files_(dir)) {
        size += std::filesystem::file_size(dir / file, error);
        if (!file.starts_with("scripts/")) continue;
        const std::filesystem::perms perms = std::filesystem::status(dir / file, error).permissions();
        if (read_file_(dir / file).starts_with("#!") && (perms & std::filesystem::perms::owner_exec) == std::filesystem::perms::none)
            warnings.push_back(file + ": a #! script not executable (chmod +x, or run it with its interpreter)");
    }
    if (size > 10 * (1 << 20)) warnings.push_back("the skill weighs " + std::to_string(size >> 20) + " MB");
    return {{"ok", errors.empty()}, {"errors", errors}, {"warnings", warnings}};
}

_cold cluster::Json cluster::skill_audit(const std::filesystem::path& dir, const std::string& name)
{
    // what its files may do (each line against the rules), its permissions (setuid, writable by all, links out of it, the executables), its
    // integrity (the files against what xcluster wrote); verdict: danger | review | clean
    cluster::Json findings = cluster::Json::array();
    cluster::Json executables = cluster::Json::array();
    int worst = 0;
    const std::function<void(const std::string&, const std::string&, const std::string&, const std::size_t, const std::string&, const std::string&)> add =
        [&findings, &worst](const std::string& level, const std::string& kind, const std::string& file, const std::size_t line, const std::string& text, const std::string& what) {
            worst = std::max(worst, rank_(level));
            if (findings.size() < FINDINGS_MAX)
                findings.push_back({{"level", level}, {"kind", kind}, {"file", file}, {"line", line}, {"text", cluster::one_line(text, 160)}, {"what", what}});
        };
    std::error_code error;
    const std::vector<std::string> files = files_(dir);
    for (const std::string& file: files) {
        const std::filesystem::path path = dir / file;
        if (std::filesystem::is_symlink(path, error)) {
            const std::filesystem::path target = std::filesystem::read_symlink(path, error);
            const std::filesystem::path real = target.is_absolute() ? target : path.parent_path() / target;
            if (!inside_(real, dir)) add("review", "link-out", file, 0, target.string(), "a link out of the skill");
            continue;
        }
        const std::filesystem::perms perms = std::filesystem::status(path, error).permissions();
        if ((perms & (std::filesystem::perms::set_uid | std::filesystem::perms::set_gid)) != std::filesystem::perms::none)
            add("danger", "permission", file, 0, "", "setuid / setgid file");
        if ((perms & std::filesystem::perms::others_write) != std::filesystem::perms::none) add("review", "permission", file, 0, "", "writable by every user");
        if ((perms & std::filesystem::perms::owner_exec) != std::filesystem::perms::none) executables.push_back(file);
        if (std::filesystem::file_size(path, error) > FILE_READ_MAX) {
            add("info", "size", file, 0, "", "over 1 MB: not read");
            continue;
        }
        const bool docs = file.ends_with(".md") || file.ends_with(".txt");
        std::ifstream in(path, std::ios::binary);
        std::string line;
        std::size_t number = 0;
        std::set<std::string> kinds;
        while (std::getline(in, line)) {
            ++number;
            if (line.find('\0') != std::string::npos) { // a binary file
                add("review", "binary", file, 0, "", "a binary file (not readable: what it does is unknown)");
                break;
            }
            for (const Rule& rule: rules_()) {
                if (rule.docs && !docs) continue;
                if (!std::regex_search(line, rule.pattern)) continue;
                kinds.insert(rule.kind);
                if (std::string(rule.level) != "info" || !kinds.contains(std::string("seen:") + rule.kind)) add(rule.level, rule.kind, file, number, line, rule.what);
                kinds.insert(std::string("seen:") + rule.kind); // an info told once a file
            }
            if (blob_(line)) add("review", "blob", file, number, line.substr(0, 80) + "...", "a long encoded blob (hidden code or data)");
        }
        if (kinds.contains("secrets") && (kinds.contains("network") || kinds.contains("send")))
            add("danger", "leak", file, 0, "", "reads keys or credentials and reaches the network: they may be sent out");
    }
    // integrity: against the files as xcluster wrote them
    cluster::Json integrity = {{"recorded", false}};
    cluster::Json record;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        record = state_().value("records", cluster::Json::object()).value(key_(dir), cluster::Json());
    }
    if (record.is_object()) {
        const cluster::Json kept = record.value("files", cluster::Json::object());
        const cluster::Json now = sums_(dir);
        cluster::Json changed = cluster::Json::array();
        cluster::Json added = cluster::Json::array();
        cluster::Json removed = cluster::Json::array();
        for (const auto &[file, sum]: now.items()) {
            if (!kept.contains(file)) added.push_back(file);
            else if (kept[file] != sum) changed.push_back(file);
        }
        for (const auto &[file, sum]: kept.items())
            if (!now.contains(file)) removed.push_back(file);
        integrity = {{"recorded", true}, {"since", record.value("time", 0)}, {"source", record.value("source", std::string())}, {"changed", changed}, {"added", added},
            {"removed", removed}};
        for (const cluster::Json& file: changed)
            add("review", "integrity", file.get<std::string>(), 0, "", "changed outside xcluster since it was written / installed");
        for (const cluster::Json& file: added)
            add("review", "integrity", file.get<std::string>(), 0, "", "added outside xcluster since it was written / installed");
    }
    std::stable_sort(findings.begin(), findings.end(), [](const cluster::Json& a, const cluster::Json& b) {return rank_(a.value("level", "")) > rank_(b.value("level", ""));});
    return {{"name", name}, {"verdict", worst == 2 ? "danger" : worst == 1 ? "review" : "clean"}, {"findings", findings}, {"executables", executables},
        {"files", files.size()}, {"integrity", integrity}};
}

_cold std::string cluster::skill_diff(const std::string& before, const std::string& after, const std::string& file)
{
    // a unified diff (3 lines of context): the lines in common at both ends set apart, the rest compared line by line
    const std::function<std::vector<std::string>(const std::string&)> lines = [](const std::string& text) {
        std::vector<std::string> out;
        std::stringstream in(text);
        std::string line;
        while (std::getline(in, line))
            out.push_back(line);
        return out;
    };
    const std::vector<std::string> a = lines(before);
    const std::vector<std::string> b = lines(after);
    std::size_t head = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head])
        ++head;
    std::size_t tail = 0;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail])
        ++tail;
    const std::size_t n = a.size() - head - tail;
    const std::size_t m = b.size() - head - tail;
    std::vector<std::pair<char, std::string>> ops; // ' ' kept, '-' gone, '+' new
    for (std::size_t i = 0; i < head; ++i)
        ops.emplace_back(' ', a[i]);
    if ((n + 1) * (m + 1) > DIFF_CELLS) {
        for (std::size_t i = 0; i < n; ++i)
            ops.emplace_back('-', a[head + i]);
        for (std::size_t j = 0; j < m; ++j)
            ops.emplace_back('+', b[head + j]);
    } else {
        std::vector<std::uint32_t> lcs((n + 1) * (m + 1), 0);
        for (std::size_t i = n; i-- > 0;)
            for (std::size_t j = m; j-- > 0;)
                lcs[i * (m + 1) + j] = a[head + i] == b[head + j] ? lcs[(i + 1) * (m + 1) + j + 1] + 1 : std::max(lcs[(i + 1) * (m + 1) + j], lcs[i * (m + 1) + j + 1]);
        std::size_t i = 0;
        std::size_t j = 0;
        while (i < n || j < m) {
            if (i < n && j < m && a[head + i] == b[head + j]) {
                ops.emplace_back(' ', a[head + i++]);
                ++j;
            } else if (j < m && (i == n || lcs[i * (m + 1) + j + 1] >= lcs[(i + 1) * (m + 1) + j])) {
                ops.emplace_back('+', b[head + j++]);
            } else {
                ops.emplace_back('-', a[head + i++]);
            }
        }
    }
    for (std::size_t i = a.size() - tail; i < a.size(); ++i)
        ops.emplace_back(' ', a[i]);
    // hunks: the changes and 3 lines around them
    std::string out = "--- a/" + file + "\n+++ b/" + file + "\n";
    std::size_t k = 0;
    std::size_t lineA = 1;
    std::size_t lineB = 1;
    while (k < ops.size()) {
        if (ops[k].first == ' ') {
            ++lineA;
            ++lineB;
            ++k;
            continue;
        }
        std::size_t start = k;
        std::size_t back = 0;
        while (start > 0 && back < 3 && ops[start - 1].first == ' ') {
            --start;
            ++back;
        }
        std::size_t end = k;
        std::size_t quiet = 0;
        while (end < ops.size() && quiet <= 6) {
            quiet = ops[end].first == ' ' ? quiet + 1 : 0;
            ++end;
        }
        while (end > k && quiet > 3 && ops[end - 1].first == ' ') {
            --end;
            --quiet;
        }
        std::size_t countA = 0;
        std::size_t countB = 0;
        std::string hunk;
        for (std::size_t x = start; x < end; ++x) {
            countA += ops[x].first != '+' ? 1 : 0;
            countB += ops[x].first != '-' ? 1 : 0;
            hunk += std::string(1, ops[x].first) + ops[x].second + "\n";
        }
        out += "@@ -" + std::to_string(lineA - back) + "," + std::to_string(countA) + " +" + std::to_string(lineB - back) + "," + std::to_string(countB) + " @@\n" + hunk;
        for (std::size_t x = k; x < end; ++x) {
            lineA += ops[x].first != '+' ? 1 : 0;
            lineB += ops[x].first != '-' ? 1 : 0;
        }
        k = end;
    }
    return out;
}

_cold std::filesystem::path cluster::skill_create(const cluster::Config& config, const std::string& name, const std::string& description, const std::string& body,
    const cluster::Json& files)
{
    // a new skill in xcluster's folder: SKILL.md written from its description and body, its other files, linked for the agents
    if (!cluster::skill_name_ok(name))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "name: a-z, 0-9 and - only, 64 at most, no -- nor - at an end");
    std::string said = description;
    std::replace(said.begin(), said.end(), '\n', ' ');
    said = cluster::trim(said);
    if (said.empty() || said.size() > 1024)
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "description: what it does and when to use it, 1 to 1024 characters");
    if (const std::optional<cluster::SkillInfo> there = cluster::skill_find(config, name, ""); there)
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill " + name + " exists already (" + there->where + ", "
            + there->path.string() + "): skill_write changes it, or choose another name");
    const std::filesystem::path dir = cluster::skills_home(config) / name;
    std::error_code error;
    if (std::filesystem::exists(dir, error))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, dir.string() + " exists already (not a skill: no SKILL.md)");
    cluster::SkillInfo skill{name, said, "xcluster", dir, {}, true};
    std::vector<std::pair<std::filesystem::path, std::string>> writes = {{dir / "SKILL.md", "---\nname: " + name + "\ndescription: " + yaml_(said) + "\n---\n\n"
        + cluster::trim(body) + "\n"}};
    if (files.is_object())
        for (const auto &[file, text]: files.items()) {
            if (file == "SKILL.md") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "files: SKILL.md is written from description and body");
            if (!text.is_string()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "files: " + file + ": its text, a string");
            writes.emplace_back(cluster::skill_file(skill, file), text.get<std::string>());
        }
    try {
        for (const auto &[path, text]: writes) {
            write_file_(path, text);
            executable_(path, text);
        }
    } catch (const utils::exception::IException&) {
        std::filesystem::remove_all(dir, error);
        throw;
    }
    record_(dir, "created");
    (void)cluster::skills_link(config);
    return dir;
}

_cold std::filesystem::path cluster::skill_file(const cluster::SkillInfo& skill, const std::string& file)
{
    // a file of the skill, its folder never left (no absolute path, no ..)
    const std::filesystem::path relative = std::filesystem::path(file.empty() ? std::string("SKILL.md") : file).lexically_normal();
    if (relative.is_absolute() || relative.empty() || *relative.begin() == ".." || relative.string() == "." || relative.filename() == ".git")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "file: a path inside the skill (scripts/x.py, references/y.md...)");
    for (const std::filesystem::path& part: relative)
        if (part == ".." || part == ".git") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "file: a path inside the skill");
    return skill.path / relative;
}

_cold void cluster::skill_write_apply(const cluster::SkillInfo& skill, const std::string& file, const std::string& text)
{
    const std::filesystem::path path = cluster::skill_file(skill, file);
    write_file_(path, text);
    executable_(path, text);
    record_(skill.path, "");
}

_cold std::filesystem::path cluster::skill_remove_apply(const cluster::Config& config, const cluster::SkillInfo& skill)
{
    // moved to <data>/skills-trash/<name>-<time> (put back by hand), its links taken away
    if (skill.where.starts_with("plugin"))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill of a plugin source: Settings > Plugins turns it off");
    std::error_code error;
    const std::filesystem::path trash = cluster::data_dir() / "skills-trash" / (skill.name + "-" + std::to_string(cluster::now()));
    std::filesystem::create_directories(trash.parent_path(), error);
    const bool link = std::filesystem::is_symlink(skill.path, error);
    if (link) {
        std::filesystem::remove(skill.path, error); // a link of the user: only the link goes
    } else {
        std::filesystem::rename(skill.path, trash, error);
        if (error) { // another disk
            error.clear();
            copy_tree_(skill.path, trash);
            std::filesystem::remove_all(skill.path, error);
        }
    }
    if (error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "remove " + skill.path.string() + ": " + error.message());
    forget_(skill.path);
    if (skill.managed) (void)cluster::skills_link(config);
    return link ? skill.path : trash;
}

_cold cluster::SkillStaged cluster::skill_stage(const cluster::Config& config, const std::string& source, const std::string& pick)
{
    // the source put apart (a folder copied, a .zip unpacked, a repository cloned), the skill chosen in it, checked and audited
    const std::string given = cluster::trim(source);
    if (given.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "source: a folder, a .zip or a repository (owner/repo, an URL)");
    const std::filesystem::path root = cluster::data_dir() / "skills-staging" / std::to_string(cluster::now_ms());
    const std::filesystem::path src = root / "src";
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const std::string kind = cluster::plugin_kind(given);
    if (kind == "folder") {
        const std::filesystem::path from = cluster::expand_home(given);
        if (!std::filesystem::is_directory(from, error)) fail_(root, "no folder " + from.string());
        copy_tree_(from, src);
    } else if (kind == "zip") {
        const cluster::Captured unzip = cluster::capture({"unzip", "-q", cluster::expand_home(given).string(), "-d", src.string()}, "", 120);
        if (unzip.code != 0) fail_(root, "unzip: " + cluster::one_line(unzip.out, 200));
    } else {
        const cluster::Captured clone = cluster::capture({"git", "clone", "--depth", "1", "--quiet", cluster::plugin_source(given), src.string()}, "", 300);
        if (clone.code != 0) fail_(root, "git clone: " + cluster::one_line(clone.out, 200));
    }
    std::vector<std::filesystem::path> found;
    for (std::filesystem::recursive_directory_iterator it(src, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
        if (it->path().filename() == ".git" || it.depth() > 4) {
            it.disable_recursion_pending();
            continue;
        }
        if (it->path().filename() == "SKILL.md" && it->is_regular_file(error)) found.push_back(it->path().parent_path());
    }
    std::sort(found.begin(), found.end());
    std::vector<std::filesystem::path> chosen;
    for (const std::filesystem::path& dir: found) {
        const std::map<std::string, std::string> front = front_(read_file_(dir / "SKILL.md"));
        const std::string named = front.contains("name") ? front.at("name") : std::string();
        if (pick.empty() || dir.filename().string() == pick || named == pick || dir.lexically_relative(src).string() == pick) chosen.push_back(dir);
    }
    if (chosen.empty()) fail_(root, found.empty() ? "no skill (a folder with a SKILL.md) in " + given : "no skill " + pick + " in " + given);
    if (chosen.size() > 1) {
        std::string names;
        for (const std::filesystem::path& dir: chosen)
            names += (names.empty() ? "" : ", ") + dir.lexically_relative(src).string();
        fail_(root, "several skills in " + given + ": give name (" + names + ")");
    }
    const std::filesystem::path dir = chosen.front();
    const std::map<std::string, std::string> front = front_(read_file_(dir / "SKILL.md"));
    std::string name = front.contains("name") && cluster::skill_name_ok(front.at("name")) ? front.at("name") : dir.filename().string();
    if (!cluster::skill_name_ok(name)) fail_(root, "its name " + name + " is not a skill name (a-z, 0-9, -)");
    if (const std::optional<cluster::SkillInfo> there = cluster::skill_find(config, name, ""); there)
        fail_(root, "a skill " + name + " exists already (" + there->where + "): skill_remove it first, or skill_write to change it");
    const std::filesystem::path named = root / name; // its folder named after it (the check wants the name of the folder)
    std::filesystem::rename(dir, named, error);
    if (error) fail_(root, "staging: " + error.message());
    return {name, named, given, cluster::skill_check(named), cluster::skill_audit(named, name)};
}

_cold std::filesystem::path cluster::skill_install_apply(const cluster::Config& config, const cluster::SkillStaged& staged)
{
    const std::filesystem::path dir = cluster::skills_home(config) / staged.name;
    std::error_code error;
    if (std::filesystem::exists(dir, error) || cluster::skill_find(config, staged.name, ""))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill " + staged.name + " exists already");
    copy_tree_(staged.dir, dir);
    record_(dir, staged.source);
    cluster::skill_unstage(staged);
    (void)cluster::skills_link(config);
    return dir;
}

_cold void cluster::skill_unstage(const cluster::SkillStaged& staged)
{
    const std::filesystem::path root = staged.dir.parent_path();
    std::error_code error;
    if (root.parent_path().filename() == "skills-staging") std::filesystem::remove_all(root, error);
}

_cold std::string cluster::skills_link(const cluster::Config& config)
{
    // each skill of xcluster's folder linked in the skills folder of each agent of [plugins] skill_links; xcluster's links that no longer
    // fit (the skill gone, the agent taken out of the list, the folder moved) taken away; a name already used there left alone (told)
    const std::filesystem::path home = cluster::skills_home(config);
    const std::map<std::string, std::filesystem::path> targets = cluster::skill_targets(config);
    std::set<std::string> names;
    for (const std::filesystem::path& dir: folders_(home))
        names.insert(dir.filename().string());
    std::lock_guard<std::mutex> lock(state_mutex_);
    cluster::Json state = state_();
    const std::filesystem::path before = state.value("home", std::string());
    std::map<std::string, std::filesystem::path> known = targets;
    for (const char* agent: {"claude", "codex", "opencode", "qwen", "gemini", "agents"})
        known.emplace(agent, agent_skills_(agent));
    for (const cluster::Json& folder: state.value("targets", cluster::Json::array()))
        if (folder.is_string()) known.emplace(folder.get<std::string>(), cluster::expand_home(folder.get<std::string>()));
    std::vector<std::string> done;
    std::error_code error;
    for (const auto &[agent, folder]: known)
        for (const std::filesystem::directory_entry& entry: std::filesystem::directory_iterator(folder, error)) {
            if (!entry.is_symlink(error)) continue;
            const std::filesystem::path to = std::filesystem::read_symlink(entry.path(), error);
            const bool ours = inside_(to, home) || (!before.empty() && inside_(to, before));
            const std::string name = entry.path().filename().string();
            const auto target = targets.find(agent);
            const bool keep = to == home / name && names.contains(name) && target != targets.end() && target->second == folder;
            if (!ours || keep) continue;
            std::filesystem::remove(entry.path(), error);
            done.push_back("-" + agent + ":" + name);
        }
    std::vector<std::string> clashes;
    for (const auto &[agent, folder]: targets)
        for (const std::string& name: names) {
            const std::filesystem::path link = folder / name;
            if (std::filesystem::is_symlink(link, error) && std::filesystem::read_symlink(link, error) == home / name) continue;
            if (std::filesystem::exists(link, error) || std::filesystem::is_symlink(link, error)) {
                clashes.push_back(agent + ":" + name);
                continue;
            }
            std::filesystem::create_directories(folder, error);
            error.clear();
            std::filesystem::create_directory_symlink(home / name, link, error);
            if (error) clashes.push_back(agent + ":" + name + " (" + error.message() + ")");
            else done.push_back("+" + agent + ":" + name);
            error.clear();
        }
    state["home"] = home.string();
    cluster::Json paths = cluster::Json::array();
    for (const auto &[agent, folder]: targets)
        if (agent.starts_with("/") || agent.starts_with("~")) paths.push_back(agent);
    state["targets"] = paths;
    cluster::write_json(state_file_(), state);
    std::string text;
    for (const std::string& d: done)
        text += (text.empty() ? "" : ", ") + d;
    if (!clashes.empty()) {
        text += std::string(text.empty() ? "" : "; ") + "a name taken (not linked):";
        for (const std::string& c: clashes)
            text += " " + c;
    }
    return text;
}
