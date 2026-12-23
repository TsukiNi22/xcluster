/**************************************************************\
Edition:
##  @date 21/10/2026 by @author Tsukini

File Name:
##  @file Docs.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

/* define */
#define _Exception
#define _Attribute

/* include */
#include <utils/utils.hpp>
#include "cluster/base/Match.hpp"
#include "cluster/base/Tools.hpp"
#include "cluster/Templates.hpp"
#include "cluster/app/Docs.hpp"
#include <filesystem>
#include <algorithm>
#include <optional>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <cctype>
#include <chrono>
#include <string>
#include <vector>
#include <mutex>

/* tools */
namespace {
struct Hit {
    std::string kind;
    std::string lang;
    std::string title;
    std::string detail;
    std::string url;
    std::string body;
};

constexpr std::chrono::hours INDEX_AGE{24}; // the search index of the site read again once a day

_cold std::string read_(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

_cold bool fresh_(const std::filesystem::path& path)
{
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(path, error);
    return !error && std::filesystem::file_time_type::clock::now() - written < INDEX_AGE;
}

_cold std::vector<Hit> parse_(const std::string& text)
{
    // search-index.json of the site: {version, commit, entries: [{k, l, t, d, u, x}]}
    std::vector<Hit> hits;
    const cluster::Json data = cluster::json_parse(text, nullptr, false);
    if (!data.is_object() || !data.contains("entries") || !data["entries"].is_array()) return hits;
    for (const cluster::Json& e: data["entries"])
        if (e.is_object())
            hits.push_back({e.value("k", std::string()), e.value("l", std::string()), e.value("t", std::string()), e.value("d", std::string()),
                e.value("u", std::string()), e.value("x", std::string())});
    return hits;
}

_cold std::vector<Hit> index_(void)
{
    // the index of the online site, kept in <data>/docs/search-index.json and fetched again (curl) when older than a day; offline: the copy kept
    static std::mutex lock;
    static std::vector<Hit> hits;
    static std::chrono::steady_clock::time_point loaded{};
    const std::lock_guard<std::mutex> guard(lock);
    if (!hits.empty() && std::chrono::steady_clock::now() - loaded < INDEX_AGE) return hits;
    const std::filesystem::path dir = cluster::data_dir() / "docs";
    const std::filesystem::path kept = dir / "search-index.json";
    std::error_code error;
    if (!fresh_(kept) && cluster::has_command("curl")) {
        std::filesystem::create_directories(dir, error);
        const std::filesystem::path part = dir / "search-index.json.part";
        const cluster::Captured got = cluster::capture({"curl", "-sfL", "-m", "10", "-o", part.string(), cluster::docs_url("search-index.json")}, "", 15);
        if (got.code == 0 && !parse_(read_(part)).empty()) std::filesystem::rename(part, kept, error);
        else std::filesystem::remove(part, error);
    }
    hits = parse_(read_(kept));
    loaded = std::chrono::steady_clock::now();
    return hits;
}

_cold cluster::Json map_(void)
{
    static const cluster::Json map = cluster::json_parse(std::string(cluster::templates::DOCS_MAP), nullptr, false);
    return map.is_object() ? map : cluster::Json::object();
}
} // namespace

/* functions */
_cold std::string cluster::url_encode(const std::string& text)
{
    static const char* const hex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c: text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += static_cast<char>(c);
        else out += std::string("%") + hex[c >> 4] + hex[c & 15];
    }
    return out;
}

_cold std::string cluster::docs_url(const std::string& page)
{
    std::string name = page;
    while (name.starts_with("/")) name.erase(name.begin());
    if (name == "index.html") name.clear();
    return std::string(CLUSTER_DOCS_URL) + name;
}

_cold std::string cluster::docs_origin(void)
{
    const std::string url = CLUSTER_DOCS_URL;
    const std::size_t scheme = url.find("://");
    if (scheme == std::string::npos) return url;
    return url.substr(0, url.find('/', scheme + 3));
}

_cold std::string cluster::docs_map(void)
{
    // the map as JSON, dumped once (the web page asks it for the ? of its screens)
    static const std::string text = map_().dump();
    return text;
}

_cold cluster::Json cluster::docs_search(const std::string& query, const std::string& lang, const std::size_t limit)
{
    // c2dmp-hsm of libutils (cluster::match_words): a typo, a missing / doubled / swapped letter found; the title first, then the description, then the text
    const std::vector<Hit> hits = index_();
    std::vector<std::pair<float, const Hit*>> found;
    for (const Hit& hit: hits) {
        if (!hit.lang.empty() && hit.lang != lang) continue;
        std::optional<float> best = cluster::match_words(query, hit.title);
        if (const std::optional<float> s = cluster::match_words(query, hit.detail); s && (!best || *s + 3.0F < *best)) best = *s + 3.0F;
        if (!hit.body.empty())
            if (const std::optional<float> s = cluster::match_words(query, hit.body); s && (!best || *s + 6.0F < *best)) best = *s + 6.0F;
        if (best) found.push_back({*best, &hit});
    }
    std::stable_sort(found.begin(), found.end(), [](const std::pair<float, const Hit*>& a, const std::pair<float, const Hit*>& b) {return a.first < b.first;});
    cluster::Json results = cluster::Json::array();
    for (std::size_t i = 0; i < found.size() && i < limit; ++i)
        results.push_back({{"k", found[i].second->kind}, {"t", found[i].second->title}, {"d", found[i].second->detail}, {"u", cluster::docs_url(found[i].second->url)}});
    cluster::Json out = {{"results", results}, {"url", cluster::docs_url() + "?q=" + cluster::url_encode(query) + "&lang=" + lang}};
    if (hits.empty()) out["error"] = "the search index of the online documentation could not be read (offline?): open the url to search it";
    return out;
}

_cold std::string cluster::docs_page(const std::string& screen)
{
    // docs-map.json: the screens of the app and their page ("settings": "settings", "question": "callbacks-mcp#questions")
    const cluster::Json map = map_();
    if (screen.empty()) return "index.html";
    if (map.contains(screen) && map[screen].is_string()) {
        const std::string target = map[screen].get<std::string>();
        const std::size_t hash = target.find('#');
        return target.substr(0, hash) + ".html" + (hash == std::string::npos ? "" : target.substr(hash));
    }
    if (screen.find(".html") != std::string::npos && screen.find("..") == std::string::npos && screen.find("://") == std::string::npos)
        return screen; // a page given as it is
    return "index.html";
}

_cold std::vector<std::string> cluster::docs_screens(void)
{
    std::vector<std::string> screens;
    const cluster::Json map = map_(); // kept: items() of a temporary would dangle
    for (const auto &[key, value]: map.items())
        screens.push_back(key);
    return screens;
}

_cold cluster::DocOpened cluster::docs_open(const std::string& target)
{
    // the page online in the browser of the desktop; no display: its address only, told
    cluster::DocOpened out;
    out.url = cluster::docs_url(cluster::docs_page(target));
    if ((std::getenv("DISPLAY") != nullptr || std::getenv("WAYLAND_DISPLAY") != nullptr) && cluster::has_command("xdg-open")) {
        cluster::detach({"xdg-open", out.url});
        out.opened = true;
    }
    return out;
}
