/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Commands.cpp

File Description:
##  The control socket: the trees of sessions, images, skills
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "cluster/control/server/ControlShared.hpp"
#include "cluster/orchestrator/Orchestrator.hpp"
#include "cluster/session/Attachments.hpp"
#include "cluster/tools/CodeExternal.hpp"
#include "cluster/voice/VoiceEngines.hpp"
#include "cluster/session/External.hpp"
#include "cluster/manager/Services.hpp"
#include "cluster/usage/TokenStats.hpp"
#include "cluster/config/Settings.hpp"
#include "cluster/control/Control.hpp"
#include "cluster/config/Profiles.hpp"
#include "cluster/desktop/Service.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/app/Supervisor.hpp"
#include "cluster/manager/Policy.hpp"
#include "cluster/tools/Skills.hpp"
#include "cluster/app/Showcase.hpp"
#include "cluster/session/Tree.hpp"
#include "cluster/control/Mcp.hpp"
#include "cluster/usage/Stats.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/ui/Actions.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/ui/Editor.hpp"
#include "cluster/base/Wire.hpp"
#include "cluster/ui/Simple.hpp"
#include "cluster/app/Docs.hpp"
#include "cluster/web/Web.hpp"
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <algorithm>
#include <sys/un.h>
#include <unistd.h>
#include <iterator>
#include <sstream>
#include <cstdlib>
#include <fstream>
#include <cstring>
#include <limits>
#include <chrono>
#include <thread>
#include <array>
#include <set>

