/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Handle.cpp

File Description:
##  The control socket: a command of the socket handled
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
#include "cluster/tools/Aliases.hpp"
#include "cluster/ui/Background.hpp"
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

_cold cluster::Json cluster::Control::handle(cluster::Manager& manager, const cluster::Json& request)
{
    const std::string cmd = cluster::control_detail::arg_(request, "cmd");
    cluster::failure_popups() = request.value("ui", false); // its failures: told by its answer (an interface: its popup too)
    const std::function<std::string()> session = [&]() {return manager.resolve(cluster::control_detail::arg_(request, "session"));};
    const bool from_global = request.value("origin", std::string()) == "mcp"; // a tool of the global session (its limits)
    const bool from_web = request.value("origin", std::string()) == "web";    // a device of the web page (set by the web access itself)
    const bool from_sub = request.value("origin", std::string()) == "sub";    // the MCP of a sub-session: itself only (its id in "owner")
    const std::string owner = from_sub ? cluster::control_detail::arg_(request, "owner") : std::string();
    const bool answered_in_text = from_global || request.value("origin", std::string()) == "cli"; // no interface to show a popup: told
    // the session asking (its session policy), empty: the user (an interface, the CLI out of any session); a global other than g tells its id
    const std::string asker = from_sub ? owner : from_global ? (cluster::control_detail::arg_(request, "caller").empty() ? std::string(GLOBAL_ID) : cluster::control_detail::arg_(request, "caller"))
        : request.value("origin", std::string()) == "cli" && manager.forest().contains(cluster::control_detail::arg_(request, "caller")) ? cluster::control_detail::arg_(request, "caller") : std::string(); // a caller of another instance: you
    cluster::Json data;

    try {
        if (from_global && request.contains("tool") && !manager.config().mcpTool(request.value("tool", std::string())))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the tool " + request.value("tool", std::string())
                + " is off in the settings of xcluster (MCP page): tell the user, they turn it on there if they want");
        if (from_sub) cluster::control_detail::subGate_(manager, owner, request);
        if (request.value("origin", std::string()) == "helper" && !cluster::helper_may(cmd, request)) // the helper chat: it reads, nothing else
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the helper only reads: " + cmd + " refused");
        cluster::control_detail::treeGate_(manager, asker, cmd, request); // a session asking: its session policy
        // through a prompt (both ways of sending one): what the page or the global session may not run
        if ((cmd == "send" || cmd == "slash") && (from_web || from_global || from_sub)) // a sub-global's prompts: as the global session's
            if (const std::string why = cluster::prompt_refused(manager.config(), cluster::control_detail::arg_(request, "text", cluster::control_detail::arg_(request, "prompt")), from_web, !from_web); !why.empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
        // a task or a schedule that runs a local command, from the page: a shell of this computer too
        if (from_web && !manager.config().web.shell && (cmd == "task_add" || cmd == "schedule_add" || cmd == "schedule_edit" || (cmd == "task_act" && cluster::control_detail::arg_(request, "action") == "set")) && cluster::control_detail::carries_command_(request))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the shell from the page is off (settings of the computer: Web > Shell from the page)");
        if ((cmd == "task_add" || cmd == "schedule_add" || cmd == "schedule_edit") && cluster::control_detail::command_shaped_(request))
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "command: the text of the command, nothing else");
        // an interface of another process: seen alive (the core stops when none is left)
        // (its detach never: an interface closing is not one coming back, which would end the background of the core)
        if (cmd != "detach" && request.contains("client") && request["client"].is_string()) manager.clientSeen(request["client"].get<std::string>());
        if (cmd == "hello") {
            // who this core is: an interface of another build asks before attaching
            const cluster::UpgradeOffer offer = manager.upgradeOffer(); // the supervisor shows it too: a newer version offered, an update running
            return {{"ok", true}, {"data", {{"version", CLUSTER_VERSION}, {"build", cluster::build_id()}, {"pid", ::getpid()}, {"binary", cluster::self_exe().string()},
                {"offered", offer.version}, {"upgrading", offer.started || offer.upgrading}, {"waiting", offer.waiting}}}};
        }
        if (cluster::control_detail::job_command_(cmd)) { // the heavy jobs: the user, the global session, a sub-session (its own jobs); a web device reads unless the settings let it act
            if (manager.orchestrator() == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "the orchestrator is not running here");
            if (from_web && cmd != "job_list" && cmd != "job_status" && cmd != "orch_state" && !cluster::web_may(manager.config(), "orchestrator"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            cluster::Orchestrator::Caller caller;
            caller.kind = request.value("origin", std::string()) == "sub" ? "sub" : from_global ? "global" : "user";
            caller.session = cluster::control_detail::arg_(request, "owner");
            return {{"ok", true}, {"data", manager.orchestrator()->handle(cmd, request, caller)}};
        }
        if (cmd == "sync" && request.value("build", std::string()) != cluster::build_id()) // an interface of another build: not mixed
            return {{"ok", false}, {"error", "another version of xcluster runs the core (" + cluster::build_id() + "): close this one and open it again"}};
        if (cmd == "sync") {
            const std::string client = cluster::control_detail::arg_(request, "client");
            if (!client.empty()) manager.frontNote(client, cluster::control_detail::arg_(request, "session"), request.value("focused", -1), false);
            // its state, waited for up to 10 s until something changes
            const std::uint64_t seen = request.value("v", std::uint64_t{0});
            const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            const std::function<std::uint64_t()> now = [&manager]() {return manager.syncVersion();};
            while (seen != 0 && now() == seen && std::chrono::steady_clock::now() < end) {
                (void)manager.asking().check();
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            data = manager.syncState(request);
        } else if (cmd == "detach") {
            manager.clientGone(cluster::control_detail::arg_(request, "client"), request.value("quit", false));
        } else if (cmd == "client_focus") {
            manager.clientFocus(cluster::control_detail::arg_(request, "client"), request.value("focused", false));
        } else if (cmd == "active") {
            manager.clientActive(cluster::control_detail::arg_(request, "client"), cluster::control_detail::arg_(request, "session"));
        } else if (cmd == "input") {
            manager.frontNote(cluster::control_detail::arg_(request, "client"), "", -1, true);
        } else if (cmd == "simple_words") { // the words of the simple mode, once per language (the page)
            const std::string lang = cluster::control_detail::arg_(request, "lang");
            data = cluster::simple_words(lang.empty() ? cluster::simple_lang(manager) : lang);
        } else if (cmd == "ui_set") {
            manager.setUi(cluster::control_detail::arg_(request, "key"), request.value("value", std::string()));
        } else if (cmd == "unqueue") {
            const std::optional<cluster::Queued> queued = manager.unqueue(session());
            if (queued) data = *queued;
        } else if (cmd == "rewind") {
            data = manager.rewind(session(), request.value("back", 1));
        } else if (cmd == "restore_answer") {
            manager.answerRestore(request.value("restore", false));
        } else if (cmd == "restart_global") {
            manager.restartGlobal();
        } else if (cmd == "machine_scan") {
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the computer is mapped from the computer only");
            manager.scanMachine();
        } else if (cmd == "voice") {
            // the voice keys of an interface of another process (F5, send, drop, correct, mute): the voice of this core
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the page has its own voice");
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the voice is driven by the user only");
            cluster::Voice* voice = manager.voice();
            if (voice == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no core here");
            const std::string action = cluster::control_detail::arg_(request, "action");
            const std::string text = request.value("text", std::string());
            if (action == "toggle") {
                if (!manager.config().voice.enabled) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "voice disabled: [voice] enabled = true in the config");
                voice->toggle();
            } else if (action == "confirm") {
                voice->confirm();
            } else if (action == "cancel") {
                voice->cancel();
            } else if (action == "cancel_last") {
                voice->cancelLast();
            } else if (action == "edit") {
                voice->edit(text);
            } else if (action == "mute") {
                voice->mute();
            } else if (action == "speak") {
                voice->speak(text);
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "voice: toggle | confirm | cancel | cancel_last | edit | mute | speak");
            }
            data = {{"listening", voice->listening()}};
        } else if (cmd == "action") {
            // the palette of an interface of another process, run here (its voice, its web access, its sessions); the terminal of the page: what its device may do
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the palette is the user's (its keys, its web access)");
            if (const std::string why = from_web ? cluster::control_detail::web_action_refused_(manager.config(), cluster::control_detail::arg_(request, "id"), request.value("input", std::string())) : std::string(); !why.empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
            if (manager.voice() == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no core here");
            const cluster::ActionResult result = cluster::run_action(manager, *manager.voice(), cluster::control_detail::arg_(request, "id"), cluster::control_detail::arg_(request, "session", GLOBAL_ID),
                request.value("input", std::string()));
            data = {{"message", result.message}, {"error", result.error}, {"focus", result.focus}, {"ui", result.ui}};
            if (!result.data.is_null()) data["data"] = result.data; // the vision view drawn (the web page)
        } else if (cmd == "actions") {
            data = cluster::Json::array();
            const std::vector<cluster::Action> all = cluster::actions(manager, cluster::control_detail::arg_(request, "session", GLOBAL_ID));
            const std::string filter = request.value("filter", std::string()); // a list made for it too (pick:<kind>:<id>: its popup's options)
            const std::string wanted = filter.starts_with("pick:") ? filter.substr(5) : filter;
            const std::vector<cluster::Action> shown = filter.empty() ? all : cluster::filter_actions(all, wanted, &manager);
            for (const cluster::Action& action: shown)
                if (!from_web || cluster::control_detail::web_action_listed_(manager.config(), action.id)) {
                    data.push_back({{"id", action.id}, {"title", action.title}, {"input", action.input}, {"fill", action.fill}, {"ui", action.ui}});
                    if (!action.input.empty()) data.back()["popup"] = cluster::popup_json(cluster::action_popup(manager, action)); // the words of its popup
                }
        } else if (cmd == "popup") {
            // the words of the popup of one action (the web page draws it): the same as in the terminal and the window
            data = cluster::popup_json(cluster::action_popup(manager, {cluster::control_detail::arg_(request, "id"), request.value("title", std::string()), request.value("input", std::string()), "", false}));
        } else if (cmd == "slash") {
            const std::optional<cluster::ActionResult> local = cluster::run_slash(manager, cluster::control_detail::arg_(request, "session", GLOBAL_ID), cluster::control_detail::arg_(request, "text"));
            data = local ? cluster::Json{{"local", true}, {"message", local->message}, {"error", local->error}, {"focus", local->focus}, {"ui", local->ui},
                {"fill", local->fill}} : cluster::Json{{"local", false}};
        } else if (cmd == "complete") {
            const std::string id = cluster::control_detail::arg_(request, "session", GLOBAL_ID);
            data = cluster::Json::array();
            for (const cluster::Candidate& c: cluster::completion_provider(manager, [id]() {return id;})(static_cast<cluster::CompletionKind>(request.value("kind", 0)),
                    request.value("query", std::string())))
                data.push_back({{"value", c.value}, {"label", c.label}, {"description", c.description}, {"directory", c.directory}, {"source", c.source}, {"cost", c.cost}});
        } else if (cmd == "face") {
            // the face of the app now (the web page, xcluster icon, a status bar)
            const cluster::AppFace face = manager.appFace(false);
            data = {{"name", cluster::face_name(face.face)}, {"text", cluster::face_text(face.face)}, {"badge", face.badge}, {"urgent", face.urgent},
                {"svg", cluster::face_svg(face.face, face.badge, face.urgent)}};
        } else if (cmd == "mcp_off") {
            data = cluster::Json::array();
            for (const auto &[tool, on]: manager.config().mcpTools)
                if (!on) data.push_back(tool);
            if (manager.config().questions != "xcluster") data.push_back("ask"); // AskUserQuestion of the agent instead
        } else if (cmd == "helper") { // the helper chat (a prompt starting with ?): the interfaces and the page, never an agent
            if (from_global || from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the helper chat is the user's");
            const std::string action = cluster::control_detail::arg_(request, "action", "state");
            if (action == "say") data = {{"done", manager.helper().say(cluster::control_detail::arg_(request, "text"), cluster::control_detail::arg_(request, "session"))}};
            else if (action == "stop") data = {{"done", manager.helper().stop()}};
            else if (action == "state") {
                data = manager.helper().json();
                data["now"] = cluster::now_ms(); // the time asked counted by the clock of the core, not the one of a phone
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "helper: action say | stop | state");
            }
        } else if (cmd == "improve") { // the prompt being written rewritten by a small model, never sent: the interfaces and the page only
            if (from_global || from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "improving a prompt is the user's");
            const std::string action = cluster::control_detail::arg_(request, "action", "state");
            if (action == "start") data = {{"id", manager.improver().start(cluster::control_detail::arg_(request, "text"), cluster::control_detail::arg_(request, "session"), request.value("translate", false))}};
            else if (action == "state") data = manager.improver().json(cluster::control_detail::arg_(request, "id"));
            else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "improve: action start | state");
        } else if (cmd == "autonome") {
            // the autonomous mode: its state; on (an interface, the global session once the user said yes); quit: an interface only, the
            // user's second confirmation in it
            const std::string action = request.value("action", std::string("state"));
            if (from_sub && action != "state") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the autonomous mode is the user's");
            if (action == "ask") { // its activation popup: the options chosen, confirmed by the user
                const std::string done = manager.autonomeAsk(cluster::control_detail::arg_(request, "session"));
                data = {{"message", done.empty() && answered_in_text ? std::string("choose its options in the popup") : done}};
            } else if (action == "aside") { // mixed: a question the global session leaves to the user, listed at the return
                data = {{"done", manager.autonomeAside(cluster::control_detail::arg_(request, "session"), cluster::control_detail::arg_(request, "request_id"), cluster::control_detail::arg_(request, "why"))}};
            } else if (action == "start") {
                data = manager.autonomeStart(request.value("options", cluster::Json::object()), from_global ? "the global session" : request.value("by", std::string("user")));
            } else if (action == "stop") {
                if (from_global || from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "only the user quits the autonomous mode "
                    "(its dashboard, two confirmations)");
                data = manager.autonomeStop(request.value("confirm", std::string()) == "quit");
            } else {
                data = manager.autonome();
            }
        } else if (cmd == "code_mode") {
            // the code mode of the MCP of the global session: what its server lists (asked every few seconds), the profile with report
            if (from_sub || from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the code mode is the global session's");
            if (request.value("beat", false)) manager.mcpBeat(cluster::now_ms()); // the MCP server of the global session alive
            data = manager.codeMode().state(manager.config().mcpCodeMode, manager.globalBypass());
            data["brief"] = manager.codeMode().brief(manager.config().mcpCodeMode);
            if (request.value("report", false) == true) data["profile"] = manager.codeMode().report();
        } else if (cmd == "code_mode_record") { // a call of the global session (its MCP server tells it); close: its turn over
            if (from_sub || from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the code mode is the global session's");
            manager.codeMode().record(request);
            if (request.value("close", false) == true) manager.codeMode().close();
        } else if (cmd == "shell_alias") {
            // the alias registry: listed, and decided by a session within [agent] alias_rights (the user: the settings page)
            if (cluster::control_detail::arg_(request, "action", "list") == "decide") {
                const std::optional<cluster::Snapshot> asker = from_sub ? manager.snapshot(owner) : std::nullopt;
                const std::string by = from_sub ? "session:" + (asker ? asker->spec.name : owner) : from_global ? std::string("session:global") : std::string("user");
                data = {{"done", cluster::alias_decide(cluster::control_detail::arg_(request, "name"), cluster::control_detail::arg_(request, "decision"), by,
                    cluster::control_detail::arg_(request, "note"), manager.config().aliasRights)}};
            } else {
                const std::string name = cluster::control_detail::arg_(request, "name");
                data = cluster::Json::array();
                for (const cluster::Alias& a: cluster::alias_list(true)) // one asked, else those nobody decided which are not plain shortcuts
                    if (name.empty() ? a.decision == "undecided" && a.category != "shortcut" : a.name == name)
                        data.push_back({{"name", a.name}, {"value", a.value}, {"category", a.category}, {"applies", a.decision == "undecided" ? a.standard : a.decision},
                            {"decision", a.decision}, {"by", a.by}, {"note", a.note}});
            }
        } else if (cmd == "code_profile_list") {
            // the profiles of the code mode: their header, the custom servers each one applies to (by its name), the route it gives
            data = cluster::Json::array();
            const cluster::Json servers = cluster::mcp_servers(manager.config().mcpServers);
            for (const cluster::CodeProfile& p: cluster::code_profiles()) {
                cluster::Json applies = cluster::Json::array();
                for (const auto &[name, spec]: servers.items())
                    if (cluster::code_profile_applies(p, name, {})) applies.push_back(name);
                data.push_back({{"name", p.name}, {"server", p.server}, {"tools", p.tools}, {"mode", p.mode}, {"shipped", p.shipped}, {"path", p.path.string()}, {"applies_to", applies}});
            }
        } else if (cmd == "code_profile_read") {
            const std::string name = cluster::control_detail::arg_(request, "name");
            const std::vector<cluster::CodeProfile> profiles = cluster::code_profiles();
            const auto it = std::find_if(profiles.begin(), profiles.end(), [&name](const cluster::CodeProfile& p) {return p.name == name;});
            if (it == profiles.end()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no profile " + name + " (code_profile_list)");
            data = {{"name", it->name}, {"path", it->path.string()}, {"shipped", it->shipped}, {"text", it->text}};
        } else if (cmd == "code_profile_write") {
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the profiles are written by the sessions or in their folder");
            const std::filesystem::path path = cluster::code_profile_write(cluster::control_detail::arg_(request, "name"), cluster::control_detail::arg_(request, "text"));
            data = {{"path", path.string()}, {"routes", cluster::code_routes_text(manager.config())},
                {"note", "written; its notes show the first time its server comes up, a mode: is taken at the next start of the global session"}};
        } else if (cmd == "review_request") {
            // a cross review: of any session (the user, the global session), of its category (a sub-global), of itself (a sub-session)
            std::string target = cluster::control_detail::arg_(request, "session");
            if (from_sub && target.empty()) target = owner;
            if (target.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "session: the one whose changes are reviewed");
            data = {{"task", manager.reviewRequest(manager.resolve(target), cluster::control_detail::arg_(request, "focus"), cluster::control_detail::arg_(request, "backend"))},
                {"told", "its answer goes to the session reviewed as [review by ...]; the session checks and fixes"}};
        } else if (cmd == "image_generate") {
            data = cluster::control_detail::image_generate_(manager, request, from_sub ? owner : GLOBAL_ID);
        } else if (cmd == "lead_spawn") {
            if (from_sub || from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a sub-global is started by the global session or the user");
            data = cluster::control_detail::lead_spawn_(manager, request, from_global);
        } else if (cmd == "promote" || cmd == "demote" || cmd == "split" || cmd == "reparent") {
            data = cluster::control_detail::tree_move_(manager, request, asker);
        } else if (cmd == "request_split") {
            data = cluster::control_detail::request_split_(manager, request, asker);
        } else if (cmd == "lead_push") {
            if (!from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "lead_push: a sub-global only (the user pushes in their shell)");
            data = cluster::control_detail::lead_push_(manager, request, owner);
        } else if (cmd.starts_with("skill_")) {
            data = cluster::control_detail::skill_cmd_(manager, request, cmd, from_sub ? owner : cluster::control_detail::arg_(request, "session", GLOBAL_ID), from_web);
        } else if (cmd == "code_mode_reset") { // the profile forgotten: the user's
            if (from_sub || from_web || from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the profile of the code mode is reset by the user (Settings > MCP)");
            manager.codeMode().reset();
        } else if (cmd == "question_sizes") { // the sizes of the popup the user allows (told in the description of the tool ask)
            data = {{"questions", manager.config().questionCount}, {"options", manager.config().questionOptions}, {"categories", manager.config().questionCategories}};
        } else if ((cmd == "question_ask" || cmd == "question_wait" || cmd == "question_cancel") && !from_sub && !from_global) {
            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the tool ask is for the agents of the sessions (their MCP) only");
        } else if (cmd == "question_ask") {
            // a question of an agent through the tool ask (the session of its MCP: a sub-session, else the global one)
            if (manager.config().questions != "xcluster")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the tool ask is off ([agent] questions = claude): use AskUserQuestion");
            data = {{"id", manager.askTool(from_sub ? owner : std::string(GLOBAL_ID), request.value("questions", cluster::Json()), request.value("update", std::string()),
                request.value("reply", std::string()), request.value("categories", cluster::Json()))}};
        } else if (cmd == "question_wait") {
            data = manager.askToolWait(cluster::control_detail::arg_(request, "id"), static_cast<int>(request.value("seconds", 50)), from_sub ? owner : std::string(GLOBAL_ID));
        } else if (cmd == "question_cancel") {
            manager.askToolCancel(cluster::control_detail::arg_(request, "id"), from_sub ? owner : std::string(GLOBAL_ID));
        } else if (cmd == "list") {
            // filters: category, tag (several: all of them), state (open: the live sessions, default | archived / trash | all | a state: working, idle...)
            const std::string lead = from_sub ? cluster::control_detail::lead_of_(manager, owner) : std::string(); // a sub-global: its category only
            const std::string category = lead.empty() ? cluster::clean_label(request.value("category", std::string())) : lead;
            std::vector<std::string> wantedTags = cluster::split_tags(request.value("tag", std::string()));
            for (const std::string& tag: request.value("tags", std::vector<std::string>()))
                wantedTags.push_back(cluster::clean_label(tag));
            const std::string state = cluster::lower(request.value("state", std::string("open")));
            // the taxonomy: a category / tag also matches the sessions under the labels below it (descendants: false, only itself);
            // under: every session below a node of the taxonomy
            const cluster::Taxonomy taxonomy = manager.taxonomy();
            const bool below = request.value("descendants", true);
            const std::string under = cluster::clean_label(request.value("under", std::string()));
            const std::function<bool(const cluster::SessionSpec&)> matches = [&](const cluster::SessionSpec& spec) {
                if (!under.empty() && !taxonomy.under(spec, under, below)) return false;
                if (!category.empty() && !taxonomy.scope(category, below).contains(spec.category)) return false;
                return std::all_of(wantedTags.begin(), wantedTags.end(), [&](const std::string& tag) {
                    const std::set<std::string> accepted = taxonomy.scope(tag, below);
                    return std::any_of(spec.tags.begin(), spec.tags.end(), [&accepted](const std::string& own) {return accepted.contains(own);});
                });
            };
            data = cluster::Json::array();
            if (state != "archived" && state != "trash")
                for (const cluster::Snapshot& snap: manager.list(request.value("global", true)))
                    if (matches(snap.spec) && (state == "open" || state == "all" || state == cluster::state_name(snap.state))) {
                        data.push_back((from_global || from_sub) && !request.value("detail", false) ? cluster::control_detail::brief_(manager.toJson(snap, false), from_global && manager.config().labelHints) : manager.toJson(snap, false));
                        if (request.value("detail", false)) data.back()["report"] = manager.reportInfo(snap.spec.id);
                    }
            if (state == "archived" || state == "trash" || state == "all")
                for (const cluster::SessionSpec& spec: manager.trash())
                    if (matches(spec)) data.push_back({{"id", spec.id}, {"name", spec.name}, {"cwd", spec.cwd}, {"state", "archived"}, {"summary", spec.summary}, {"category", spec.category}, {"tags", spec.tags}});
        } else if (cmd == "translate") { // the translated view: the ones known, the others queued (an interface draws them next time)
            data = manager.translator().lookup(request.value("texts", cluster::Json::array()), cluster::control_detail::arg_(request, "part", "answers"));
            if (request.value("state", false)) data = {{"known", data}, {"state", manager.translator().state()}};
            if (request.contains("report") && request.value("origin", std::string()) != "web") // a report (.md): the path of its translation once whole ("" meanwhile)
                data = {{"report", manager.translator().report(cluster::control_detail::arg_(request, "report")).value_or("")}};
        } else if (cmd == "status" || cmd == "read") {
            const std::optional<cluster::Snapshot> snap = manager.snapshot(session());
            if (snap) {
                data = manager.toJson(*snap, true);
                data["report"] = manager.reportInfo(snap->spec.id); // its rule, and the last turn kept to itself
            }
        } else if (cmd == "spawn") {
            std::string backend = cluster::control_detail::arg_(request, "backend");
            if (manager.config().policy.team && backend.empty() && !cluster::control_detail::arg_(request, "role").empty()) // a team by roles: the backend of its role
                backend = cluster::policy_role(manager.config(), cluster::control_detail::arg_(request, "role"));
            std::string effort = cluster::control_detail::arg_(request, "effort");
            std::string wanted;         // the costly model / effort asked (applied once the user allows it)
            std::string wantedEffort;
            if (from_global) {
                // the policy: its default when nothing is asked, refused / asked when what is asked is not allowed / costly
                const cluster::PolicyConf& policy = manager.config().policy;
                const std::size_t slash = backend.find('/');
                std::string model = slash == std::string::npos ? std::string() : backend.substr(slash + 1);
                const std::string provider = slash == std::string::npos ? backend : backend.substr(0, slash);
                if (model.empty() && !policy.defaultModel.empty() && policy.modelMode != "free" && backend != "claude/" && provider.find('/') == std::string::npos) {
                    const std::string base = provider.empty() ? manager.config().backend.substr(0, manager.config().backend.find('/')) : provider;
                    if (base == "claude" || base == "anthropic" || base == "anthropic-api") model = policy.defaultModel;
                    if (!model.empty()) backend = base + "/" + model;
                }
                if (effort.empty() && !policy.defaultEffort.empty() && policy.effortMode != "free") effort = policy.defaultEffort;
                const cluster::PolicyVerdict verdict = cluster::policy_check(manager.config(), model, effort, "", "");
                if (verdict.kind == "refuse") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "refused by the policy: " + verdict.reason);
                if (verdict.kind == "ask") { // the session starts as the policy says, the costly part asked after
                    wanted = model;
                    wantedEffort = effort;
                    if (cluster::policy_costly_model(manager.config(), model)) {
                        backend = backend.substr(0, backend.find('/')); // not on the costly model yet: on the default of the policy, else the one of its agent
                        if (!policy.defaultModel.empty() && policy.modelMode != "free" && !cluster::policy_costly_model(manager.config(), policy.defaultModel))
                            backend += "/" + policy.defaultModel;
                    }
                    if (cluster::policy_costly_effort(manager.config(), effort)) effort.clear();
                    if (!cluster::policy_costly_model(manager.config(), model)) wanted.clear();
                    if (!cluster::policy_costly_effort(manager.config(), wantedEffort)) wantedEffort.clear();
                }
            }
            cluster::SpawnRequest made{cluster::control_detail::arg_(request, "cwd"), cluster::control_detail::arg_(request, "name"), backend, cluster::control_detail::arg_(request, "mode"), cluster::control_detail::arg_(request, "profile"), cluster::control_detail::arg_(request, "prompt"), effort, false, "", false, {}, "", from_global && request.value("reply", true), from_global && request.value("one_shot", false) && manager.config().archiveOneShot};
            made.origin = "mcp";
            made.context = cluster::control_detail::arg_(request, "context");
            made.oneTask = request.value("one_shot", false);
            made.role = cluster::control_detail::arg_(request, "role");
            made.report = cluster::control_detail::arg_(request, "report");
            made.kind = cluster::control_detail::arg_(request, "kind");
            if (request.contains("connectors") && request["connectors"].is_array()) // the claude.ai connectors it may use (a sub-session: none else)
                for (const cluster::Json& name: request["connectors"])
                    if (name.is_string() && !name.get<std::string>().empty()) made.connectors.push_back(name.get<std::string>());
            made.parent = cluster::control_detail::arg_(request, "parent").empty() ? asker : manager.resolve(cluster::control_detail::arg_(request, "parent")); // the child of the one asking, unless told
            if (!from_global && !from_sub) cluster::new_session_folder(manager, made); // you, no folder: a scratch annex, a global in the home...
            data = {{"id", manager.spawn(made)}};
            if (from_global && manager.config().labelHints)
                if (const std::optional<cluster::Snapshot> spawned = manager.snapshot(data["id"].get<std::string>())) {
                    if (spawned->spec.category.empty() && spawned->spec.tags.empty()) data["labels"] = "none: give it a category and tags (session_describe)";
                    else if (spawned->spec.labelsAuto) data["labels"] = "guessed: category " + (spawned->spec.category.empty() ? std::string("none") : spawned->spec.category)
                        + ", tags " + cluster::join_labels(spawned->spec.tags) + " (session_describe to change)";
                }
            if (from_global && manager.methodSpawned()) data["work_method_due"] = "the user enabled the detection of their work method: call work_method (action sample), then propose if their habits differ from the current one";
            if (!wanted.empty() || !wantedEffort.empty()) {
                const std::string asked = manager.modelChange(data["id"].get<std::string>(), wanted, wantedEffort, true);
                if (!asked.empty()) data["asked"] = asked + " (the session runs meanwhile on the policy default; the user answers in their interface)";
            }
        } else if (cmd == "send" && cluster::control_detail::arg_(request, "session") == TASKS_ID) {
            // the Tasks session (the web page): a /command, else a new task / reminder
            const std::string text = cluster::trim(cluster::control_detail::arg_(request, "text"));
            std::optional<cluster::ActionResult> local = cluster::run_slash(manager, TASKS_ID, text);
            if (!local) local = cluster::tasks_prompt(manager, text);
            if (local->error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, local->message);
            data = {{"id", TASKS_ID}, {"local", true}, {"message", local->message}, {"ui", local->ui}, {"focus", local->focus}, {"fill", local->fill}};
        } else if (cmd == "compact_ask") {
            data = {{"cost", manager.compactAsk(session(), request.value("only_cost", false) ? std::string() : cluster::control_detail::arg_(request, "text", "/compact"))}};
        } else if (cmd == "compact_go") {
            manager.compactGo(session());
        } else if (cmd == "send") {
            // a local /command (/clear, /model, /mode...) runs here like typed in the prompt, the others go to the agent
            const std::string id = session();
            const std::string text = cluster::control_detail::arg_(request, "text", cluster::control_detail::arg_(request, "prompt")); // "prompt": the name used by session_spawn
            if (cluster::trim(text).empty() && request.value("images", std::vector<std::string>()).empty())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "empty prompt: give the text to send in 'text'");
            if (request.value("raw", false) && !from_global && !from_sub) { // an interface of another process (the terminal of the page too, origin web: the page itself cannot ask it): its /commands already run, its images
                manager.noteSender(id, cluster::control_detail::arg_(request, "client"));
                if (!from_global) manager.userTouched(id);
                if (manager.config().languagePrompts && !cluster::trim(text).starts_with("/") && cluster::language_of(text) != "en") {
                    // [language] prompts: in English before the model (off by default); its own thread, the original sent when it fails
                    const bool force = request.value("force", false);
                    const std::vector<std::string> images = request.value("images", std::vector<std::string>());
                    const std::string origin = request.value("prompt_origin", std::string());
                    cluster::guarded([&manager, id, text, force, images, origin]() {
                        const std::string english = manager.translator().toEnglish(text);
                        manager.send(id, cluster::trim(english).empty() ? text : english, force, images, origin);
                    }).detach();
                    return {{"ok", true}, {"data", {{"id", id}, {"queued", true}, {"translating", true}}}};
                }
                manager.send(id, text, request.value("force", false), request.value("images", std::vector<std::string>()), request.value("prompt_origin", std::string()));
                return {{"ok", true}, {"data", {{"id", id}, {"queued", true}}}};
            }
            if (from_global) {
                // /model and /effort typed by the global session go through the same policy as session_set_model
                const std::string typed = cluster::trim(text);
                for (const char* command: {"/model", "/effort"}) {
                    const std::string head = std::string(command) + " ";
                    if (!typed.starts_with(head) || cluster::trim(typed.substr(head.size())).empty()) continue;
                    const std::string value = cluster::trim(typed.substr(head.size()));
                    const std::string asked = manager.modelChange(id, std::string(command) == "/model" ? value : "", std::string(command) == "/effort" ? value : "", true);
                    return {{"ok", true}, {"data", {{"id", id}, {"local", true}, {"message", asked.empty() ? std::string("done") : asked + " (asked to the user)"}}}};
                }
            }
            if (const std::string typed = cluster::trim(text); from_global || from_sub) {
                // the force stop and the release of a session stopped by force stay the user's
                if (typed.starts_with("/kill-session")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "/kill-session is the user's (the global session: session_interrupt with force)");
                if (typed.starts_with("/continue") || typed.starts_with("/retry")) cluster::control_detail::userReleases_(manager, id, true);
            }
            const std::optional<cluster::ActionResult> local = cluster::run_slash(manager, id, cluster::trim(text));
            if (local) {
                if (local->error) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, local->message);
                std::string message = local->message.empty() && local->ui != "helper" ? "done" : local->message;
                if (!local->ui.empty() && local->ui != "fill" && local->ui != "helper" && local->ui != "pick:share:" && !local->ui.starts_with("pick:delete:")) message += " (" + local->ui + ": only in the interface, not run)";
                return {{"ok", true}, {"data", {{"id", id}, {"local", true}, {"message", message}, {"ui", local->ui}, {"fill", local->fill}}}};
            }
            if (!from_global) manager.userTouched(id);
            const bool reply = request.value("reply", false) && id != GLOBAL_ID;
            if (reply) manager.replyTo(id); // before: a short turn could end before it is known
            // from the global session (MCP): marked, the sub-session answers it compact (sessions.md), not for a human
            const bool global = request.value("from", std::string()) == "global" && id != GLOBAL_ID;
            // the images of the prompt: the attachments of this session only (never a path given by a page); the files the global session attaches
            std::string sent = text;
            std::vector<std::string> images;
            for (const std::string& path: request.value("images", std::vector<std::string>()))
                if (const std::string mine = cluster::attach_resolve(manager.config(), id, path); !mine.empty()) images.push_back(mine);
            if (from_global && request.contains("attachments") && request["attachments"].is_array() && !request["attachments"].empty()) {
                const cluster::AttachConf& limits = manager.config().attach;
                if (!limits.globalAttach) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session may not attach files (settings: Attachments > The global session may attach)");
                if (static_cast<int>(request["attachments"].size()) > limits.globalMax)
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "at most " + std::to_string(limits.globalMax) + " attachments per prompt (settings)");
                const std::optional<cluster::Snapshot> target = manager.snapshot(id);
                std::vector<cluster::Attachment> linked;
                for (const cluster::Json& path: request["attachments"])
                    if (path.is_string()) linked.push_back(cluster::attach_link(manager.config(), manager.resolve(id), path.get<std::string>(), cluster::AttachScope::Global, target ? target->spec.cwd : ""));
                sent = cluster::attach_prompt(text, linked, images);
            }
            manager.send(id, global ? "[from the global session] " + sent : sent, request.value("force", false) && !from_global, images, from_global ? "mcp" : asker.empty() ? "" : "session");   // typed by the user (CLI, page): no origin; the limits of the user never lifted by the global session
            data = {{"id", id}, {"queued", true}, {"reply", reply ? "its answer comes back to you as a message [reply from ...] when done: no need to poll it" : "no"}};
            if (const std::optional<cluster::Snapshot> held = manager.snapshot(id); held && held->spec.halted)
                data["held"] = "the user stopped this session: your message waits in its queue until their next prompt";
        } else if (cmd == "wait") {
            // until the session is done (idle, nothing queued) or the time is over: its last answer only, not its context
            const std::string id = session();
            const int seconds = std::clamp(request.value("timeout", 100), 1, 110);
            const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
            std::optional<cluster::Snapshot> snap = manager.snapshot(id);
            const std::function<bool(void)> busy = [&snap]() {
                return snap && (snap->state == cluster::State::Working || snap->state == cluster::State::Waiting || snap->state == cluster::State::Starting || snap->queued > 0);
            };
            while (busy() && std::chrono::steady_clock::now() < end) {
                std::this_thread::sleep_for(std::chrono::milliseconds(400));
                snap = manager.snapshot(id);
            }
            if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session " + id);
            std::string answer;
            for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && answer.empty(); ++it)
                if (it->kind == cluster::EntryKind::Assistant && it->origin != "warm") answer = it->text; // never the "ok" of a keep-warm wake-up
            // how its last turn ended: finished, cancelled (interrupted before its answer), error, closed - only finished is done for good
            const std::string outcome = busy() ? std::string("running") : snap->state == cluster::State::Stopped ? std::string("closed")
                : snap->state == cluster::State::Error || !snap->lastError.empty() ? std::string("error") : snap->stopped ? std::string("cancelled") : std::string("finished");
            data = {{"id", id}, {"state", cluster::state_name(snap->state)}, {"done", !busy()}, {"outcome", outcome}, {"finished", outcome == "finished"},
                {"answer", cluster::head_utf8(answer, 6000)}};
            if (!snap->spec.global && !cluster::todo_report(*snap).empty()) data["todo"] = cluster::todo_report(*snap);
            if (outcome == "cancelled") data["note"] = "its last turn was interrupted before it finished: not done (send it again or ask what is left)";
            else if (outcome == "error") data["note"] = "its last turn ended with an error: not done (" + cluster::one_line(snap->lastError, 200) + ")";
            if (busy()) data["note"] = "still working: wait again, or send with reply and go on (its answer will come back)";
            if (snap->spec.halted) data["note"] = "stopped by the user: its queue waits for their next prompt, do not wait for it";
            if (const cluster::Permission* p = snap->firstAsked()) data["permission"] = p->tool + ": " + cluster::one_line(p->description, 200);
        } else if (cmd == "close") {
            manager.close(session());
        } else if (cmd == "restore") {
            data = {{"id", manager.restore(cluster::control_detail::arg_(request, "session"))}};
        } else if (cmd == "projects") {
            // the projects of the map of this computer matching a text (its name first): a new session on one
            data = cluster::Json::array();
            for (const cluster::Project& p: cluster::projects(cluster::control_detail::arg_(request, "query"))) {
                data.push_back({{"path", p.path}, {"name", p.name}, {"kind", p.kind}, {"branch", p.branch}, {"origin", p.origin}, {"by_name", p.byName}});
                if (data.size() >= 40) break;
            }
        } else if (cmd == "delete") {
            // a session deleted for good (closed, out of the trash): only confirmed
            if (!(request.contains("confirmed") && (request["confirmed"] == true || request["confirmed"] == "true")))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "confirm: delete it for good (its conversation gone)");
            const std::string id = manager.resolve(session());
            manager.close(id);
            manager.purge(id);
        } else if (cmd == "purge") {
            manager.purge(cluster::control_detail::arg_(request, "session"));
        } else if (cmd == "wipe") {
            // the sensitive wipe: the user only (never an agent, a sub-session nor the global session)
            if (from_sub || from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the wipe is the user's only");
            data = manager.wipe();
        } else if (cmd == "rename") {
            manager.rename(session(), cluster::control_detail::arg_(request, "name"));
        } else if (cmd == "apply") {
            // a model / mode / effort where asked (here, global, subs, all, new, a session); a model on contexts still loaded: asked
            // first (confirm: what it reads again, the page answers with confirmed)
            if (from_web && cluster::control_detail::arg_(request, "scope") == "new" && !cluster::web_may(manager.config(), "agent")) // the default of the next sessions: a setting of this computer
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const bool confirmed = request.contains("confirmed") && (request["confirmed"] == true || request["confirmed"] == "true");
            const std::pair<std::int64_t, int> reload = cluster::control_detail::arg_(request, "kind") == "model" && !confirmed
                ? cluster::model_reload(manager, cluster::control_detail::arg_(request, "value"), cluster::control_detail::arg_(request, "scope"), cluster::control_detail::arg_(request, "session", GLOBAL_ID)) : std::pair<std::int64_t, int>{0, 0};
            if (reload.first > 0)
                data = {{"confirm", "Change to " + cluster::control_detail::arg_(request, "value") + "? Its next turn reads the whole context again: " + cluster::human_tokens(reload.first) + " tokens used by "
                    + (reload.second > 1 ? std::to_string(reload.second) + " sessions" : std::string("this session")) + ", written to the cache of the new model at full price "
                    + "(the old model keeps it cached)."}, {"tokens", reload.first}, {"sessions", reload.second}};
            else data = {{"done", manager.applyTo(cluster::control_detail::arg_(request, "kind"), cluster::control_detail::arg_(request, "value"), cluster::control_detail::arg_(request, "scope"), cluster::control_detail::arg_(request, "session", GLOBAL_ID))}};
        } else if (cmd == "shell_share") {
            data = {{"done", manager.shareShell(session(), cluster::control_detail::arg_(request, "choice"))}};
        } else if (cmd == "shell") {
            if (from_web && !manager.config().web.shell) // the page (its terminal too): only when the computer allows it
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the shell from the page is off (settings of the computer: Web > Shell from the page)");
            data = manager.shell(session(), cluster::control_detail::arg_(request, "command"));
        } else if (cmd == "agents") {
            // the sub-agents of a session (with their activity), or of every session (without it)
            const std::string id = cluster::control_detail::arg_(request, "session");
            data = cluster::Json::array();
            for (const cluster::Snapshot& s: manager.listLight(true)) {
                if (!id.empty() && s.spec.id != manager.resolve(id)) continue;
                for (const cluster::SubAgent& a: s.agents) {
                    cluster::Json item = a;
                    item["session"] = s.spec.id;
                    item["session_name"] = s.spec.global ? std::string("global") : s.spec.name;
                    if (id.empty()) item.erase("entries");
                    if (!id.empty() && !a.outputFile.empty()) { // a shell: the end of its output
                        item["output"] = cluster::clean_utf8(cluster::read_end(a.outputFile, 6000));
                    }
                    data.push_back(item);
                }
            }
        } else if (cmd == "agent_stop") {
            manager.stopAgent(cluster::control_detail::arg_(request, "session"), cluster::control_detail::arg_(request, "task"));
            data = {{"stopping", true}};
        } else if (cmd == "work") {
            // the background work of a session by kind (the panel of the page): agents, shells, monitors and wake-ups, heavy jobs
            const std::optional<cluster::Snapshot> s = manager.snapshot(session());
            if (!s) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no such session");
            data = cluster::background_collect(*s, manager.jobsState(), manager.schedules(), cluster::now_ms(), cluster::background_tail);
        } else if (cmd == "send_next") {
            const std::string target = session();
            cluster::control_detail::userReleases_(manager, target, from_global || from_sub);
            manager.sendNext(target, request.value("at", 0));
        } else if (cmd == "resume") {
            if (from_global || from_sub) cluster::control_detail::userReleases_(manager, session(), true);
            data = {{"done", manager.resume(cluster::control_detail::arg_(request, "session"))}};
        } else if (cmd == "describe") {
            // the description (text; none given with labels: kept) and / or the category and tags (given by the global session or the user)
            const bool labels = request.contains("category") || request.contains("tags") || request.contains("add_tags") || request.contains("remove_tags");
            if (request.contains("text") || !labels) manager.describe(cluster::control_detail::arg_(request, "session"), request.value("text", std::string())); // the trash too
            if (labels) {
                const std::function<std::vector<std::string>(const char*)> words = [&request](const char* key) {
                    if (!request.contains(key)) return std::vector<std::string>();
                    if (request[key].is_array()) return request[key].get<std::vector<std::string>>();
                    return cluster::split_tags(request[key].is_string() ? request[key].get<std::string>() : std::string());
                };
                manager.label(cluster::control_detail::arg_(request, "session"), request.contains("category") ? std::optional<std::string>(request.value("category", std::string())) : std::nullopt,
                    request.contains("tags") ? std::optional<std::vector<std::string>>(words("tags")) : std::nullopt, words("add_tags"), words("remove_tags"));
            }
        } else if (cmd == "taxonomy") {
            // the forest of the categories / tags: list (default) | set_parent (node, parent: none = under global) | rename (node, to) | delete (node, strip)
            // | merge (node, into); the global session only when the setting allows it
            const std::string action = cluster::control_detail::arg_(request, "action", "list");
            if (action != "list") {
                if (from_global && !manager.config().taxonomyEdit)
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the global session may not edit the taxonomy (setting "
                        "\"Global session can edit the taxonomy\" is off): tell the user, they set the parent by hand (graph, palette, xcluster taxonomy)");
                std::string other = cluster::control_detail::arg_(request, "to");
                if (other.empty()) other = cluster::control_detail::arg_(request, "parent");
                if (other.empty()) other = cluster::control_detail::arg_(request, "into");
                manager.taxonomyEdit(action, cluster::control_detail::arg_(request, "node"), other, request.value("strip", false));
            }
            data = manager.taxonomyJson();
            cluster::Json labels = cluster::Json::object(); // every label used by a live session, with its number of sessions
            for (const cluster::Snapshot& snap: manager.list(false)) {
                std::set<std::string> own(snap.spec.tags.begin(), snap.spec.tags.end());
                if (!snap.spec.category.empty()) own.insert(snap.spec.category);
                for (const std::string& label: own)
                    labels[label] = labels.value(label, 0) + 1;
            }
            data["labels"] = labels;
        } else if (cmd == "work_method") {
            // read (default), sample (the habits of the user, for the detection) or propose (the user answers Allow / Deny); never written here
            const std::string action = cluster::control_detail::arg_(request, "action", "read");
            if (action == "read") {
                data = manager.methodJson();
            } else if (action == "sample") {
                data = manager.methodSample(static_cast<std::size_t>(request.value("max", 10)));
            } else if (action == "propose") {
                data = {{"asked", manager.methodPropose(cluster::control_detail::arg_(request, "preset"), cluster::control_detail::arg_(request, "text"), cluster::control_detail::arg_(request, "reason"))},
                    {"note", "the user answers in their interface; the answer comes back to you as a message"}};
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "work_method: action read | sample | propose");
            }
        } else if (cmd == "mode") {
            const std::string mode = cluster::control_detail::arg_(request, "mode");
            const std::string rule = cluster::control_detail::arg_(request, "report");
            const std::string subscribe = cluster::control_detail::arg_(request, "subscribe");
            const std::string jobs = cluster::control_detail::arg_(request, "jobs");
            const bool report = !rule.empty() || !subscribe.empty() || !jobs.empty();
            if (!mode.empty() || !report) manager.setMode(session(), mode);
            if (report) { // what of it reaches who started it: theirs (or the user's) to set, not the session's own
                if (from_sub && manager.resolve(session()) == owner)
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "report: who started a session sets it, not the session itself");
                data = {{"message", manager.setReport(session(), from_sub ? owner : asker.empty() ? std::string(GLOBAL_ID) : asker, rule, subscribe, jobs)}};
            }
        } else if (cmd == "connectors") {
            std::vector<std::string> names;
            if (request.contains("connectors") && request["connectors"].is_array())
                for (const cluster::Json& name: request["connectors"])
                    if (name.is_string() && !name.get<std::string>().empty()) names.push_back(name.get<std::string>());
            data = {{"message", manager.connectors(session(), names)}};
        } else if (cmd == "model") {
            // the model and / or the effort of a session (the same conversation started again); none: the current ones and the choices
            const std::string id = session();
            // from the global session: the policy of the user (refused, allowed, or asked first when costly)
            const std::string asked = manager.modelChange(id, cluster::control_detail::arg_(request, "model"), cluster::control_detail::arg_(request, "effort"), from_global);
            const cluster::ModelInfo info = cluster::model_info(manager, id);
            data = {{"id", id}, {"driver", info.driver}, {"model", info.model}, {"effort", info.effort.empty() ? "default" : info.effort},
                {"models", cluster::Json::array()}, {"efforts", info.efforts}};
            if (!asked.empty()) data["asked"] = asked + " (the user answers in their interface; the answer comes back to you as a message)";
            for (const auto &[model, description]: info.models)
                data["models"].push_back({{"model", model}, {"description", description}});
        } else if (cmd == "usage") {
            manager.usageRefresh(); // what grew since, the account (in the background: the next read has it)
            data = manager.usageJson(cluster::control_detail::arg_(request, "vendor"));
            // by scope: a session (asked, or the one that asks), this run, the windows of the account
            const std::string scoped = cluster::control_detail::arg_(request, "session").empty() ? owner : cluster::control_detail::arg_(request, "session");
            for (cluster::Json& item: data)
                if (item.is_object()) item["scopes"] = manager.usageScopes(item.value("vendor", std::string()), scoped);
        } else if (cmd == "cluster_info") {
            data = cluster::control_detail::cluster_info_(manager);
        } else if (cmd == "config_files") {
            data = cluster::Json::array();
            for (const cluster::control_detail::ConfigFile& file: cluster::control_detail::config_files_(manager)) {
                std::error_code error;
                data.push_back({{"name", file.name}, {"path", file.path.string()}, {"what", file.what}, {"applied", file.applied},
                    {"editable", file.editable && (!from_global || file.globalMay)}, {"exists", std::filesystem::exists(file.path, error)}});
            }
        } else if (cmd == "config_read") {
            if (from_web && !cluster::web_may(manager.config(), "config")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const cluster::control_detail::ConfigFile file = cluster::control_detail::config_file_(manager, cluster::control_detail::arg_(request, "name"));
            if (from_global || from_web) cluster::control_detail::config_file_gate_(file);
            std::ifstream in(file.path);
            std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (content.size() > 200000) content = cluster::head_utf8(content, 200000);
            data = {{"name", file.name}, {"path", file.path.string()}, {"content", content}};
        } else if (cmd == "config_write") {
            // the whole file replaced (read it first); config.toml checked before; the global prompt: started again after the turn
            if (from_web && !cluster::web_may(manager.config(), "config")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const cluster::control_detail::ConfigFile file = cluster::control_detail::config_file_(manager, cluster::control_detail::arg_(request, "name"));
            if (from_global || from_web) cluster::control_detail::config_file_gate_(file);
            if (!file.editable) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, file.name + " is read only (" + file.what + ")");
            if (from_global && !file.globalMay)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the user did not let the global session rewrite "
                    + std::string(file.name == "global_prompt" ? "its own system prompt (settings page > Sessions > Global session can rewrite its own system prompt)"
                    : "the system prompt of the sub-sessions (settings page > Sessions > Global session can rewrite the system prompt of the sub-sessions)")
                    + ": give them the text, they edit it (Ctrl+K, edit the system prompt)");
            const std::string content = cluster::control_detail::arg_(request, "content");
            if (file.name == "config") {
                const std::string error = cluster::Config::check(content);
                if (!error.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "config.toml not written, invalid TOML: " + error);
                if (from_global) { // the protected settings: the user alone
                    std::ifstream old(file.path);
                    const std::string before((std::istreambuf_iterator<char>(old)), std::istreambuf_iterator<char>());
                    const std::vector<std::string> changed = cluster::protected_changes(before, content);
                    if (!changed.empty()) {
                        std::string list;
                        for (const std::string& key: changed)
                            list += (list.empty() ? "" : ", ") + key;
                        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "config.toml not written: " + list
                            + " changed by the user only, in the settings page of xcluster: ask them (settings_set for the other options)");
                    }
                }
            }
            if (from_global) manager.changedBy(GLOBAL_ID); // its own change: never told to it
            cluster::write_text(file.path, content); // whole or not at all (a config read half written: its defaults)
            if (file.name == "global_prompt") manager.restartGlobalAfterTurn();
            manager.notice(GLOBAL_ID, cluster::short_path(file.path.string()) + " written by the global session");
            data = {{"name", file.name}, {"path", file.path.string()}, {"applied", file.applied}};
        } else if (cmd == "restart_behind") { // Settings > Overview > Restart, /update, session_update: the settings waiting, applied now
            const std::string only = request.value("session", std::string());
            data = manager.restartBehind(request.value("apply", true), only, request.value("ask", false) || (from_global && only.empty()));
        } else if (cmd == "machine_sync") {
            if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the computer is mapped from the computer only");
            manager.requestMachineSync();
            data = {{"asked", "the question is shown in the interface: the user answers it (the scan then runs, its progress shown)"}};
        } else if (cmd == "allow") {
            if (from_global || from_sub) { // the core's own questions are the user's; so are the global session's own ones
                std::string rid = cluster::control_detail::arg_(request, "request_id");
                if (rid.empty() && request.contains("answers")) // none given: the one answerQuestions would take
                    if (const std::optional<cluster::Snapshot> snap = manager.snapshot(session()))
                        for (const cluster::Permission& p: snap->permissions)
                            if (p.tool == "AskUserQuestion" && !p.hidden) {
                                rid = p.requestId;
                                break;
                            }
                if (rid.starts_with("core-q") || (rid.starts_with("core-ask-") && manager.resolve(session()) == GLOBAL_ID))
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: this question is the user's (no session answers it)");
                if (from_global && request.contains("answers") && manager.asking().cancelledGlobal(rid))
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the user cancelled what they asked you about these questions: do not answer them");
            }
            const std::string filled = from_global && request.contains("answers") ? manager.asking().filledBy(cluster::control_detail::arg_(request, "request_id"), request["answers"],
                request.value("notes", cluster::Json::object())) : std::string(); // the user gave them to it from the popup: filled there, they submit
            if (!filled.empty()) data = {{"filled", filled}, {"sent", false}, {"note", "filled in the user's popup on its review: the user checks and submits (nothing sent yet)"}};
            else if (request.contains("answers") && request["answers"].is_object()) manager.answerQuestions(session(), cluster::control_detail::arg_(request, "request_id"), request["answers"]);
            else {
                // a refusal of a session, not of the user: the one refused told who, so that it reports it rightly
                const std::string behavior = cluster::control_detail::arg_(request, "behavior", "allow");
                const std::string reason = cluster::control_detail::arg_(request, "reason");
                const std::string refusal = behavior != "deny" || (!from_global && !from_sub) ? std::string()
                    : std::string(from_global ? "Refused by the global session" : "Refused by your lead session") + " (xcluster), not by the user"
                        + (reason.empty() ? std::string() : ": " + reason) + ". Do not try it again as it is: say in your answer what was refused and why you needed it.";
                manager.answer(session(), cluster::control_detail::arg_(request, "request_id"), behavior, refusal);
            }
        } else if (cmd == "interrupt" || cmd == "kill_session") {
            const std::string target = session();
            if (cmd == "kill_session" || request.value("force", false)) {
                // a forced stop: the user's, or the global session's on another one
                if (from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a sub-session may not force a stop: the user types /kill-session");
                if (from_global && target == asker) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not on yourself: the user types /kill-session");
                data = {{"message", manager.killSession(target)}};
            } else
                manager.interrupt(target);
        } else if (cmd == "cd") {
            manager.cd(session(), cluster::control_detail::arg_(request, "cwd"));
        } else if (cmd == "trash") {
            data = cluster::Json::array();
            for (const cluster::SessionSpec& spec: manager.trash())
                data.push_back({{"id", spec.id}, {"name", spec.name}, {"cwd", spec.cwd}, {"backend", spec.backend}, {"deleted", spec.deleted}, {"summary", spec.summary}, {"category", spec.category}, {"tags", spec.tags}});
        } else if (cmd == "task_add") {
            const std::string by = from_sub ? owner : request.value("origin", std::string()) == "mcp" ? std::string(GLOBAL_ID) : cluster::control_detail::arg_(request, "by"); // a sub-session, the global session (MCP), else you
            cluster::Json options = request;
            if (from_sub && cluster::control_detail::arg_(request, "target").empty() && !cluster::control_detail::spawns_(request)) options["target"] = owner; // for itself: after its turn
            data = {{"id", manager.addTaskJson(options, by)}};
        } else if (cmd == "fanout") {
            data = manager.fanout(request);
        } else if (cmd == "group_status") {
            data = manager.groupStatus(request.value("group", std::string()));
        } else if (cmd == "group_cancel") {
            manager.groupCancel(cluster::control_detail::arg_(request, "group"), request.value("interrupt", false));
        } else if (cmd == "task_list") {
            data = cluster::Json::array();
            const bool all = request.value("archived", false); // the finished ones leave the list after a while (like the interfaces)
            const std::string wanted = cluster::control_detail::arg_(request, "status");
            for (const cluster::Task& t: manager.tasks()) {
                if ((t.archived && !all) || !cluster::control_detail::task_mine_(t, owner, from_sub) || (!wanted.empty() && t.status != wanted) || (!cluster::control_detail::arg_(request, "id").empty() && t.id != cluster::control_detail::arg_(request, "id"))) continue;
                data.push_back(manager.taskJson(t));
            }
        } else if (cmd == "background") {
            if (from_web || from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the core is kept in background by its interfaces only");
            manager.setBackground(true);
            data = {{"busy", manager.busy()}};
        } else if (cmd == "notify") {
            const bool sent = manager.notifyDesktop(cluster::control_detail::arg_(request, "title", "xcluster"), cluster::control_detail::arg_(request, "text"), request.value("urgent", false));
            data = {{"sent", sent}};
            if (!sent) data["note"] = "desktop notifications are off ([ui] notify)";
        } else if (cmd == "schedule_add") {
            const std::string by = from_sub ? owner : request.value("origin", std::string()) == "mcp" ? std::string(GLOBAL_ID) : cluster::control_detail::arg_(request, "by");
            data = manager.addScheduleJson(from_sub ? cluster::control_detail::sub_schedule_(manager, request, owner) : request, by, request.value("dry_run", false));
        } else if (cmd == "schedule_list") {
            data = cluster::Json::array();
            const bool all = request.value("archived", false);
            for (const cluster::Schedule& w: manager.schedules())
                if ((all || !w.archived) && cluster::control_detail::schedule_mine_(w, owner, from_sub) && (cluster::control_detail::arg_(request, "id").empty() || w.id == cluster::control_detail::arg_(request, "id"))) data.push_back(manager.scheduleJson(w));
        } else if (cmd == "schedule_edit") {
            cluster::control_detail::ensure_schedule_(manager, cluster::control_detail::arg_(request, "id"), owner, from_sub);
            data = manager.scheduleEdit(cluster::control_detail::arg_(request, "id"), from_sub ? cluster::control_detail::sub_schedule_(manager, request, owner) : request);
        } else if (cmd == "schedule_cancel") {
            cluster::control_detail::ensure_schedule_(manager, cluster::control_detail::arg_(request, "id"), owner, from_sub);
            data = {{"done", manager.scheduleAct(cluster::control_detail::arg_(request, "id"), "cancel", cluster::control_detail::arg_(request, "reason"), asker)}};
        } else if (cmd == "task_cancel") {
            cluster::control_detail::ensure_task_(manager, cluster::control_detail::arg_(request, "id"), owner, from_sub);
            data = {{"done", manager.taskAct(cluster::control_detail::arg_(request, "id"), "cancel", cluster::control_detail::arg_(request, "reason"), asker)}};
        } else if (cmd == "task_act") {
            cluster::control_detail::ensure_task_(manager, cluster::control_detail::arg_(request, "id"), owner, from_sub);
            data = {{"done", cluster::control_detail::arg_(request, "action") == "set" ? manager.taskSet(cluster::control_detail::arg_(request, "id"), request) : manager.taskAct(cluster::control_detail::arg_(request, "id"), cluster::control_detail::arg_(request, "action"), cluster::control_detail::arg_(request, "reason"), asker)}};
        } else if (cmd == "schedule_act") {
            cluster::control_detail::ensure_schedule_(manager, cluster::control_detail::arg_(request, "id"), owner, from_sub);
            data = {{"done", manager.scheduleAct(cluster::control_detail::arg_(request, "id"), cluster::control_detail::arg_(request, "action"), cluster::control_detail::arg_(request, "action") == "snooze" && request.contains("minutes") ? cluster::control_detail::arg_(request, "minutes") : cluster::control_detail::arg_(request, "reason"), asker)}};
        } else if (cmd == "sub_tools") {
            data = cluster::control_detail::sub_tools_(manager.config(), cluster::control_detail::drives_(manager, owner), cluster::control_detail::asks_jobs_(manager, owner));
            data["lead"] = cluster::control_detail::lead_of_(manager, owner);
        } else if (cmd == "todos") {
            // the todo list of each session (its TodoWrite now)
            data = cluster::Json::array();
            for (const cluster::Snapshot& s: manager.listLight(true))
                if (!s.todos.empty()) data.push_back({{"session", s.spec.id}, {"name", s.spec.global ? std::string("global") : s.spec.name}, {"todos", s.todos}});
        } else if (cmd == "search") {
            data = cluster::Json::array();
            const std::string only = cluster::control_detail::arg_(request, "session").empty() ? std::string() : manager.resolve(cluster::control_detail::arg_(request, "session"));
            for (const cluster::Hit& hit: manager.search(cluster::control_detail::arg_(request, "text")))
                if (only.empty() || hit.session == only) data.push_back({{"session", hit.session}, {"name", hit.name}, {"time", hit.time}, {"text", hit.text}});
            if (from_global || from_sub || request.contains("limit")) { // a model: the first hits, each cut (limit, max_chars)
                cluster::Json narrowed = request;
                narrowed["from"] = 0;
                narrowed["count"] = request.value("limit", 20);
                if (!request.contains("max_chars")) narrowed["max_chars"] = 400;
                const cluster::Json part = cluster::control_detail::narrow_(data, narrowed, "kind", true, 20);
                data = {{"hits", part["items"]}, {"total", part["total"]}};
            }
        } else if (cmd == "export") {
            const std::string markdown = manager.exportMarkdown(cluster::control_detail::arg_(request, "session"));
            const std::string path = cluster::control_detail::arg_(request, "path");
            // the global session: a .md / .txt file out of the hidden folders only (never ~/.bashrc, ~/.ssh/authorized_keys...)
            if ((from_global || from_web) && !path.empty() && (cluster::hidden_path(path) || !(path.ends_with(".md") || path.ends_with(".txt"))))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the global session and the page write .md / .txt files out of the "
                    "hidden folders only (" + path + "): give the markdown to the user, or another path");
            if (path.empty()) {
                data = {{"markdown", markdown}};
            } else {
                std::ofstream(cluster::expand_home(path)) << markdown;
                data = {{"path", cluster::expand_home(path).string()}};
            }
        } else if (cmd == "remote") {
            manager.setRemote(request.value("on", true));
            data = {{"remote", manager.remote()}};
        } else if (cmd == "ui_state") {
            const cluster::Config& config = manager.config();
            data = {{"shown", manager.active()}, {"layout", manager.ui("layout", config.layout)}, {"style", manager.ui("style", config.style)},
                {"remote", manager.remote()}, {"vim", manager.ui("vim", config.vim ? "true" : "false") == "true"},
                {"layouts", {"list", "grid", "tabs", "hub"}}, {"panels", {"skills", "tokens", "context", "cost", "usage", "git", "diff", "tools", "files"}}};
            data["styles"] = cluster::Json::array();
            for (const auto &[name, style]: config.styles)
                data["styles"].push_back(name);
        } else if (cmd == "ui_focus") {
            manager.requestFocus(cluster::control_detail::arg_(request, "session", "g"));
        } else if (cmd == "ui_layout") {
            const std::string layout = cluster::control_detail::arg_(request, "layout");
            if (layout != "list" && layout != "grid" && layout != "tabs" && layout != "hub")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "layout: list | grid | tabs");
            manager.setUi("layout", layout);
        } else if (cmd == "ui_style") {
            const std::string style = cluster::control_detail::arg_(request, "style");
            if (!manager.config().styles.contains(style)) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown style " + style);
            manager.setUi("style", style);
        } else if (cmd == "ui_panel") {
            manager.togglePanel(session(), cluster::control_detail::arg_(request, "panel"));
        } else if (cmd == "ui_pin_fold") { // the pinned item folded or not: for every session of its kind
            manager.pinFold(session(), request.value("folded", true));
        } else if (cmd == "settings_search") {
            // the settings matching a text: by their name far before their description, where it matched
            const std::vector<cluster::SettingsPage> pages = cluster::settings_pages(manager.config());
            data = cluster::Json::array();
            for (const cluster::SettingHit& hit: cluster::settings_search(pages, cluster::control_detail::arg_(request, "query"))) {
                const cluster::Setting& s = pages[hit.page].settings[hit.item];
                data.push_back({{"section", s.section}, {"key", s.key}, {"label", s.label}, {"page", pages[hit.page].title}, {"help", s.description},
                    {"matched", hit.name ? "name" : "description"}});
            }
        } else if (cmd == "token_stats") {
            // where the tokens go: a report (json, or text for a model / a page), or a file (md, rtk, json, html, pdf)
            const cluster::Json report = cluster::token_stats(manager, cluster::control_detail::arg_(request, "session"));
            const std::string format = cluster::control_detail::arg_(request, "format").empty() ? "rtk" : cluster::control_detail::arg_(request, "format");
            if (!cluster::control_detail::arg_(request, "export").empty()) data = {{"path", cluster::token_stats_export(report, cluster::control_detail::arg_(request, "export"), cluster::control_detail::arg_(request, "path"))}};
            else if (format == "json") data = report;
            else if (format == "rtk" || format == "md" || format == "html") data = cluster::token_stats_text(report, format, cluster::control_detail::arg_(request, "sections"));
            else throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "format: rtk, md, html or json");
        } else if (cmd == "stats") {
            // the Stats session: built / refreshed, shown on request
            data = {{"id", cluster::stats_open(manager, request.value("focus", false))}};
        } else if (cmd == "stats_note") {
            // a use counted for the Features page of the stats: a palette action, a /command (the interfaces), a bypass (the hooks of xcluster-run)
            const std::string kind = cluster::control_detail::arg_(request, "kind");
            if (kind != "palette" && kind != "slash" && kind != "bypass")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "kind: palette, slash or bypass");
            manager.statsRecord(kind, {{"name", cluster::one_line(cluster::control_detail::arg_(request, "name"), 80)}});
            data = {{"done", true}};
        } else if (cmd == "report_status") {
            // a sub-session tells whoever follows it now (its gate: subGate_, its own name only)
            if (!from_sub) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "report_status: a sub-session only");
            data = {{"done", manager.reportStatus(owner, cluster::control_detail::arg_(request, "text"), cluster::control_detail::arg_(request, "kind"), request.value("next", false))}};
        } else if (cmd == "play_sound") {
            // the soundboard of the Debug page: a sound of the notifications, on this computer
            data = {{"message", manager.playSound(cluster::control_detail::arg_(request, "sound", "all"))}};
        } else if (cmd == "showcase") {
            // the Debug page: everything xcluster can show, on the interface asking (its platform)
            const std::string done = cluster::showcase(manager, cluster::control_detail::arg_(request, "what", "all"), cluster::control_detail::arg_(request, "platform"));
            data = {{"message", done.empty() && answered_in_text ? std::string("shown in the interface: its popup") : done}};
        } else if (cmd == "services") {
            // its state, and the card of each one made here (the web page draws them as they are)
            data = cluster::services(manager);
            if (from_web && data.contains("web")) data["web"]["pin"] = ""; // the code of the web access: on the computer (a device that reads it lets a second one in)
            std::vector<std::string> names = {"service", "web", "core", "voice", "mcp", "outside", "processes", "profiles"};
            for (const cluster::Json& p: data["profiles"].value("profiles", cluster::Json::array()))
                names.push_back("profile:" + p.value("name", std::string()));
            for (const std::string& name: names) {
                cluster::Json lines = cluster::Json::array();
                for (const cluster::ServiceLine& l: cluster::service_lines(name, data))
                    lines.push_back({{"text", l.text}, {"kind", l.kind}});
                cluster::Json buttons = cluster::Json::array();
                for (const auto &[label, action]: cluster::service_buttons(name, data))
                    buttons.push_back({{"label", label}, {"action", action}, {"risky", cluster::service_risky(name, action)}});
                data["cards"][name] = {{"summary", cluster::service_summary(name, data)}, {"lines", lines}, {"buttons", buttons}};
            }
        } else if (cmd == "service_act") {
            if (from_web && !cluster::web_may(manager.config(), "services")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            if (from_web && cluster::control_detail::arg_(request, "service") == "core" && (cluster::control_detail::arg_(request, "action") == "log" || cluster::control_detail::arg_(request, "action") == "debug_log"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the logs are opened on the computer only");
            data = {{"message", cluster::service_act(manager, cluster::control_detail::arg_(request, "service"), cluster::control_detail::arg_(request, "action"))}};
        } else if (cmd == "failure") {
            // a failure answered: OK (gone), retry (run again)
            const std::string answer = request.value("answer", std::string("ok"));
            manager.failureAnswer(cluster::control_detail::arg_(request, "id"), answer == "retry" || answer == "other" ? answer : std::string("ok"));
            data = {{"done", true}};
        } else if (cmd == "failures") {
            data = manager.failures();
        } else if (cmd == "install_package") {
            // what a setting needs: installed here (the password window of the desktop)
            if (from_web && !cluster::web_may(manager.config(), "services")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            const std::string error = cluster::install_package(cluster::control_detail::arg_(request, "package"), &manager);
            if (!error.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, error);
            data = {{"done", cluster::control_detail::arg_(request, "package") + " installed"}};
        } else if (cmd == "settings_get") {
            // every option of the settings page: its section, key, value, choices and help
            const std::string section = cluster::control_detail::arg_(request, "section");
            data = cluster::Json::array();
            if (from_web && (section.empty() || section == "accounts")) manager.refreshAccounts(); // the settings page opened: asked again
            cluster::accounts_status_set(manager.accountsJson()); // the Accounts page: the providers and the spending as they are now
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& setting: page.settings)
                    if (section.empty() ? setting.section != "aliases" : section == setting.section) // the aliases (hundreds): asked by their section
                        data.push_back({{"section", setting.section}, {"key", setting.key}, {"label", setting.label}, {"value", setting.value(manager.config())},
                            {"problem", cluster::setting_requirement(manager, setting, setting.value(manager.config())).problem},
                            {"package", cluster::setting_requirement(manager, setting, setting.value(manager.config())).package},
                            {"web_editable", cluster::web_may(manager.config(), setting.section) && !(setting.section == "web" && setting.key == "settings")},
                            {"danger", [&setting]() {
                                cluster::Json d = cluster::Json::object(); // the dangerous values of a choice / a switch: their warning
                                std::vector<std::string> values = setting.choices;
                                if (setting.kind == cluster::SettingKind::Bool) values = {"true", "false"};
                                for (const std::string& v: values)
                                    if (const std::string w = cluster::setting_danger(setting, v); !w.empty()) d[v] = w;
                                return d;
                            }()},
                            {"choices", setting.choices}, {"help", setting.description}, {"at_next_start", setting.restart}, {"page", page.title},
                            {"greyed", setting.greyed ? setting.greyed(manager.config()) : std::string()}, // no effect now: why
                            {"kind", setting.kind == cluster::SettingKind::Bool ? "bool" : setting.kind == cluster::SettingKind::Int ? "int"
                                : setting.kind == cluster::SettingKind::Float ? "float" : setting.kind == cluster::SettingKind::Choice ? "choice"
                                : setting.kind == cluster::SettingKind::List ? "list" : setting.kind == cluster::SettingKind::Action ? "action" : "text"}});
        } else if (cmd == "settings_suggest") {
            // the values a text setting takes for what is typed (the page shows them as a list); the folders and programs of the computer only for its own interfaces
            data = cluster::Json::array();
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& setting: page.settings)
                    if (setting.section == cluster::control_detail::arg_(request, "section") && setting.key == cluster::control_detail::arg_(request, "key"))
                        for (const std::string& value: cluster::setting_suggestions(manager.config(), setting, cluster::control_detail::arg_(request, "typed"), !from_web))
                            data.push_back(value);
        } else if (cmd == "settings_set") {
            // one option written in config.toml (its comments kept), loaded again; the live ones of the interface follow
            const std::string section = cluster::control_detail::arg_(request, "section");
            const std::string key = cluster::control_detail::arg_(request, "key");
            const std::string value = cluster::control_detail::arg_(request, "value");
            const bool confirmed = request.contains("confirmed") && (request["confirmed"] == true || request["confirmed"] == "true");
            if (from_web && (!cluster::web_may(manager.config(), section) || (section == "web" && key == "settings")))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            if (from_global && cluster::setting_protected(section, key)) // the user alone (the tools of the global session never ask them)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: " + section + "." + key
                    + " is changed by the user only, in the settings page of xcluster (F9, Ctrl+K settings): ask them");
            for (const cluster::SettingsPage& page: cluster::settings_pages(manager.config()))
                for (const cluster::Setting& setting: page.settings)
                    if (setting.section == section && setting.key == key && value != setting.value(manager.config()) && !confirmed)
                        if (const std::string warning = cluster::setting_danger(setting, value); !warning.empty())
                            throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "confirm: " + warning);
            if (from_global) manager.changedBy(GLOBAL_ID); // its own change: never told to it
            const bool restart = cluster::settings_set(manager.config(), section, key, value);
            if (section == "ui" && (key == "layout" || key == "style" || key == "vim" || key == "group_by_category")) manager.setUi(key, value);
            (void)manager.config().reload();
            data = {{"value", value}, {"at_next_start", restart}};
        } else if (cmd == "notices") {
            data = cluster::Json::array();
            for (const cluster::Notice& n: manager.notices(30))
                data.push_back({{"time", n.time}, {"session", n.session}, {"text", n.text}, {"error", n.error}});
        } else if (cmd == "display") {
            // a rich display put in the transcript of a session (no prompt): {type, ...} or a text (markdown)
            cluster::Json display = request.contains("display") && request["display"].is_object() ? request["display"]
                : cluster::Json{{"type", "markdown"}, {"text", cluster::control_detail::arg_(request, "text")}};
            if (request.contains("title") && !display.contains("title")) display["title"] = cluster::control_detail::arg_(request, "title");
            if (from_global || from_web) // never a hidden file read or offered to the page (files to download, a picture read here, a folder listed...)
                if (const std::string hidden = cluster::control_detail::hidden_in_(display); !hidden.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown nor offered to download (" + hidden + ")");
            data = {{"id", manager.display(session(), display)}};
        } else if (cmd == "display_update") {
            // a display replaced (the steps of a long work, a progress, a checklist...), its id kept
            if (!request.contains("display") || !request["display"].is_object())
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "display_update: session, id, display {type, ...}");
            if (from_global || from_web)
                if (const std::string hidden = cluster::control_detail::hidden_in_(request["display"]); !hidden.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown nor offered to download (" + hidden + ")");
            manager.displayUpdate(session(), cluster::control_detail::arg_(request, "id"), request["display"]);
            data = {{"id", cluster::control_detail::arg_(request, "id")}};
        } else if (cmd == "upgrade") {
            // a newer xcluster installed: update / ignore / quit (the user, in an interface of this computer)
            if (from_web || from_global)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the update is chosen by the user, in a terminal or a window of xcluster");
            data = {{"done", manager.upgradeAct(cluster::control_detail::arg_(request, "action"))}};
        } else if (cmd == "shells") {
            data = manager.shells();
        } else if (cmd == "shell_kill") {
            data = {{"done", manager.shellKill(cluster::control_detail::arg_(request, "id", "all"))}};
        } else if (cmd == "models_policy") {
            data = manager.modelsPolicyJson();
        } else if (cmd == "plugins_refresh") { // a source (empty: every one) pulled now
            if (from_web && !cluster::web_may(manager.config(), "plugins"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            manager.pluginsRefresh(cluster::control_detail::arg_(request, "source"));
        } else if (cmd == "plugins") {
            data = manager.pluginsJson();
        } else if (cmd == "plugins_set") { // several ticks / sources at once (code of these sources runs as you: a web device only with [web] settings plugins)
            if (from_web && !cluster::web_may(manager.config(), "plugins"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            manager.pluginsSet(request.value("changes", cluster::Json::object()));
        } else if (cmd == "display_act") {
            data = {{"done", manager.displayAct(session(), cluster::control_detail::arg_(request, "id"), request)}};
        } else if (cmd == "display_get") {
            const std::optional<cluster::Json> d = manager.displayOf(session(), cluster::control_detail::arg_(request, "id"));
            if (!d) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no display " + cluster::control_detail::arg_(request, "id"));
            data = *d;
        } else if (cmd == "ask_preview") {
            // the picture of the preview of an option (a path, ![](path) or {"type": "image", "path"}): read here, the browser cannot reach the file; only a file
            // the question being asked names itself
            const std::optional<cluster::Ask> current = manager.asking().current();
            if (!current || request.value("question", -1) < 0 || request.value("question", -1) >= static_cast<int>(current->questions.size()))
                throw utils::exception::ErrorException(utils::exception::InternalCode::NotRunning, "no question");
            const cluster::Json options = current->questions[static_cast<std::size_t>(request.value("question", 0))].value("options", cluster::Json::array());
            const int at = request.value("option", -1);
            if (at < 0 || at >= static_cast<int>(options.size())) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "no such option");
            std::string source = cluster::trim(options[static_cast<std::size_t>(at)].value("preview", std::string()));
            const cluster::Json block = source.starts_with("{") ? cluster::json_parse(source, nullptr, false) : cluster::Json();
            if (block.is_object() && block.contains("path")) source = block.value("path", std::string());
            else if (source.starts_with("![") && source.find("](") != std::string::npos) source = source.substr(source.find("](") + 2, source.rfind(')') - source.find("](") - 2);
            if ((from_web || from_global) && cluster::hidden_path(cluster::trim(source)))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown");
            const cluster::Json prepared = cluster::display_prepare({{"type", "image"}, {"path", cluster::trim(source)}});
            data = {{"mime", prepared.value("mime", std::string())}, {"data", prepared.value("data", std::string())}};
        } else if (cmd == "ask") {
            // the question of an agent being answered (shared by the interfaces and the voice): choose, toggle, other, next, back, decline
            cluster::Asking& asking = manager.asking();
            (void)asking.check();
            if (from_global)
                if (const std::optional<cluster::Ask> current = asking.current(); current && current->requestId.starts_with("core-"))
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: this question is the user's (the global session never answers it)");
            const std::string action = cluster::control_detail::arg_(request, "action");
            if (action == "choose") asking.choose(request.value("option", 0));
            else if (action == "move") asking.move(request.value("delta", 1));
            else if (action == "type") asking.type(cluster::control_detail::arg_(request, "text"));
            else if (action == "erase") asking.erase();
            else if (action == "toggle") asking.toggle();
            else if (action == "reader") asking.reader(); // who reads a free text: the session of the popup / the global one
            else if (action == "vet") data = {{"why", asking.vet(request.value("question", std::size_t{0}), cluster::control_detail::arg_(request, "text"))}};
            else if (action == "other") asking.setOther(cluster::control_detail::arg_(request, "text"));
            else if (action == "back") asking.back();
            else if (action == "forward") data = {{"moved", asking.forward()}};
            else if (action == "decline") asking.decline();
            else if (action == "cancel") data = asking.cancel(cluster::control_detail::arg_(request, "what")); // the request under way (Ctrl+C in the popup)
            else if (action == "category") asking.enter(request.value("option", -1)); // categories: one shown from the menu (-1: Next)
            else if (action == "menu") asking.toMenu();
            else if (action == "submit") { // categories: Submit from the menu (now: sent at once, else its confirmation)
                const std::string why = asking.submit(request.value("now", false));
                if (!why.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
            } else if (action == "global") data = {{"done", asking.toGlobal()}};
            else if (action == "chat") data = {{"done", asking.chat(cluster::control_detail::arg_(request, "text"))}}; // "Chat about this": its answer in the question
            else if (action == "session") { // a whole session about the questions
                std::string id;
                const std::string done = asking.sessionAbout(id);
                data = {{"done", done}, {"session", id}};
            } else if (action == "note") { // a note on an option, sent with its answer
                asking.note(request.value("question", -1), request.value("option", -1), request.value("text", std::string()));
            } else if (action == "tell") data = {{"done", asking.tell(cluster::control_detail::arg_(request, "text"))}}; // Alt+R: told to the session asking (its own conversation)
            else if (action == "fill") data = {{"done", asking.fill(request.value("allow", false))}}; // what the chat would fill: allowed or ignored
            else if (action == "say") data = {{"done", asking.spoken(cluster::control_detail::arg_(request, "text"))}}; // as said to the voice
            else if (action == "later" || action == "open") { // the pending list: put on later, asked again (the popup open by default)
                if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the pending list is the user's");
                std::string id = request.value("session", std::string());
                std::string wanted = request.value("request_id", std::string());
                if (id.empty() && action == "open") { // the first of the pending list, of any session
                    data = {{"done", manager.askOpen("", "")}};
                } else if (id.empty()) {
                    const std::optional<cluster::Ask> current = asking.current();
                    if (!current) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no question open: give its session");
                    data = {{"done", manager.askLater(current->session, current->requestId)}};
                } else {
                    data = {{"done", action == "later" ? manager.askLater(manager.resolve(id), wanted) : manager.askOpen(manager.resolve(id), wanted)}};
                }
            } else if (action == "next") {
                const std::string why = asking.next();
                if (!why.empty()) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, why);
            } else if (!action.empty()) {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument,
                    "ask: choose | toggle | other | next | back | decline | cancel | category | menu | submit | global | chat | session | fill | tell | note | later | open");
            }
            if (action != "say" && action != "vet" && action != "global" && action != "chat" && action != "session" && action != "fill" && action != "tell" && action != "forward" && action != "cancel" && action != "later" && action != "open") data = asking.json();
        } else if (cmd == "external") {
            // the conversations of the agents opened outside xcluster, not the ones opened here
            data = cluster::Json::array();
            for (const cluster::Conversation& c: cluster::external_conversations(cluster::control_detail::arg_(request, "agent"), std::clamp(request.value("limit", 30), 1, 200),
                manager.conversationIds()))
                data.push_back(cluster::external_json(c));
        } else if (cmd == "import") {
            data = {{"id", manager.importConversation(cluster::control_detail::arg_(request, "agent"), cluster::control_detail::arg_(request, "id"), cluster::control_detail::arg_(request, "name"), request.value("fork", false))}};
        } else if (cmd == "fork") {
            if (from_global && !manager.config().globalFork)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
                    "not allowed: the user did not let the global session fork (settings page > Sessions > Global session can fork)");
            data = {{"id", manager.forkSession(session(), cluster::control_detail::arg_(request, "name"))}};
        } else if (cmd == "profiles") { // the settings profiles
            data = cluster::profiles_json();
        } else if (cmd == "profile") { // one of them: save | apply | undo | rename | note | archive | unarchive | delete | restore | purge
            if (from_web && !cluster::web_may(manager.config(), "services")) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            if (from_global) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the settings profiles are changed by the user only");
            data = {{"message", cluster::profile_act(cluster::control_detail::arg_(request, "action"), cluster::control_detail::arg_(request, "name"), cluster::control_detail::arg_(request, "arg"))}};
            (void)manager.config().reload();
        } else if (cmd == "supervisor") { // every xcluster of this computer (the supervisor)
            data = cluster::supervisor_json(cluster::supervisor_scan());
        } else if (cmd == "supervisor_act") { // one of them (or "*"): update | force | stop | start
            if (std::getenv("XCLUSTER_SUPERVISOR") == nullptr && from_web)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the actions of the supervisor: from its own web access only");
            data = {{"message", cluster::supervisor_act(cluster::control_detail::arg_(request, "name"), cluster::control_detail::arg_(request, "action"))}};
        } else if (cmd == "keep_warm") { // a session kept warm or not: on | off | toggle
            const std::string value = request.value("value", std::string("toggle"));
            // marked while the mode is off: the mode is written in [sessions] of this computer (and tiny turns billed); the mark alone stays open to a device once the mode is on
            if (from_web && value != "off" && manager.config().keepWarm == "off" && !cluster::web_may(manager.config(), "sessions"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, WEB_READ_ONLY);
            data = {{"message", manager.setKeepWarm(session(), value)}};
        } else if (cmd == "older") {
            // scrolled to the top of a transcript: its older entries read again from its log
            data = manager.loadOlder(session(), static_cast<std::size_t>(std::clamp(request.value("count", 300), 1, 5000)));
        } else if (cmd == "transcript") {
            // the whole transcript narrowed: a window of the entries asked, each cut for a model (query, kinds, from, count, max_chars)
            const cluster::Json whole = manager.transcript(session(), 0, 1000000);
            const cluster::Json part = cluster::control_detail::narrow_(whole.value("entries", cluster::Json::array()), request, "kind", from_global || from_sub, 50);
            data = {{"session", whole.value("session", std::string())}, {"total", part["total"]}, {"matched", part["matched"]}, {"from", part["from"]}, {"entries", part["items"]}};
        } else if (cmd == "set_context") { // a session's context at most (200k; default: the settings), applied without a new conversation
            data = {{"message", manager.setContext(session(), cluster::control_detail::arg_(request, request.contains("context") ? "context" : "value"))}};
        } else if (cmd == "context") {
            // the global session: never a hidden file (keys, credentials, configs) given to a session (and to its API)
            // (what loadContext reads as a file: everything but a session and a conversation of an agent)
            if (const std::string source = cluster::control_detail::arg_(request, "source"); (from_global || from_web) && !source.starts_with("session:") && !source.starts_with("claude:") && !source.starts_with("codex:")
                && !source.starts_with("qwen:") && !source.starts_with("opencode:") && cluster::hidden_path(source))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never given as a context (" + source + ")");
            manager.loadContext(session(), cluster::control_detail::arg_(request, "source"), request.value("summarize", false), cluster::control_detail::arg_(request, "focus"));
            data = {{"sent", true}};
        } else if (cmd == "summarize") {
            // the gist of a source (a session, a conversation of an agent, a file) or of a text, by a small model: the asker reads it, not the whole
            std::string label = cluster::control_detail::arg_(request, "source");
            if ((from_global || from_web) && !label.empty() && !label.starts_with("session:") && !label.starts_with("claude:") && !label.starts_with("codex:")
                && !label.starts_with("qwen:") && !label.starts_with("opencode:") && cluster::hidden_path(label))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never summarized (" + label + ")");
            if (from_sub && label.find(':') != std::string::npos && !label.starts_with("/") && !label.starts_with("~"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a sub-session summarizes a file or a text, not another conversation");
            const std::string text = label.empty() ? cluster::control_detail::arg_(request, "text") : manager.contextText(label, label, 400000);
            const std::string summary = manager.summarize(from_sub ? owner : std::string(GLOBAL_ID), text, cluster::control_detail::arg_(request, "focus"), request.value("words", 200));
            data = {{"summary", summary}, {"of", "~" + cluster::human_tokens(static_cast<std::int64_t>(text.size() / 4)) + " tokens"}};
        } else if (cmd == "messages") {
            // the real conversation narrowed like the transcript (by default its last 40 messages; their index kept for session_edit)
            data = manager.conversationMessages(session());
            const cluster::Json part = cluster::control_detail::narrow_(data.value("messages", cluster::Json::array()), request, "role", from_global || from_sub,
                from_global || from_sub ? 40 : std::numeric_limits<long>::max() / 2); // an interface: every one
            data["total"] = part["total"];
            data["matched"] = part["matched"];
            data["messages"] = part["items"];
        } else if (cmd == "edit") {
            if (from_global && !manager.config().globalEdit)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction,
                    "not allowed: the user did not let the global session edit (settings page > Sessions > Global session can edit)");
            data = {{"result", manager.editConversation(session(), request)}};
        } else if (cmd == "web") {
            // the web access of this instance: on / off for this run, kick (the browser out, a new code), pin (a new code)
            cluster::Web* web = manager.web();
            if (web == nullptr) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "no web access in this instance");
            // devices: approve <id> allow | trust | deny, kick [ids], untrust [ids] (ids: separated by commas, none: all)
            static const std::set<std::string> actions = {"", "on", "off", "kick", "pin", "devices", "approve", "untrust", "ban", "unban"};
            const std::string action = cluster::control_detail::arg_(request, "action");
            // a device (the terminal of the page): its list read, the code blanked below; who else comes in, its trust and its bans are decided on the computer
            if (from_web && !action.empty() && action != "devices")
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the web access is managed on the computer only (its code, its devices, their trust)");
            // the global session: what its tool offers (web_access); the approval of a device is the user's, never of a model
            if (from_global && (action == "approve" || action == "untrust" || action == "ban" || action == "unban"))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: the devices of the web access are the user's, in an interface of this computer");
            if (!actions.contains(action))
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "unknown action '" + action
                    + "' (web [on|off|pin|devices|kick [ids]|approve <id> allow|trust|deny|untrust [ids]|ban <ids>|unban [ids]])");
            if ((action == "kick" || action == "pin" || action == "approve") && !web->status().on)
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the web access is closed: xcluster web on");
            std::vector<std::string> ids;
            for (const std::string& id: cluster::split(cluster::control_detail::arg_(request, "ids"), ','))
                if (!cluster::trim(id).empty() && cluster::trim(id) != "all") ids.push_back(cluster::trim(id));
            const bool kicked = action == "kick" && !web->status().client.empty();
            if (action == "on" || action == "off") web->setOn(action == "on");
            else if (action == "kick") web->kick(ids);
            else if (action == "pin") web->renewPin();
            else if (action == "approve") web->approve(cluster::control_detail::arg_(request, "id"), cluster::control_detail::arg_(request, "answer", "allow"));
            else if (action == "untrust") web->untrust(ids);
            else if (action == "ban") web->ban(ids);
            else if (action == "unban") web->unban(ids);
            if (action == "on" || action == "off") web->tick(); // applied now, not at the next second
            const cluster::WebStatus status = web->status();
            const std::function<cluster::Json(const std::vector<cluster::WebDevice>&)> list = [](const std::vector<cluster::WebDevice>& devices) {
                cluster::Json out = cluster::Json::array();
                for (const cluster::WebDevice& d: devices)
                    out.push_back({{"id", d.id}, {"name", d.name}, {"address", d.address}, {"agent", d.agent}, {"state", d.state}, {"trusted", d.trusted},
                        {"since", d.since / 1000}, {"seen", d.seen / 1000}, {"ping", d.ping}});
                return out;
            };
            data = {{"on", status.on}, {"url", status.url}, {"pin", from_web ? std::string() : status.pin}, {"client", status.client}, {"error", status.error},
                {"https", status.https}, {"tty_port", status.ttyPort}, {"fingerprint", status.fingerprint}, {"certificate", status.certificate}, {"certificate_why", status.certificateWhy}, {"remote_url", status.remoteUrl}, {"remote", status.remoteState}, {"remote_ok", status.remoteOk},
                {"action", action}, {"kicked", kicked}, {"devices", list(status.devices)},
                {"trusted", list(status.trusted)}, {"banned", list(status.banned)}, {"ping", status.ping}};
        } else if (cmd == "docs") {
            // the documentation online: searched (the index of the site), the page of a screen of the app, or opened in the browser of the desktop (a web device opens its own panel)
            const std::string action = cluster::control_detail::arg_(request, "action").empty() ? "search" : cluster::control_detail::arg_(request, "action");
            const std::string lang = cluster::control_detail::arg_(request, "lang") == "fr" ? "fr" : "en";
            const std::string target = cluster::control_detail::arg_(request, "page").empty() ? cluster::control_detail::arg_(request, "screen") : cluster::control_detail::arg_(request, "page");
            if (action == "search") {
                data = cluster::docs_search(cluster::control_detail::arg_(request, "query"), lang, static_cast<std::size_t>(std::clamp(request.value("limit", 8), 1, 20)));
            } else if (action == "page") {
                data = {{"page", cluster::docs_page(target)}, {"url", cluster::docs_url(cluster::docs_page(target))}};
            } else if (action == "open") {
                if (from_web) throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the page opens the documentation in its own panel (/docs/)");
                const cluster::DocOpened opened = cluster::docs_open(target);
                data = {{"url", opened.url}, {"opened", opened.opened}};
            } else {
                throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, "docs: action search | page | open");
            }
        } else if (cmd == "voice_engines") {
            // the engines of the voice: what each one handles, its limits, its free use, its links, ready, used
            data = cluster::voice_engines_json(manager.config());
        } else if (cmd == "accounts_refresh") {
            manager.refreshAccounts();
            data = cluster::Json::object();
        } else if (cmd == "providers") {
            data = cluster::Json::array();
            for (const cluster::Provider& p: manager.auth().providers()) {
                const auto [ready, detail] = manager.auth().status(p);
                data.push_back({{"name", p.name}, {"driver", p.driver}, {"ready", ready}, {"detail", detail}, {"local", p.local}, {"description", p.description}});
            }
        } else if (cmd == "pin" || cmd == "unpin" || cmd == "pin_get") {
            // the pinned item of a session's view: the user (any), the global session, a sub-session (its own view only), per the settings
            const bool bySub = request.value("origin", std::string()) == "sub";   // the MCP of a sub-session: its own view only
            const std::string target = bySub ? manager.resolve(cluster::control_detail::arg_(request, "owner")) : session();
            const std::string by = from_global ? "global" : bySub ? "sub" : "user";
            // a display block given with the pin: read and shown like any display, the same gate (audio: the file itself, in base64)
            if (cmd == "pin" && (from_global || from_web) && request.contains("display"))
                if (const std::string hidden = cluster::control_detail::hidden_in_(request["display"]); !hidden.empty())
                    throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "not allowed: a hidden file is never shown nor offered to download (" + hidden + ")");
            if (cmd == "pin") data = manager.pin(target, request, by);
            else if (cmd == "unpin") manager.unpin(target, by);
            else data = manager.pinOf(target);
        } else {
            return {{"ok", false}, {"error", "unknown command '" + cmd + "'"}};
        }
    } catch (const utils::exception::IException& e) {
        return {{"ok", false}, {"error", std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info())}};
    } catch (const std::exception& e) {
        // a number out of range, a wrong type...: told, the core goes on (a request never stops every session)
        return {{"ok", false}, {"error", std::string("bad request: ") + e.what()}};
    }
    if (from_global || from_sub) { // the context of the session that asks: its MCP keeps its answers in what is left of it
        const std::string caller = from_sub ? owner : std::string(GLOBAL_ID);
        for (const cluster::Snapshot& s: manager.listLight(true))
            if (s.spec.id == caller) {
                const std::int64_t limit = s.context.threshold > 0 ? s.context.threshold : s.metrics.contextWindow;
                return {{"ok", true}, {"data", data}, {"caller", {{"context", std::max(s.context.total, s.metrics.contextUsed)}, {"limit", limit}}}};
            }
    }
    return {{"ok", true}, {"data", data}};
}
