/**************************************************************\
Edition:
##  @date 17/12/2026 by @author Tsukini

File Name:
##  @file Translate.cpp

File Description:
##  The translated view: the core translates (a local engine by
##  batches, then a small model on what is read, under a daily
##  cap), caches in <data>/translations.json; an interface asks the
##  core what it draws and shows it once known
\**************************************************************/

/* project */
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/voice/Translate.hpp"
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/desktop/Machine.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/Templates.hpp"

/* type */
#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <cctype>
#include <chrono>
#include <ctime>

//----------------------------------------------------------------//
/* TOOLS */

bool cluster::translatable(const std::string& text, const std::string& target)
{
    // prose only: letters enough, not already in the reader's language (a code block, a path, a number left as they are)
    const std::string trimmed = cluster::trim(text);
    if (trimmed.size() < 4 || trimmed.starts_with("```") || target.empty() || target == "en") return false;
    const std::size_t letters = static_cast<std::size_t>(std::count_if(trimmed.begin(), trimmed.end(), [](const unsigned char c) {return std::isalpha(c);}));
    if (letters < 3) return false;
    return cluster::language_of(trimmed) == "en";
}

_cold static std::filesystem::path script_(void)
{
    // the script of the binary, written again when it changed (an update)
    const std::filesystem::path path = cluster::data_dir() / "translate.py";
    std::ifstream in(path, std::ios::binary);
    const std::string kept((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (kept != cluster::templates::TRANSLATE_SCRIPT) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << cluster::templates::TRANSLATE_SCRIPT;
    }
    return path;
}

_cold static std::filesystem::path mt_dir_(const cluster::Config& config)
{
    return config.languageMtDir.empty() ? cluster::data_dir() / "mt" : cluster::expand_home(config.languageMtDir);
}

_cold static std::filesystem::path python_(const cluster::Config& config)
{
    // Bergamot: its wheel needs Python 3.10 (venv310); the CTranslate2 engines: venv
    return mt_dir_(config) / (config.languageEngine == "bergamot" ? "venv310" : "venv") / "bin" / "python";
}

_cold static std::string flat_(const std::string& text)
{
    // for the glossary: any case, hyphen or space alike
    std::string out;
    out.reserve(text.size());
    for (const unsigned char c: text)
        if (c != ' ' && c != '-') out += static_cast<char>(std::tolower(c));
    return out;
}

_cold static std::string term_(const std::string& line)
{
    // the term of a line of the glossary ("-term", "term = french | plural (f)"), flattened; empty: a comment
    std::string term = cluster::trim(line);
    if (term.empty() || term.starts_with("#")) return "";
    if (term.starts_with("-")) term = term.substr(1);
    term = term.substr(0, term.find('='));
    term = term.substr(0, term.find(" ("));
    return flat_(cluster::trim(term));
}

_cold static std::set<std::string> names_(cluster::Manager& manager)
{
    // the names of the moment, kept as they are: sessions, categories, tags, providers, models, projects (the xsuite apps among them)
    std::set<std::string> names;
    const auto add = [&names](const std::string& name) { // xstyle: ignore CPP-AUTO (a lambda)
        if (name.size() >= 3 && name.size() <= 60 && !name.starts_with("-") && name.find_first_of("\n=()#|") == std::string::npos) names.insert(name);
    };
    for (const cluster::Snapshot& session: manager.listLight(true)) {
        add(session.spec.name);
        add(session.spec.category);
        add(session.spec.lead);
        add(session.spec.model);
        add(session.spec.backend.substr(0, session.spec.backend.find('/')));
        for (const std::string& tag: session.spec.tags)
            add(tag);
    }
    for (const std::string& node: manager.taxonomy().nodes())
        add(node);
    for (const cluster::Project& project: cluster::projects())
        add(project.name);
    for (const auto &[name, provider]: manager.config().providers) {
        add(name);
        add(provider.model);
    }
    std::ifstream vocabulary(cluster::config_dir() / "vocabulary.txt");
    for (std::string line; std::getline(vocabulary, line);)
        if (!cluster::trim(line).starts_with("#")) add(cluster::trim(line.substr(0, line.find('='))));
    return names;
}

//----------------------------------------------------------------//
/* CONSTRUCTOR */

cluster::Translator::Translator(cluster::Manager& manager)
    : _manager(manager)
{
}

cluster::Translator::~Translator()
{
    this->_stop = true;
    this->_wake.notify_all();
    if (this->_thread.joinable()) this->_thread.join();
}

//----------------------------------------------------------------//
/* FUNCTION */

void cluster::Translator::list_(const bool names)
{
    // a later line wins (yours), a name never over an entry: the script reads it the same way
    const std::lock_guard<std::mutex> writing(this->_listMutex);
    std::string content(cluster::templates::GLOSSARY);
    content += "\n";
    if (names)
        for (const std::string& name: names_(this->_manager))
            content += name + " (name)\n";
    for (const std::string& entry: this->_manager.config().languageGlossary)
        content += entry + "\n";
    const std::filesystem::path file = cluster::data_dir() / "glossary.txt";
    std::ifstream in(file, std::ios::binary);
    if (std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()) != content) {
        const std::filesystem::path part = file.string() + ".part";
        std::ofstream(part, std::ios::binary | std::ios::trunc) << content;
        std::error_code error;
        std::filesystem::rename(part, file, error);
    }
    std::vector<std::pair<std::string, std::string>> glossary;
    std::istringstream lines(content);
    for (std::string line; std::getline(lines, line);)
        if (const std::string term = term_(line); !term.empty()) glossary.emplace_back(term, cluster::trim(line));
    const std::lock_guard<std::mutex> lock(this->_mutex);
    this->_listed = true;
    if (glossary == this->_glossary) return;
    this->_glossary = std::move(glossary);
    this->_keys.clear();
    ++this->_generation;
}