namespace cluster::control_detail { // namespace start

_cold cluster::Json cluster_info_(cluster::Manager& manager)
{
    // what an assistant would otherwise look for in the files: where things are, how they are set, what is missing
    const cluster::Config& c = manager.config();
    const std::function<cluster::Json(const std::filesystem::path&)> file = [](const std::filesystem::path& path) {
        std::error_code error;
        return cluster::Json{{"path", path.string()}, {"exists", std::filesystem::exists(path, error)}};
    };
    cluster::Json info;
    info["version"] = CLUSTER_VERSION;
    info["binary"] = cluster::self_exe().string();
    #ifdef CLUSTER_GUI
        info["window_built"] = true;
    #else
        info["window_built"] = false;
    #endif
    info["paths"] = {{"config_dir", cluster::config_dir().string()}, {"config", file(c.path())}, {"data_dir", cluster::data_dir().string()},
        {"session_logs", (cluster::data_dir() / "logs").string()}, {"archived_transcripts", (cluster::data_dir() / "logs" / "archive").string()},
        {"history", file(cluster::data_dir() / "history.jsonl")}, {"usage_ledger", file(cluster::data_dir() / "usage.jsonl")},
        {"state", file(cluster::data_dir() / "state.json")}, {"socket", cluster::socket_path().string()},
        {"global_prompt", file(cluster::expand_home(c.globalPrompt))}, {"sessions_prompt", file(cluster::expand_home(c.sessionsPrompt))},
        {"vocabulary", file(cluster::vocabulary_path(c.voice.vocabulary))}, {"voice_words", file(cluster::voice_words_path(c.voice.words))},
        {"machine_map", file(cluster::config_dir() / "machine.md")}};
    info["machine_map_age"] = cluster::machine_age();
    info["config_error"] = c.error();
    info["global"] = {{"enabled", c.globalEnabled}, {"backend", c.globalBackend}, {"model", c.globalModel}, {"permission_mode", c.globalMode},
        {"effort", c.globalEffort}, {"cwd", c.globalCwd.empty() ? (cluster::data_dir() / "global").string() : c.globalCwd}, {"remote_control", manager.remote()}};
    cluster::Json commands = cluster::Json::object();
    for (const auto &[driver, command]: c.commands) {
        const std::string found = resolve_command_(command);
        commands[driver] = found.empty() ? command + " (not found)" : found;
    }
    info["agents"] = {{"default_backend", c.backend}, {"permission_mode", c.mode}, {"effort", c.effort}, {"commands", commands}};
    // the voice: its config, the model voice-listen uses, the models installed, what is missing
    const std::filesystem::path models = cluster::expand_home("~/.local/share/voice/models");
    std::string chosen = c.voice.listenModel;
    if (chosen.empty()) {
        std::ifstream in(cluster::expand_home("~/.config/voice/listen-model"));
        in >> chosen;
    }
    cluster::Json installed = cluster::Json::object();
    for (const auto &[name, folder]: std::vector<std::pair<std::string, std::string>>{{"parakeet", "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8"},
        {"whisper", "sherpa-onnx-whisper-small"}, {"kroko-fr", "sherpa-onnx-streaming-zipformer-fr-kroko-2025-08-06"}})
        installed[name] = std::filesystem::exists(models / folder);
    if (chosen.empty()) chosen = installed["parakeet"].get<bool>() ? "parakeet" : "kroko-fr";
    info["voice"] = {{"enabled", c.voice.enabled}, {"mode", c.voice.mode}, {"wake_word", c.voice.wakeWord}, {"confirm_seconds", c.voice.confirmSeconds},
        {"end_silence", c.voice.endSilence > 0.0 ? c.voice.endSilence : 1.0}, {"only_me", c.voice.onlyMe}, {"speech_model", chosen},
        {"models_installed", installed}, {"listen_command", resolve_command_(c.voice.listenCommand)}, {"say_command", resolve_command_(c.voice.sayCommand)},
        {"say_engine", c.voice.sayEngine}, {"say_voices", c.voice.sayVoices}, {"listen_language", c.voice.listenLanguage},
        {"missing", cluster::voice_missing(c)}};
    // the background service
    std::ifstream unit(cluster::service_unit());
    const std::string text((std::istreambuf_iterator<char>(unit)), std::istreambuf_iterator<char>());
    info["service"] = {{"unit", file(cluster::service_unit())}, {"active", cluster::trim(cluster::capture({"systemctl", "--user", "is-active", "xcluster.service"}, "", 5).out)},
        {"enabled", cluster::trim(cluster::capture({"systemctl", "--user", "is-enabled", "xcluster.service"}, "", 5).out)},
        {"debug", text.find("service run --debug") != std::string::npos}, {"opens", c.service.frontend}, {"voice_mode", c.service.voiceMode},
        {"logs", "xcluster service logs (journalctl --user -u xcluster.service)"}};
    info["interface"] = {{"frontend", c.frontend}, {"layout", manager.ui("layout", c.layout)}, {"style", manager.ui("style", c.style)}, {"keys", c.keys}};
    info["sessions"] = manager.list(false).size();
    info["trash"] = manager.trash().size();
    return info;
}

_cold void tell_back_(cluster::Manager& manager, const std::string& caller, const std::string& said)
{
    // the answer of the user told to the session that asked (gone: nobody to tell)
    if (!manager.snapshot(caller)) return;
    try {
        manager.send(caller, said, true, {}, "mcp");
    } catch (const utils::exception::IException&) {}
}

_cold cluster::Json lead_start_(cluster::Manager& manager, const std::string& category, const std::string& cwd, const std::string& backend,
    const std::string& prompt, const bool reply)
{
    // a sub-global started (its limits checked again: the question may have waited)
    std::size_t alive = 0;
    for (const cluster::Snapshot& snap: manager.list(false)) {
        if (snap.spec.lead == category) return {{"id", snap.spec.id}, {"exists", true}, {"note", "the sub-global of " + category + " runs already: talk to it (session_send)"}};
        if (!snap.spec.lead.empty()) ++alive;
    }
    if (alive >= static_cast<std::size_t>(manager.config().maxLeads))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, std::to_string(alive) + " sub-globals run already ([global] max_leads): close one, or drive "
            + category + " yourself");
    cluster::SpawnRequest made;
    made.cwd = cwd;
    made.name = "lead-" + category;
    made.backend = backend;
    made.prompt = prompt.empty() ? "You now lead the category " + category + ": list its sessions (session_list), see where each one is, then report it to the global session "
        "(report_status) in a few lines." : prompt;
    made.reply = reply;
    made.origin = "mcp";
    made.lead = category;
    made.parent = GLOBAL_ID; // a sub-global of the primary global
    return {{"id", manager.spawn(made)}, {"name", made.name}, {"category", category}};
}

