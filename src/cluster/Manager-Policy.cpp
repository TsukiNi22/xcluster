/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 20/10/2026 by @author Tsukini

File Name:
##  @file Manager-Policy.cpp

File Description:
##  A question of the core to the user (Allow / Deny, answered in the popup of every interface) and the change of model /
##  thinking of a session under the policy of the global session
\**************************************************************/

#include "cluster/Manager.hpp"
#include "cluster/Policy.hpp"
#include "cluster/Models.hpp"
#include "cluster/Usage.hpp"
#include "cluster/Tools.hpp"
#include <algorithm>
#include <cctype>
#include <thread>

//----------------------------------------------------------------//
/* FUNCTION */

_cold void cluster::Manager::askUser(const std::string& session, const std::string& header, const std::string& question,
    const std::vector<std::pair<std::string, std::string>>& options, const std::function<void(const std::string&)>& onAnswer)
{
    // the question of an agent (AskUserQuestion) posed by the core on a session: every interface draws its popup, the answer
    // goes to the callback, never to an agent
    cluster::Permission permission;
    permission.requestId = "core-q" + std::to_string(++this->_coreAskN);
    permission.tool = "AskUserQuestion";
    permission.description = question;
    permission.time = cluster::now();
    cluster::Json choices = cluster::Json::array();
    for (const auto &[label, description]: options)
        choices.push_back({{"label", label}, {"description", description}});
    permission.input = {{"questions", cluster::Json::array({{{"question", question}, {"header", header}, {"multiSelect", false}, {"options", choices}}})}};
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        this->_coreAsks[permission.requestId] = onAnswer;
    }
    this->get_(session)->showcasePermission(permission);
    ++this->_version;
    this->notice_(session, question);
    cluster::guarded([this, question]() {
        (void)this->notify({"core-ask", "xcluster · a question", question, cluster::Face::Waiting, true, "dialog-question"}, "permission");
    }).detach();
}

_cold std::string cluster::Manager::askTool(const std::string& session, const cluster::Json& questions)
{
    // the MCP tool ask of xcluster (AskUserQuestion holds an agent to 4 questions of 2 to 4 options): any number, held to the
    // sizes the user chose for the popup; shown like a question of the agent, its answer waited for by the call (askToolWait)
    const cluster::Config& config = this->config();
    const std::function<void(const std::string&)> refuse = [](const std::string& why) {
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidArgument, why);
    };
    if (!questions.is_array() || questions.empty()) refuse("questions: [{question, header, options: [{label, description, preview}], multiSelect}], one at least");
    if (config.questionCount > 0 && static_cast<int>(questions.size()) > config.questionCount)
        refuse(std::to_string(questions.size()) + " questions: " + std::to_string(config.questionCount) + " at most in one call (the user's choice for the popup, [agent] question_count): "
            "ask the most important ones first, the others in a second call");
    std::set<std::string> texts;
    for (const cluster::Json& q: questions) {
        if (!q.is_object() || !q.contains("question") || !q["question"].is_string() || cluster::trim(q["question"].get<std::string>()).empty())
            refuse("each question: an object with its text in \"question\"");
        if (!texts.insert(q["question"].get<std::string>()).second) refuse("two questions with the same text: the answers are given by question text");
        const cluster::Json options = q.value("options", cluster::Json::array());
        if (!options.is_array()) refuse("options: an array of {label, description, preview}");
        if (config.questionOptions > 0 && static_cast<int>(options.size()) > config.questionOptions)
            refuse(std::to_string(options.size()) + " options: " + std::to_string(config.questionOptions) + " at most for one question (the user's choice for the popup, "
                "[agent] question_options): keep the strongest ones, or split the question");
        for (const cluster::Json& option: options)
            if (!option.is_object() || !option.contains("label") || !option["label"].is_string() || option["label"].get<std::string>().empty())
                refuse("each option: an object with its \"label\" (and a \"description\", a \"preview\")");
    }
    const std::shared_ptr<cluster::Session> target = this->get_(session);
    // the same questions asked again by the same session while their popup still waits: the earlier call is dead (its client dropped it - Claude
    // Code after 30 min without a response or a progress - and the agent asked again), so the popup carries on under the new call, what the user
    // already chose and typed kept: never answered into a dead call, never asked twice
    const std::function<std::vector<std::string>(const cluster::Json&)> textsOf = [](const cluster::Json& set) {
        std::vector<std::string> out;
        for (const cluster::Json& q: set)
            out.push_back(q.is_object() ? cluster::trim(q.value("question", std::string())) : "");
        return out;
    };
    std::vector<std::string> stale;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        for (const auto &[id, asked]: this->_toolAsks)
            if (asked.session == session && !asked.done && textsOf(asked.questions) == textsOf(questions)) stale.push_back(id);
    }
    cluster::Permission permission;
    permission.requestId = "core-ask-" + std::to_string(++this->_coreAskN);
    permission.tool = "AskUserQuestion";
    permission.time = cluster::now();
    permission.input = {{"questions", questions}};
    for (const cluster::Json& q: questions)
        permission.description += (permission.description.empty() ? "" : " / ") + q["question"].get<std::string>();
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        this->_toolAsks[permission.requestId] = ToolAsk{session, questions};
    }
    target->toolQuestion(permission);
    for (const std::string& old: stale) {
        this->asking().adopt(old, permission.requestId); // first: its popup never closed meanwhile
        {
            std::lock_guard<std::mutex> lock(this->_toolAskMutex);
            this->_toolAsks.erase(old); // the dead call: gone
        }
        target->dropQuestion(old);
    }
    if (!stale.empty()) this->_toolAskDone.notify_all();
    ++this->_version;
    return permission.requestId;
}