std::string cluster::Translator::key_(const std::string& text)
{
    // an entry added, changed or removed: only the texts that hold its term are translated again (g1: the protection itself)
    const std::string target = this->_manager.config().languageTarget;
    if (target != this->_keysTarget || this->_keys.size() > 5000) {
        this->_keys.clear();
        this->_keysTarget = target;
    }
    if (const auto it = this->_keys.find(text); it != this->_keys.end()) return it->second;
    const std::string flat = flat_(text);
    std::string used;
    for (const auto &[term, line]: this->_glossary)
        if (flat.find(term) != std::string::npos) used += line + "\n";
    return this->_keys[text] = cluster::content_hash(target + "\ng1\n" + used + "\n" + text);
}

bool cluster::Translator::on(const std::string& part)
{
    const cluster::Config& config = this->_manager.config();
    if (config.languageView == "off" || this->_originals) return false;
    if (const char* tests = std::getenv("XC_NO_TRANSLATE"); tests && *tests) return false; // the test suite: its own configs, never a translation in what they read
    if (part == "titles") return config.languageTitles;
    if (part == "popups") return config.languagePopups;
    if (part == "reports") return config.languageReports;
    return config.languageAnswersPart;
}

std::string cluster::Translator::missing(void)
{
    const cluster::Config& config = this->_manager.config();
    if (config.languageTarget != "fr") return "the local engines know French <-> English only (" + config.languageTarget + ": the model only)";
    std::error_code error;
    if (!std::filesystem::exists(python_(config), error))
        return "no local engine in " + cluster::short_path(mt_dir_(config).string()) + " ([language] mt_dir: the folder with models/, venv/, venv310/)";
    const std::string folder = config.languageEngine == "nllb-600m" ? config.languageEngine : config.languageEngine + "-en-fr";
    if (!std::filesystem::is_directory(mt_dir_(config) / "models" / folder, error)) return "the engine " + config.languageEngine + " is not installed (models/" + folder + ")";
    return "";
}