_cold cluster::Json lead_spawn_(cluster::Manager& manager, const cluster::Json& request, const bool from_global)
{
    // a sub-global for a category: one at most per category; [global] leads: off (never), ask (the global session's asked to the user), auto (within max_leads)
    const cluster::Config& config = manager.config();
    const std::string category = cluster::clean_label(arg_(request, "category"));
    if (category.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "category: the one the sub-global leads");
    if (config.globalLeads == "off")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the sub-globals are off ([global] leads = off in the settings): drive the sessions of "
            + category + " yourself");
    std::string cwd = arg_(request, "cwd");
    std::size_t sessions = 0;
    for (const cluster::Snapshot& snap: manager.list(false)) {
        if (snap.spec.lead == category) return {{"id", snap.spec.id}, {"exists", true}, {"note", "the sub-global of " + category + " runs already: talk to it (session_send)"}};
        if (snap.spec.category != category || !snap.spec.lead.empty()) continue;
        ++sessions;
        if (cwd.empty()) cwd = snap.spec.cwd; // the folder of a session of its category, else the home
    }
    const std::string backend = arg_(request, "backend");
    const std::string prompt = arg_(request, "prompt");
    if (!from_global || config.globalLeads == "auto") return lead_start_(manager, category, cwd, backend, prompt, from_global);
    const std::string reason = cluster::trim(arg_(request, "reason"));
    const std::string question = "The global session proposes a sub-global for the category " + category + " (" + std::to_string(sessions) + " session"
        + (sessions == 1 ? "" : "s") + " now): a session that drives them and reports to it, at the cost of a session." + (reason.empty() ? "" : " Why: " + reason);
    manager.askUser(GLOBAL_ID, "Sub-global", question, {{"Allow", "start the sub-global of " + category}, {"Deny", "the global session keeps driving " + category}},
        [&manager, category, cwd, backend, prompt](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, GLOBAL_ID, "[reply] the user refused a sub-global for " + category + ": drive its sessions yourself; do not propose it again unless they ask");
                return;
            }
            try {
                const cluster::Json made = lead_start_(manager, category, cwd, backend, prompt, true);
                tell_back_(manager, GLOBAL_ID, "[reply] the user allowed the sub-global of " + category + ": " + made.value("name", std::string("it")) + " ("
                    + made.value("id", std::string()) + ") runs; talk to it instead of the sessions of " + category + " (session_send), it reports to you");
            } catch (const utils::exception::IException& e) {
                tell_back_(manager, GLOBAL_ID, "[reply] the user allowed the sub-global of " + category + " but it did not start: " + e.info());
            }
        }, {"category " + category + ", " + std::to_string(sessions) + " session(s), folder " + (cwd.empty() ? std::string("~") : cluster::short_path(cwd)), ""});
    return {{"asked", "the user decides in their interface; their answer comes back to you as a message"}, {"category", category}};
}

_cold std::string tree_named_(cluster::Manager& manager, const std::string& id)
{
    const std::optional<cluster::Snapshot> snap = id.empty() ? std::nullopt : manager.snapshot(id);
    return (snap ? snap->spec.name : id) + " (" + id + ")";
}

