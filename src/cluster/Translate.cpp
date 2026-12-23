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
#include "cluster/Translate.hpp"
#include "cluster/Templates.hpp"
#include "cluster/Manager.hpp"
#include "cluster/Display.hpp"
#include "cluster/Tools.hpp"

/* type */
#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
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

// xstyle: ignore-next CPP-SINGLE-STATEMENT (cluster::Manager is only declared in Translate.hpp)
std::string cluster::Translator::key_(const std::string& text) const
{
    return cluster::content_hash(this->_manager.config().languageTarget + "\n" + text);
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
    const std::string key = this->key_(text);
    std::lock_guard<std::mutex> lock(this->_mutex);
    if (!this->_thread.joinable()) {
        this->load_();
        this->_thread = std::thread([this]() {this->_manager.replica() ? this->fetch_() : this->work_();});
    }
    if (const auto it = this->_known.find(key); it != this->_known.end()) return it->second.text;
    if (this->_manager.replica()) {
        this->_asked.try_emplace(text, 0);
    } else if (this->_queued.insert(key).second) {
        this->_queue.emplace_back(text, part);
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
        if (const auto it = this->_reports.find(path); it != this->_reports.end() && it->second.changed == changed && it->second.target == config.languageTarget)
            return it->second.out;
    }
    std::ifstream in(path, std::ios::binary);
    std::stringstream read;
    read << in.rdbuf();
    const std::string content = read.str();
    const std::filesystem::path out = cluster::data_dir() / "translations" / (cluster::content_hash(config.languageTarget + "\n" + content) + "." + config.languageTarget + ".md");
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
    this->_reports[path] = {changed, config.languageTarget, out.string()};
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

std::vector<std::string> cluster::Translator::local_(const std::vector<std::string>& texts, const std::string& direction)
{
    // one run of the engine for the whole batch (its model loaded once), through files (a text may hold anything)
    const cluster::Config& config = this->_manager.config();
    std::vector<std::string> out(texts.size());
    if (texts.empty() || !this->missing().empty()) return out;
    const std::string stamp = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::filesystem::path in = cluster::data_dir() / ("translate-in-" + stamp + ".json");
    const std::filesystem::path result = cluster::data_dir() / ("translate-out-" + stamp + ".json");
    cluster::write_json(in, cluster::Json(texts));
    const cluster::Captured run = cluster::capture_env({python_(config).string(), script_().string(), "batch", direction, in.string(), result.string(), config.languageEngine},
        {{"XCLUSTER_MT_DIR", mt_dir_(config).string()}}, cluster::data_dir().string(), 300);
    const std::optional<cluster::Json> done = run.code == 0 ? cluster::read_json(result) : std::nullopt;
    std::error_code error;
    std::filesystem::remove(in, error);
    std::filesystem::remove(result, error);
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
    if (this->capped_((tokens * 1.0 + tokens * 5.0) / 1000000.0)) return ""; // a small model's price (input $1, output $5 / M tokens)
    const std::string language = target == "en" ? "English" : target == "fr" ? "French" : target;
    const std::string prompt = "Translate the text below into " + language + ". Keep code, inline code, paths, identifiers, numbers, commands, tables and "
        "the Markdown exactly as they are; translate the prose only, its meaning kept whole. Output only the translation.\n\n" + text;
    try {
        return this->_manager.oneShotText(this->_manager.config().languageModel, prompt);
    } catch (const std::exception&) {
        return "";
    }
}

std::string cluster::Translator::toEnglish(const std::string& text)
{
    if (cluster::trim(text).empty() || cluster::language_of(text) == "en") return text;
    if (this->_manager.config().languagePromptEngine == "model") return this->model_(text, "en");
    const std::vector<std::string> done = this->local_({text}, "fr2en");
    return done.empty() ? std::string() : done.front();
}

void cluster::Translator::work_(void)
{
    while (!this->_stop) {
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
        for (const auto &[text, part]: batch)
            texts.push_back(text);
        const std::vector<std::string> fast = local ? this->local_(texts, "en2" + target) : std::vector<std::string>(texts.size());
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (std::size_t i = 0; i < texts.size(); ++i)
                if (!cluster::trim(fast[i]).empty()) this->_known[this->key_(texts[i])] = {fast[i], "local"};
            this->_dirty = true;
        }
        if (local) this->_manager.bump(); // drawn at once
        for (std::size_t i = 0; model && i < texts.size() && !this->_stop; ++i) { // the model on what is read: replaces the engine's
            if (fallback && local && !cluster::trim(fast[i]).empty()) continue; // fallback: the model only where the engine failed (or none installed)
            const std::string key = this->key_(texts[i]);
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                if (!this->_modelDone.insert(key).second) continue;
            }
            const std::string better = this->model_(texts[i], target);
            std::lock_guard<std::mutex> lock(this->_mutex);
            if (!cluster::trim(better).empty()) {
                this->_known[key] = {better, "model"};
                this->_dirty = true;
            }
        }
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            for (const auto &[text, part]: batch) // a failed one asked again later (not at once: no loop on a broken engine)
                if (!this->_known.contains(this->key_(text))) this->_modelDone.insert(this->key_(text));
            for (const auto &[text, part]: batch)
                if (this->_known.contains(this->key_(text))) this->_queued.erase(this->key_(text));
        }
        this->save_();
        this->_manager.bump();
    }
}

void cluster::Translator::fetch_(void)
{
    // an interface: what it drew and lacks asked to the core, a few times at most; drawn again once known
    while (!this->_stop) {
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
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