std::string cluster::Translator::state(void)
{
    const cluster::Config& config = this->_manager.config();
    if (config.languageView == "off") return "off";
    const std::string why = this->missing();
    if (config.languageView == "model") return "model " + config.languageModel + " → " + config.languageTarget;
    if (!why.empty()) return config.languageView == "local" ? "off: " + why : "model " + config.languageModel + " only → " + config.languageTarget + " (" + why + ")";
    const std::string after = config.languageView == "hybrid" ? " then " + config.languageModel + " (hybrid)"
        : config.languageView == "fallback" ? ", " + config.languageModel + " where it fails (fallback)" : std::string();
    return "local " + config.languageEngine + after + " → " + config.languageTarget;
}

std::optional<std::string> cluster::Translator::get(const std::string& text, const std::string& part)
{
    if (!this->on(part) || !cluster::translatable(text, this->_manager.config().languageTarget)) return std::nullopt;
    if (!this->_listed) this->list_(false); // the names: added by its thread (never read from here, a caller may hold the sessions)
    std::lock_guard<std::mutex> lock(this->_mutex);
    const std::string key = this->key_(text);
    if (!this->_thread.joinable()) {
        this->load_();
        this->_thread = std::thread([this]() {this->_manager.replica() ? this->fetch_() : this->work_();});
    }
    if (const auto it = this->_known.find(key); it != this->_known.end()) return it->second.text;
    if (this->_manager.replica()) {
        this->_asked.try_emplace(text, 0);
    } else if (this->_queued.insert(key).second) {
        this->_queue.emplace_back(text, key);
        this->_wake.notify_all();
    }
    return std::nullopt;
}

_cold static std::vector<std::string> blocks_(const std::string& content)
{
    // a Markdown text by blocks (blank lines between them), a code block whole: each translated alone, joined back the same way
    std::vector<std::string> blocks;
    std::string block;
    bool fence = false;
    std::istringstream lines(content);
    for (std::string line; std::getline(lines, line);) { // its blank lines kept (they cut the blocks)
        if (cluster::trim(line).starts_with("```")) fence = !fence;
        if (!fence && cluster::trim(line).empty() && !cluster::trim(block).empty() && !cluster::trim(line).starts_with("```")) {
            blocks.push_back(block);
            block.clear();
            continue;
        }
        if (!fence && cluster::trim(line).empty()) continue;
        block += (block.empty() ? "" : "\n") + line;
    }
    if (!cluster::trim(block).empty()) blocks.push_back(block);
    return blocks;
}

std::optional<std::string> cluster::Translator::report(const std::string& path)
{
    // a report (.md) shown by a session: its blocks translated like answers (code blocks and tables kept), written whole once all are known
    const cluster::Config& config = this->_manager.config();
    std::error_code error;
    if (!this->on("reports") || !path.ends_with(".md") || !std::filesystem::is_regular_file(path, error)) return std::nullopt;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    const std::filesystem::file_time_type changed = std::filesystem::last_write_time(path, error);
    if (error || size > 256 * 1024) return std::nullopt;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (const auto it = this->_reports.find(path); it != this->_reports.end() && it->second.changed == changed && it->second.target == config.languageTarget
            && it->second.glossary == this->_generation)
            return it->second.out;
    }
    std::ifstream in(path, std::ios::binary);
    std::stringstream read;
    read << in.rdbuf();
    const std::string content = read.str();
    if (!this->_listed) this->list_(false);
    std::string key;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        key = this->key_(content);
    }
    const std::filesystem::path out = cluster::data_dir() / "translations" / (key + "." + config.languageTarget + ".md");
    if (!std::filesystem::is_regular_file(out, error)) {
        std::string whole;
        bool ready = true;
        for (const std::string& block: blocks_(content)) {
            std::optional<std::string> done = cluster::translatable(block, config.languageTarget) ? this->get(block, "reports") : std::optional<std::string>(block);
            ready = ready && done.has_value();
            whole += (whole.empty() ? "" : "\n\n") + done.value_or(block);
        }
        if (!ready) return std::nullopt;
        std::filesystem::create_directories(out.parent_path(), error);
        const std::filesystem::path part = out.string() + ".part";
        std::ofstream(part, std::ios::binary | std::ios::trunc) << "<!-- " << cluster::translated_tag(config.languageTarget, "") << " of " << path << " -->\n\n" << whole << "\n";
        std::filesystem::rename(part, out, error);
        if (error) return std::nullopt;
    }
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_reports[path] = {changed, config.languageTarget, out.string(), this->_generation};
    return out.string();
}