_cold cluster::Json tree_move_(cluster::Manager& manager, const cluster::Json& request, const std::string& asker)
{
    // session_promote / demote / split / reparent: by its parent, the global of its tree or the user; [agent] orchestration ultra (or the user): done,
    // hybrid / compact: asked to the user first, their answer told to the session that asked
    const std::string cmd = arg_(request, "cmd");
    cluster::TreeChange change;
    change.id = manager.resolve(arg_(request, "session"));
    change.action = cmd;
    change.by = asker;
    change.kind = cluster::lower(cluster::trim(arg_(request, "kind")));
    if (!arg_(request, "parent").empty()) change.parent = manager.resolve(arg_(request, "parent"));
    if (!arg_(request, "children").empty()) change.children = cluster::lower(cluster::trim(arg_(request, "children")));
    cluster::Json parts = request.value("parts", cluster::Json::array());
    if (parts.is_string()) parts = cluster::Json::parse(parts.get<std::string>(), nullptr, false); // a model that sends the array as a text
    if (!parts.is_array()) parts = cluster::Json::array();
    for (const cluster::Json& part: parts)
        if (part.is_object()) change.parts.push_back({arg_(part, "name"), arg_(part, "prompt"), arg_(part, "cwd"), arg_(part, "backend")});
    if (!asker.empty()) {
        const cluster::Forest forest = manager.forest();
        const auto at = forest.find(change.id);
        const std::string root = cluster::tree_root(forest, change.id);
        if (at != forest.end() && at->second.kind == cluster::SessionKind::Annex)
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + change.id
                + " is an annex session, outside every tree (no parent, nothing under it): only the user moves it (Ctrl+K, the tree command)");
        if (at == forest.end() || (at->second.parent != asker && root != asker))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: session_" + cmd + " of " + change.id + " is for its parent"
                + (at == forest.end() || at->second.parent.empty() ? std::string() : " (" + at->second.parent + ")") + (root.empty() ? std::string() : " or the global of its tree (" + root + ")")
                + " only, or the user");
        if (!change.parent.empty() && change.parent != asker && !cluster::tree_under(forest, change.parent, asker))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + change.parent + " is not under you: you move a session under yourself or a session of yours");
    }
    if (const std::string why = manager.treeCheck(change); !why.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
    if (asker.empty() || manager.config().orchestration == "ultra") return manager.treeChange(change);
    const std::string target = tree_named_(manager, change.id);
    std::string what = cmd == "promote" ? "make " + target + " a sub-global (sessions of its own under it)"
        : cmd == "demote" ? "make " + target + " a sub-session again, its children " + (change.children == "close" ? "closed" : "moved to its parent")
        : cmd == "split" ? "split the work of " + target + " in " + std::to_string(change.parts.size()) + " sub-session(s)"
        : "move " + target + (change.parent.empty() ? std::string(" out of its tree") : " under " + tree_named_(manager, change.parent))
            + (change.kind.empty() ? std::string() : " as a " + change.kind);
    std::string preview;
    for (const cluster::TreeSplitPart& part: change.parts)
        preview += "- **" + part.name + "**: " + cluster::head_utf8(cluster::trim(part.prompt), 300) + "\n";
    const std::string reason = cluster::trim(arg_(request, "reason"));
    manager.askUser(asker, "Session tree", tree_named_(manager, asker) + " asks to " + what + "." + (reason.empty() ? "" : " Why: " + reason),
        {{"Allow", "done at the end of its running turn"}, {"Deny", "nothing changes"}}, [&manager, change, what](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, change.by, "[reply] the user refused to " + what + ": do not ask it again unless they ask");
                return;
            }
            try {
                const cluster::Json done = manager.treeChange(change);
                tell_back_(manager, change.by, "[reply] the user allowed to " + what + ": " + done.dump());
            } catch (const utils::exception::IException& e) {
                tell_back_(manager, change.by, "[reply] the user allowed to " + what + " but it was not done: " + e.info());
            }
        }, {preview, ""});
    return {{"asked", "the user decides in their interface ([agent] orchestration " + manager.config().orchestration + "); their answer comes back to you as a message"},
        {"session", change.id}, {"action", cmd}};
}

_cold cluster::Json request_split_(cluster::Manager& manager, const cluster::Json& request, const std::string& asker)
{
    // a sub-session too big for itself: its parent told (a message: it decides, its answer comes back), its own turn goes on
    const cluster::Forest forest = manager.forest();
    const auto at = asker.empty() ? forest.end() : forest.find(asker);
    if (at == forest.end() || at->second.kind != cluster::SessionKind::SubSession || at->second.parent.empty())
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "session_request_split: a sub-session asks its parent");
    const std::string reason = cluster::trim(arg_(request, "reason"));
    if (reason.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "reason: what is too big for one session");
    const std::string parts = cluster::trim(arg_(request, "parts"));
    const std::string parent = at->second.parent;
    manager.wrote(asker, parent);
    tell_back_(manager, parent, "[split asked by " + tree_named_(manager, asker) + "]\n" + cluster::head_utf8(reason, 2000)
        + (parts.empty() ? std::string() : "\nthe parts it sees: " + cluster::head_utf8(parts, 2000))
        + "\nIf it is worth it: session_split it (a brief for each part); else tell it to go on (session_send).");
    return {{"asked", parent}, {"note", "your parent decides; its answer comes back to you as a message: go on with your work meanwhile"}};
}