_cold cluster::Json cluster::Manager::askToolWait(const std::string& requestId, const int seconds, const std::string& owner)
{
    // owner: the session of the MCP that asks (the question of another one is not its own: gone for it)
    std::unique_lock<std::mutex> lock(this->_toolAskMutex);
    if (const auto it = this->_toolAsks.find(requestId); it != this->_toolAsks.end() && it->second.session != owner) return {{"done", true}, {"declined", true}, {"gone", true}};
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(std::clamp(seconds, 0, 100));
    this->_toolAskDone.wait_until(lock, end, [&]() {
        const auto it = this->_toolAsks.find(requestId);
        return it == this->_toolAsks.end() || it->second.done;
    });
    const auto it = this->_toolAsks.find(requestId);
    if (it == this->_toolAsks.end()) return {{"done", true}, {"declined", true}, {"gone", true}};
    if (!it->second.done) return {{"done", false}};
    const cluster::Json out = {{"done", true}, {"declined", it->second.declined}, {"answers", it->second.answers}};
    this->_toolAsks.erase(it);
    return out;
}

_cold void cluster::Manager::askToolCancel(const std::string& requestId, const std::string& owner)
{
    std::string session;
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        const auto it = this->_toolAsks.find(requestId);
        if (it == this->_toolAsks.end() || it->second.session != owner) return;
        session = it->second.session;
        this->_toolAsks.erase(it);
    }
    this->_toolAskDone.notify_all();
    if (const std::optional<cluster::Snapshot> snap = this->snapshot(session); snap) {
        try {
            this->get_(session)->dropQuestion(requestId);
        } catch (const utils::exception::IException&) {} // the session closed meanwhile: nothing to close
    }
    ++this->_version;
}

_cold void cluster::Manager::toolAnswered_(const std::string& requestId, const bool declined, const cluster::Json& answers)
{
    {
        std::lock_guard<std::mutex> lock(this->_toolAskMutex);
        const auto it = this->_toolAsks.find(requestId);
        if (it == this->_toolAsks.end()) return;
        it->second.done = true;
        it->second.declined = declined;
        it->second.answers = answers.is_object() ? answers : cluster::Json::object();
    }
    this->_toolAskDone.notify_all();
}

_cold std::function<void(const std::string&)> cluster::Manager::takeCoreAsk_(const std::string& requestId)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = this->_coreAsks.find(requestId);
    if (it == this->_coreAsks.end()) return {};
    std::function<void(const std::string&)> callback = std::move(it->second);
    this->_coreAsks.erase(it);
    return callback;
}

_cold std::string cluster::Manager::modelChange(const std::string& id, const std::string& model, const std::string& effort, const bool gated)
{
    // the model and / or the effort of a session; gated (the global session asks): the policy judges it - refused (an error that
    // tells why), allowed, or the user asked first (the text of the question returned, the change applied on Allow)
    const std::optional<cluster::Snapshot> snap = this->snapshot(id);
    if (!snap) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no session '" + id + "'");
    const std::function<void(void)> apply = [this, id, model, effort]() {
        if (!model.empty()) this->setModel(id, model);
        if (!effort.empty()) this->setEffort(id, effort);
    };
    if (!gated) {
        apply();
        return "";
    }
    const cluster::PolicyVerdict verdict = cluster::policy_check(this->config(), model, effort, snap->spec.model, snap->spec.effort);
    if (verdict.kind == "refuse") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "refused by the policy: " + verdict.reason);
    if (verdict.kind == "allow") {
        apply();
        return "";
    }
    const std::string name = snap->spec.name;
    const std::string question = "The global session wants to run " + name + " on " + verdict.what + " (it costs more per token). Allow it?";
    this->askUser(id, "Costly", question, {{"Allow", "run " + name + " on " + verdict.what}, {"Deny", "keep " + name + " as it is"}},
        [this, id, name, verdict, apply](const std::string& answer) {
            std::string said;
            if (answer == "Allow") {
                try {
                    apply();
                    said = "[reply] the user allowed " + verdict.what + " for " + name + ": applied";
                } catch (const utils::exception::IException& e) {
                    said = "[reply] the user allowed " + verdict.what + " for " + name + " but it failed: " + e.info();
                }
            } else {
                said = "[reply] the user refused " + verdict.what + " for " + name + ": it stays as it was (choose a cheaper model / effort, or explain why it is needed)";
            }
            if (this->snapshot(GLOBAL_ID)) {
                try {
                    this->send(GLOBAL_ID, said, true, {}, "mcp");
                } catch (const utils::exception::IException&) {} // the global session gone: nobody to tell
            }
        });
    return question;
}