std::string cluster::Translator::engineOf(const std::string& text)
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    const auto it = this->_known.find(this->key_(text));
    return it == this->_known.end() ? std::string() : it->second.engine;
}

cluster::Json cluster::Translator::lookup(const cluster::Json& texts, const std::string& part)
{
    cluster::Json out = cluster::Json::object();
    if (!texts.is_array()) return out;
    for (const cluster::Json& text: texts) {
        if (!text.is_string()) continue;
        if (const std::optional<std::string> done = this->get(text.get<std::string>(), part))
            out[text.get<std::string>()] = {{"text", *done}, {"engine", this->engineOf(text.get<std::string>())}};
    }
    return out;
}

std::optional<cluster::Json> cluster::Translator::run_(const std::string& python, const std::string& command, const std::string& direction, const cluster::Json& input)
{
    // one run of translate.py, through files (a text may hold anything)
    const cluster::Config& config = this->_manager.config();
    if (!this->_listed) this->list_(false);
    const std::string stamp = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::filesystem::path in = cluster::data_dir() / ("translate-in-" + stamp + ".json");
    const std::filesystem::path result = cluster::data_dir() / ("translate-out-" + stamp + ".json");
    cluster::write_json(in, input);
    const cluster::Captured run = cluster::capture_env({python, script_().string(), command, direction, in.string(), result.string(), config.languageEngine},
        {{"XCLUSTER_MT_DIR", mt_dir_(config).string()}, {"XCLUSTER_GLOSSARY", (cluster::data_dir() / "glossary.txt").string()}}, cluster::data_dir().string(), 300);
    std::optional<cluster::Json> done = run.code == 0 ? cluster::read_json(result) : std::nullopt;
    std::error_code error;
    std::filesystem::remove(in, error);
    std::filesystem::remove(result, error);
    return done;
}

std::vector<std::string> cluster::Translator::local_(const std::vector<std::string>& texts, const std::string& direction)
{
    // one run of the engine for the whole batch (its model loaded once)
    std::vector<std::string> out(texts.size());
    if (texts.empty() || !this->missing().empty()) return out;
    const std::optional<cluster::Json> done = this->run_(python_(this->_manager.config()).string(), "batch", direction, cluster::Json(texts));
    if (done && done->is_array() && done->size() == texts.size())
        for (std::size_t i = 0; i < texts.size(); ++i)
            out[i] = (*done)[i].is_string() ? (*done)[i].get<std::string>() : std::string();
    return out;
}

bool cluster::Translator::capped_(const double usd)
{
    // the day's spending of the model (<data>/translate-ledger.json): past the cap, the engine only until tomorrow
    const std::filesystem::path file = cluster::data_dir() / "translate-ledger.json";
    cluster::Json ledger = cluster::read_json(file).value_or(cluster::Json::object());
    const std::time_t now = std::time(nullptr);
    char day[16] = {0};
    std::strftime(day, sizeof(day), "%Y-%m-%d", std::localtime(&now));
    if (!ledger.is_object() || ledger.value("day", std::string()) != day) ledger = {{"day", day}, {"usd", 0.0}};
    if (ledger.value("usd", 0.0) + usd > this->_manager.config().languageCapUsd) return true;
    ledger["usd"] = ledger.value("usd", 0.0) + usd;
    cluster::write_json(file, ledger);
    return false;
}