_cold cluster::Json lead_push_(cluster::Manager& manager, const cluster::Json& request, const std::string& owner)
{
    // a push of a sub-global (git push is taken away from it): what goes out shown to the user, pushed on Allow in the background, the outcome told to it
    const std::optional<cluster::Snapshot> snap = manager.snapshot(owner);
    if (!snap || snap->spec.lead.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "lead_push: a sub-global only");
    const std::string remote = arg_(request, "remote");
    const std::string branch = arg_(request, "branch");
    if (remote.starts_with("-") || branch.starts_with("-")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "remote / branch: a name, not an option");
    const std::string cwd = cluster::expand_home(arg_(request, "cwd").empty() ? snap->spec.cwd : arg_(request, "cwd")).string();
    const cluster::Captured top = cluster::capture({"git", "-C", cwd, "rev-parse", "--show-toplevel"}, "", 10);
    if (top.code != 0) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, cwd + " is not in a git repository");
    const std::string repository = cluster::trim(top.out);
    cluster::Captured commits = cluster::capture({"git", "-C", repository, "log", "--oneline", "--decorate", "@{u}..HEAD"}, "", 10);
    if (commits.code != 0) commits = cluster::capture({"git", "-C", repository, "log", "--oneline", "--decorate", "-10"}, "", 10); // no upstream: its last commits
    const std::string preview = "```text\n" + cluster::capture({"git", "-C", repository, "status", "-sb"}, "", 10).out + "\ncommits going out:\n"
        + (cluster::trim(commits.out).empty() ? std::string("(none)") : commits.out.substr(0, 12000)) + "\n```";
    const std::string where = cluster::short_path(repository) + (remote.empty() ? std::string() : " to " + remote) + (branch.empty() ? std::string() : " " + branch);
    const std::string reason = cluster::trim(arg_(request, "reason"));
    std::vector<std::string> args = {"env", "GIT_TERMINAL_PROMPT=0", "git", "-C", repository, "push"};
    if (!remote.empty()) args.push_back(remote);
    if (!branch.empty()) args.push_back(branch);
    manager.askUser(owner, "Push", "The sub-global of " + snap->spec.lead + " asks to push " + where + (reason.empty() ? "" : ": " + reason),
        {{"Allow", "push it now"}, {"Deny", "nothing pushed"}},
        [&manager, owner, args, where](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, owner, "[reply] the user refused the push of " + where + ": nothing pushed; never push it another way");
                return;
            }
            cluster::guarded([&manager, owner, args, where]() {
                const cluster::Captured done = cluster::capture(args, "", 300);
                tell_back_(manager, owner, "[reply] the user allowed the push of " + where + (done.code == 0 ? ": pushed. " : ": it failed. ") + cluster::one_line(done.out, 600));
            }).detach();
        }, {preview, ""});
    return {{"asked", "the user decides in their interface; their answer comes back to you as a message"}, {"repository", repository}};
}

_cold cluster::Json image_generate_(cluster::Manager& manager, const cluster::Json& request, const std::string& caller)
{
    // an image made by the provider of [images]: off by default, at most max_per_day a day, asked to the user first (ask, the default:
    // its path comes back as a message), else made now (its path in the answer, the image itself with view)
    const cluster::ImagesConf& conf = manager.config().images;
    if (!conf.enabled) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
        "image_generate is off ([images] enabled = false): the user turns it on in Settings > Images");
    if (conf.maxPerDay > 0 && manager.imagesToday() >= static_cast<std::size_t>(conf.maxPerDay))
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the images of today are used up ([images] max_per_day = "
            + std::to_string(conf.maxPerDay) + ")");
    const std::string prompt = cluster::trim(arg_(request, "prompt"));
    if (prompt.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "prompt: what the image shows");
    const cluster::Json args = {{"prompt", prompt}, {"provider", arg_(request, "provider")}, {"model", arg_(request, "model")}, {"size", arg_(request, "size")},
        {"out", arg_(request, "out")}};
    if (!conf.ask) return manager.imageRun(args, caller);
    const std::string provider = arg_(request, "provider").empty() ? conf.provider : cluster::lower(arg_(request, "provider"));
    const std::string model = arg_(request, "model").empty() ? conf.model : arg_(request, "model");
    const std::optional<cluster::Snapshot> snap = manager.snapshot(caller);
    const std::string who = caller == GLOBAL_ID ? std::string("The global session") : "The session " + (snap ? snap->spec.name : caller);
    manager.askUser(caller, "Image", who + " asks an image of " + provider + (model.empty() ? std::string() : "/" + model) + ": " + cluster::one_line(prompt, 300),
        {{"Allow", "make it (it may cost on " + provider + ")"}, {"Deny", "no image"}},
        [&manager, caller, args](const std::string& answer) {
            if (answer != "Allow") {
                tell_back_(manager, caller, "[reply] the user refused the image: none made; do not make it another way");
                return;
            }
            cluster::guarded([&manager, caller, args]() {
                try {
                    const cluster::Json made = manager.imageRun(args, caller);
                    const std::string note = made.value("note", std::string());
                    tell_back_(manager, caller, "[reply] the user allowed the image: made by " + made.value("provider", std::string()) + "/" + made.value("model", std::string())
                        + ", " + made.value("path", std::string()) + (note.empty() ? std::string() : " (" + cluster::one_line(note, 300) + ")") + "; read the file to see it");
                } catch (const utils::exception::IException& e) {
                    tell_back_(manager, caller, std::string("[reply] the user allowed the image but it failed: ") + e.info());
                }
            }).detach();
        }, {"```text\n" + prompt + "\n```", ""});
    return {{"asked", "the user decides in their interface; the image (its path) comes back to you as a message"}, {"provider", provider}};
}