_cold static std::string tier_(const std::string& model)
{
    // a rough class of a model by its name: what it costs against the others of its provider
    std::string name = model;
    std::transform(name.begin(), name.end(), name.begin(), [](const unsigned char c) {return static_cast<char>(std::tolower(c));});
    for (const char* word: {"haiku", "mini", "flash", "lite", "small", "nano"})
        if (name.find(word) != std::string::npos) return "cheap";
    for (const char* word: {"opus", "fable", "large", "pro", "max", "ultra"})
        if (name.find(word) != std::string::npos) return "premium";
    for (const char* word: {"sonnet", "medium", "codex", "coder"})
        if (name.find(word) != std::string::npos) return "balanced";
    return "unknown";
}

_cold cluster::Json cluster::Manager::modelsPolicyJson(void)
{
    cluster::Json json = cluster::policy_json(this->config());
    // the provider of the sub-sessions: the one of the global session, else the default backend
    std::string backend = this->config().backend;
    if (const std::optional<cluster::Snapshot> global = this->snapshot(GLOBAL_ID)) backend = global->spec.backend;
    const std::string name = this->vendorOf(backend);
    json["provider"] = name;
    json["billing"] = this->authKind(backend);
    const std::optional<cluster::Provider> provider = this->_auth.find(name);
    json["models"] = cluster::Json::array();
    json["efforts"] = cluster::Json::array();
    if (provider) {
        std::vector<cluster::UsageRecord> ledger;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            ledger = this->_usage;
        }
        for (const auto &[model, description]: cluster::model_choices(this->config(), *provider)) {
            double total = 0.0;
            int turns = 0;
            for (const cluster::UsageRecord& r: ledger)
                if (r.costKnown && r.cost > 0.0 && cluster::policy_matches(r.model, model)) {
                    total += r.cost;
                    ++turns;
                }
            cluster::Json entry = {{"model", model}, {"description", description}, {"tier", tier_(model)}, {"costly", cluster::policy_costly_model(this->config(), model)},
                {"allowed", this->config().policy.allowedModels.empty() || cluster::policy_matches(model, cluster::Json(this->config().policy.allowedModels).dump(-1, ' ', false, cluster::JSON_LENIENT))
                    || [&]() {
                        for (const std::string& allowed: this->config().policy.allowedModels)
                            if (cluster::policy_matches(model, allowed)) return true;
                        return false;
                    }()}};
            if (const std::optional<cluster::Price> price = cluster::price_of(this->config(), model))
                entry["price"] = {{"input_per_mtok", price->input}, {"output_per_mtok", price->output}};
            if (turns > 0) entry["avg_turn_usd"] = total / turns;
            json["models"].push_back(entry);
        }
        int rank = 0;
        for (const std::string& level: cluster::effort_levels(provider->driver)) {
            const bool allowed = this->config().policy.allowedEfforts.empty() || std::find(this->config().policy.allowedEfforts.begin(), this->config().policy.allowedEfforts.end(), level)
                != this->config().policy.allowedEfforts.end();
            json["efforts"].push_back({{"effort", level}, {"rank", ++rank}, {"costly", cluster::policy_costly_effort(this->config(), level)}, {"allowed", allowed}});
        }
    }
    const cluster::Json accounts = this->accountsJson();
    const cluster::Json spent = accounts.is_object() ? accounts.value("spent", cluster::Json::object()) : cluster::Json::object();
    const cluster::LimitsConf& limits = this->config().limits;
    json["limits"] = {{"scope", limits.scope}, {"block", limits.block}, {"session_budget_usd", this->config().budget},
        {"day", {{"spent", spent.value("day", 0.0)}, {"limit", limits.dailyUsd}}}, {"week", {{"spent", spent.value("week", 0.0)}, {"limit", limits.weeklyUsd}}},
        {"month", {{"spent", spent.value("month", 0.0)}, {"limit", limits.monthlyUsd}}}};
    return json;
}