std::string cluster::Translator::model_(const std::string& text, const std::string& target)
{
    // its prose only; code, paths, identifiers, numbers, tables and the Markdown kept as they are
    if (text.size() > 6000) return "";
    const double tokens = static_cast<double>(text.size()) / 4.0 + 120.0;
    const double price = (tokens * 1.0 + tokens * 5.0) / 1000000.0; // a small model's price (input $1, output $5 / M tokens)
    if (this->capped_(price)) return "";
    const std::string language = target == "en" ? "English" : target == "fr" ? "French" : target;
    const std::string source = target == "en" ? this->_manager.config().languageTarget : std::string("en");
    const std::string direction = source + "2" + target;
    // the same protection as the local engines (translate.py, the system's python: nothing to install)
    const std::optional<cluster::Json> masked = this->run_("python3", "mask", direction, cluster::Json::array({text}));
    if (!masked || !masked->is_array() || masked->size() != 1 || !(*masked)[0].is_object()) return "";
    const cluster::Json held = (*masked)[0].value("held", cluster::Json::array());
    const auto ask = [this, &language](const std::string& body, const std::string& marks) -> std::string { // xstyle: ignore CPP-AUTO (a lambda)
        const std::string prompt = "Translate the text below into " + language + ". Keep code, inline code, paths, identifiers, numbers, commands, tables and "
            "the Markdown exactly as they are; translate the prose only, its meaning kept whole." + marks + " Output only the translation.\n\n" + body;
        try {
            return this->_manager.oneShotText(this->_manager.config().languageModel, prompt);
        } catch (const std::exception&) {
            return "";
        }
    };
    const auto back = [this, &direction, &held](const std::string& result, const bool raw) -> std::string { // xstyle: ignore CPP-AUTO (a lambda)
        const std::optional<cluster::Json> done = this->run_("python3", "unmask", direction, cluster::Json::array({{{"held", held}, {"result", result}, {"raw", raw}}}));
        return done && done->is_array() && done->size() == 1 && (*done)[0].is_string() ? (*done)[0].get<std::string>() : std::string();
    };
    const std::string answer = ask((*masked)[0].value("text", std::string()), held.empty() ? "" : " Keep every mark XQ0, XQ1... exactly as it is, each one once, where its word belongs.");
    if (answer.empty() || held.empty()) return answer;
    const std::string restored = back(answer, false);
    if (!restored.empty() || this->capped_(price)) return restored;
    const std::string plain = ask(text, ""); // a mark broken: asked again without them, then the terms put right, else the original kept
    return plain.empty() ? std::string() : back(plain, true);
}

std::string cluster::Translator::toEnglish(const std::string& text)
{
    if (cluster::trim(text).empty() || cluster::language_of(text) == "en") return text;
    this->list_(true);
    if (this->_manager.config().languagePromptEngine == "model") return this->model_(text, "en");
    const std::vector<std::string> done = this->local_({text}, "fr2en");
    return done.empty() ? std::string() : done.front();
}