_cold cluster::Json skill_cmd_(cluster::Manager& manager, const cluster::Json& request, const std::string& cmd, const std::string& caller, const bool from_web)
{
    const cluster::Config& config = manager.config();
    const std::optional<cluster::Snapshot> snap = manager.snapshot(caller);
    const std::string cwd = snap ? snap->spec.cwd : std::string();
    const std::string name = arg_(request, "name");
    const std::function<cluster::SkillInfo()> found = [&]() {
        const std::optional<cluster::SkillInfo> skill = cluster::skill_find(config, name, cwd);
        if (!skill) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no skill " + name + " (skill_list)");
        return *skill;
    };
    if (cmd == "skill_list") {
        cluster::Json out = cluster::Json::array();
        for (const cluster::SkillInfo& s: cluster::skills_list(config, cwd))
            out.push_back({{"name", s.name}, {"description", cluster::one_line(s.description, 300)}, {"where", s.where}, {"path", s.path.string()}, {"linked", s.linked},
                {"managed", s.managed}});
        return {{"skills", out}, {"home", cluster::skills_home(config).string()}, {"agents", [&config]() {
            cluster::Json agents = cluster::Json::object();
            for (const auto &[agent, folder]: cluster::skill_targets(config))
                agents[agent] = folder.string();
            return agents;
        }()}};
    }
    if (cmd == "skill_read") return cluster::skill_read(found(), arg_(request, "file"));
    if (cmd == "skill_check") return cluster::skill_check(found().path);
    if (cmd == "skill_audit") {
        const cluster::SkillInfo skill = found();
        return cluster::skill_audit(skill.path, skill.name);
    }
    if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the skills are written by the sessions (their tools skill_*)");
    if (cmd == "skill_create") {
        const std::filesystem::path dir = cluster::skill_create(config, name, arg_(request, "description"), arg_(request, "body"),
            request.contains("files") ? request["files"] : cluster::Json());
        const std::optional<cluster::SkillInfo> made = cluster::skill_find(config, name, cwd);
        const cluster::Json check = cluster::skill_check(dir);
        const cluster::Json audit = cluster::skill_audit(dir, name);
        return {{"path", dir.string()}, {"linked", made ? made->linked : std::vector<std::string>()}, {"check", check}, {"verdict", audit.value("verdict", std::string())},
            {"findings", audit.value("findings", cluster::Json::array())}, {"note", "created and linked: the agents see it in their next session (Claude Code: at once)"}};
    }
    if (cmd == "skill_write") {
        const cluster::SkillInfo skill = found();
        if (skill.where.starts_with("plugin"))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill of a plugin source: change it in its source, not here");
        const std::string file = arg_(request, "file", "SKILL.md");
        const std::string text = arg_(request, "text");
        const std::filesystem::path path = cluster::skill_file(skill, file);
        std::error_code error;
        const bool exists = std::filesystem::is_regular_file(path, error);
        std::string before;
        if (exists) {
            std::ifstream in(path, std::ios::binary);
            std::stringstream read;
            read << in.rdbuf();
            before = read.str();
        }
        if (exists && before == text) return {{"unchanged", true}, {"note", "the file is already this text"}};
        std::string diff = cluster::skill_diff(before, text, file);
        const long lines = std::count(diff.begin(), diff.end(), '\n');
        if (diff.size() > 24000) diff = diff.substr(0, 24000) + "\n... (the rest of the diff cut)";
        const std::string question = "A session asks to " + std::string(exists ? "change" : "add") + " " + file + " of the skill " + skill.name + " (" + skill.where + ", "
            + skill.path.string() + "): " + std::to_string(lines) + " lines of diff" + (request.contains("reason") ? "\nWhy: " + cluster::one_line(arg_(request, "reason"), 300) : "");
        manager.askUser(caller, "Skill", question, {{"Allow", "write " + file + " of " + skill.name}, {"Deny", "leave the skill as it is"}},
            [&manager, caller, skill, file, text](const std::string& answer) {
                if (answer != "Allow") {
                    tell_back_(manager, caller, "[reply] the user refused the change of " + file + " of the skill " + skill.name + ": nothing written; do not write it again unless they ask");
                    return;
                }
                try {
                    cluster::skill_write_apply(skill, file, text);
                    tell_back_(manager, caller, "[reply] the user allowed the change of " + file + " of the skill " + skill.name + ": written. "
                        + skill_verdict_(cluster::skill_check(skill.path), cluster::skill_audit(skill.path, skill.name)));
                } catch (const utils::exception::IException& e) {
                    tell_back_(manager, caller, "[reply] the user allowed the change of " + file + " of the skill " + skill.name + " but it was not written: " + e.info());
                }
            }, {"```diff\n" + diff + "\n```", ""});
        return {{"asked", question}, {"note", "the user answers Allow / Deny beside the diff; the answer comes back to you as a message"}};
    }
    if (cmd == "skill_remove") {
        const cluster::SkillInfo skill = found();
        if (skill.where.starts_with("plugin"))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a skill of a plugin source: Settings > Plugins turns it off");
        std::string listing = "**" + skill.name + "** (" + skill.where + ")\n\n" + skill.description + "\n\n`" + skill.path.string() + "`\n";
        for (const cluster::Json& f: cluster::skill_read(skill, "").value("files", cluster::Json::array()))
            listing += "\n- " + f.value("file", std::string()) + " (" + std::to_string(f.value("bytes", 0)) + " B)";
        const std::string question = "A session asks to remove the skill " + skill.name + " (" + skill.where + "): moved to the trash of xcluster ("
            + (cluster::data_dir() / "skills-trash").string() + ")" + (skill.linked.empty() ? std::string() : ", unlinked for its agents")
            + (request.contains("reason") ? "\nWhy: " + cluster::one_line(arg_(request, "reason"), 300) : "");
        manager.askUser(caller, "Skill", question, {{"Allow", "remove " + skill.name}, {"Deny", "keep it"}},
            [&manager, caller, skill](const std::string& answer) {
                if (answer != "Allow") {
                    tell_back_(manager, caller, "[reply] the user refused to remove the skill " + skill.name + ": kept; do not ask again unless they do");
                    return;
                }
                try {
                    const std::filesystem::path trash = cluster::skill_remove_apply(manager.config(), skill);
                    tell_back_(manager, caller, "[reply] the user allowed it: the skill " + skill.name + " removed (" + trash.string() + ")");
                } catch (const utils::exception::IException& e) {
                    tell_back_(manager, caller, "[reply] the user allowed the removal of the skill " + skill.name + " but it failed: " + e.info());
                }
            }, {listing, ""});
        return {{"asked", question}, {"note", "the user answers Allow / Deny; the answer comes back to you as a message"}};
    }
    if (cmd == "skill_install") {
        const cluster::SkillStaged staged = cluster::skill_stage(config, arg_(request, "source"), name);
        std::string head;
        {
            std::ifstream in(staged.dir / "SKILL.md");
            std::string line;
            for (int i = 0; i < 30 && std::getline(in, line); ++i)
                head += line + "\n";
        }
        const std::string verdict = skill_verdict_(staged.check, staged.audit);
        const std::string question = "A session asks to install the skill " + staged.name + " from " + staged.source + " (" + std::to_string(staged.audit.value("files", 0))
            + " files; audit: " + staged.audit.value("verdict", std::string()) + "): copied into " + cluster::skills_home(config).string() + ", linked for its agents. "
            "Its scripts run with your rights when an agent uses it.";
        manager.askUser(caller, "Skill", question, {{"Allow", "install " + staged.name}, {"Deny", "do not install it"}},
            [&manager, caller, staged](const std::string& answer) {
                if (answer != "Allow") {
                    cluster::skill_unstage(staged);
                    tell_back_(manager, caller, "[reply] the user refused to install the skill " + staged.name + ": nothing installed; do not ask again unless they do");
                    return;
                }
                try {
                    const std::filesystem::path dir = cluster::skill_install_apply(manager.config(), staged);
                    tell_back_(manager, caller, "[reply] the user allowed it: the skill " + staged.name + " installed (" + dir.string() + ") and linked");
                } catch (const utils::exception::IException& e) {
                    cluster::skill_unstage(staged);
                    tell_back_(manager, caller, "[reply] the user allowed the install of the skill " + staged.name + " but it failed: " + e.info());
                }
            }, {"```\n" + verdict + "\n```\n\n" + head, ""});
        return {{"asked", question}, {"name", staged.name}, {"check", staged.check}, {"verdict", staged.audit.value("verdict", std::string())},
            {"findings", staged.audit.value("findings", cluster::Json::array())}, {"note", "the user answers Allow / Deny beside the audit; the answer comes back to you as a message"}};
    }
    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown command " + cmd);
}