void cluster::Translator::work_(void)
{
    std::chrono::steady_clock::time_point listed{};
    while (!this->_stop) {
        if (std::chrono::steady_clock::now() - listed > std::chrono::seconds(5)) { // the glossary and the names, read again
            this->list_(true);
            listed = std::chrono::steady_clock::now();
        }
        std::vector<std::pair<std::string, std::string>> batch;
        {
            std::unique_lock<std::mutex> lock(this->_mutex);
            this->_wake.wait_for(lock, std::chrono::seconds(2), [this]() {return this->_stop || !this->_queue.empty();});
            while (!this->_queue.empty() && batch.size() < 16) {
                batch.push_back(this->_queue.front());
                this->_queue.pop_front();
            }
        }
        if (batch.empty()) {
            if (this->_dirty) this->save_();
            continue;
        }
        const cluster::Config& config = this->_manager.config();
        const std::string target = config.languageTarget;
        const bool local = config.languageView != "model" && this->missing().empty();
        const bool fallback = config.languageView == "fallback";
        const bool model = config.languageView == "model" || config.languageView == "hybrid" || fallback;
        std::vector<std::string> texts;
        for (const auto &[text, queued]: batch)
            texts.push_back(text);
        const std::vector<std::string> fast = local ? this->local_(texts, "en2" + target) : std::vector<std::string>(texts.size());
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (std::size_t i = 0; i < texts.size(); ++i)
                if (const std::optional<std::string> kept = cluster::keep_tables(texts[i], fast[i]); kept && !cluster::trim(*kept).empty())
                    this->_known[this->key_(texts[i])] = {*kept, "local"};
            this->_dirty = true;
        }
        if (local) this->_manager.bump(); // drawn at once
        for (std::size_t i = 0; model && i < texts.size() && !this->_stop; ++i) { // the model on what is read: replaces the engine's
            if (fallback && local && !cluster::trim(fast[i]).empty()) continue; // fallback: the model only where the engine failed (or none installed)
            std::string key;
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                key = this->key_(texts[i]);
                if (!this->_modelDone.insert(key).second) continue;
            }
            const std::string better = cluster::keep_tables(texts[i], this->model_(texts[i], target)).value_or(std::string()); // a table lost: not shown
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (!cluster::trim(better).empty()) {
                this->_known[key] = {better, "model"};
                this->_dirty = true;
            }
        }
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (const auto &[text, queued]: batch) // a failed one asked again later (not at once: no loop on a broken engine)
                if (!this->_known.contains(this->key_(text))) this->_modelDone.insert(this->key_(text));
            for (const auto &[text, queued]: batch) // the list changed since it was queued: known under its new key
                if (this->_known.contains(this->key_(text))) this->_queued.erase(queued);
        }
        this->save_();
        this->_manager.bump();
    }
}

void cluster::Translator::fetch_(void)
{
    // an interface: what it drew and lacks asked to the core, a few times at most; drawn again once known
    std::chrono::steady_clock::time_point listed{};
    while (!this->_stop) {
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        if (std::chrono::steady_clock::now() - listed > std::chrono::seconds(5)) {
            this->list_(true);
            listed = std::chrono::steady_clock::now();
        }
        cluster::Json texts = cluster::Json::array();
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (auto it = this->_asked.begin(); it != this->_asked.end();) {
                if (this->_known.contains(this->key_(it->first)) || it->second > 150) { // known, or never (a minute at most)
                    it = this->_asked.erase(it);
                    continue;
                }
                ++it->second;
                if (texts.size() < 40) texts.push_back(it->first);
                ++it;
            }
        }
        if (texts.empty()) continue;
        cluster::Json got;
        try {
            got = this->_manager.call({{"cmd", "translate"}, {"texts", texts}});
        } catch (const std::exception&) {
            continue;
        }
        bool fresh = false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (got.is_object())
                for (const auto &[text, done]: got.items()) {
                    if (!done.is_object()) continue;
                    Known& known = this->_known[this->key_(text)];
                    fresh = fresh || known.text != done.value("text", std::string());
                    known = {done.value("text", std::string()), done.value("engine", std::string())};
                    this->_asked.erase(text);
                }
        }
        if (fresh) this->_manager.bump();
    }
}

void cluster::Translator::load_(void)
{
    // the core: the translations kept (an interface: from the core)
    if (this->_manager.replica()) return;
    const std::optional<cluster::Json> kept = cluster::read_json(cluster::data_dir() / "translations.json");
    if (!kept || !kept->is_object()) return;
    for (const auto &[key, value]: kept->items())
        if (value.is_array() && value.size() == 2 && value[0].is_string() && value[1].is_string()) {
            this->_known[key] = {value[0].get<std::string>(), value[1].get<std::string>()};
            if (value[1].get<std::string>() == "model") this->_modelDone.insert(key);
        }
}

void cluster::Translator::save_(void)
{
    cluster::Json out = cluster::Json::object();
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_dirty) return;
        this->_dirty = false;
        while (this->_known.size() > 5000) // the oldest unknown: some dropped (done again when read again)
            this->_known.erase(this->_known.begin());
        for (const auto &[key, known]: this->_known)
            out[key] = cluster::Json::array({known.text, known.engine});
    }
    cluster::write_json(cluster::data_dir() / "translations.json", out);
}