_cold cluster::Json sub_tools_(const cluster::Config& config, const bool lead, const bool asks)
{
    cluster::Json tools = cluster::Json::array({"report_status", "summarize", "shell_alias"}); // summarize: a file / a text read by a small model, its gist only in its context
    if (lead) { // a sub-global: the sessions under it (and of its category), their tasks and schedules, their places, a push asked to the user
        for (const char* tool: {"session_list", "session_status", "session_read", "session_send", "session_wait", "session_interrupt", "session_close", "session_describe",
            "lead_push", "task_list", "task_add", "task_cancel", "task_act", "schedule_list", "schedule_add", "schedule_edit", "schedule_cancel", "schedule_act",
            "session_promote", "session_demote", "session_split", "session_reparent"})
            tools.push_back(tool);
        if (config.mcpTool("session_allow")) tools.push_back("session_allow"); // the requests of its sessions it is given to decide
    } else {
        tools.push_back("session_request_split"); // a sub-session: its work too big, its parent asked to split it
        if (peers_(config)) // the sessions its session policy lets it reach (siblings...), to see and to write to
            for (const char* tool: {"session_list", "session_status", "session_read", "session_send"})
                tools.push_back(tool);
    }
    for (const char* tool: {"code_profile_list", "code_profile_read", "code_profile_write"}) // its own profiles of the code mode (how a server is used well)
        tools.push_back(tool);
    for (const char* tool: {"skill_list", "skill_read", "skill_check", "skill_audit", "skill_create", "skill_write", "skill_install", "skill_remove"}) // the skills:
        tools.push_back(tool);                                                                                              // a change asks the user
    if (config.questions == "xcluster") tools.push_back("ask"); // its questions to the user (AskUserQuestion taken away from it)
    if (config.policy.crossReview != "off") tools.push_back("review_request"); // a second opinion of another provider on its changes
    if (config.images.enabled) tools.push_back("image_generate"); // an image by the provider of [images] (the user asked first by default)
    if (config.subRead && !lead) {
        tools.push_back("task_list");
        tools.push_back("schedule_list");
    }
    if (config.subTasks && !lead) {
        for (const char* tool: {"task_add", "task_cancel", "task_act"})
            tools.push_back(tool);
    } else if (config.subRead && !lead) {
        tools.push_back("task_cancel");
    }
    if (config.subPin) {
        for (const char* tool: {"session_pin", "session_unpin", "session_pin_get"})
            tools.push_back(tool);
    }
    if (config.subSchedules && !lead) {
        for (const char* tool: {"schedule_add", "schedule_edit", "schedule_cancel", "schedule_act"})
            tools.push_back(tool);
    } else if (config.subRead && !lead) {
        tools.push_back("schedule_cancel");
    }
    for (const std::string& tool: cluster::orchestrator_sub_tools(config.orch)) // heavy_run, jobs_list, job_status, job_wait, job_kill...
        if (asks || (tool != "heavy_run" && tool != "jobs_add")) tools.push_back(tool); // queued from outside the agent's own gate
    return {{"tools", tools}, {"spawn", config.subSpawn}, {"schedules", config.subSchedules}};
}

} // namespace end
