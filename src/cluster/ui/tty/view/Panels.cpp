/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Panels.cpp

File Description:
##  Terminal front-end: the side panels of the session shown
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

ftxui::Element cluster::tty_ui::TtyUi::barText_(const std::string& text, const ftxui::Color base) const
{
    // a text of a popup holding a bar (/context, /usage): a gauge (█ filled, ░ the rest) coloured by the percent after it - ok, warn past
    // 60%, error past 85% -, a share (■ / □) in the accent; the rest of the text in its colour
    static const std::array<std::string, 4> glyphs = {"█", "░", "■", "□"};
    const std::function<int(std::size_t)> glyph = [&text](const std::size_t at) {
        for (std::size_t g = 0; g < glyphs.size(); ++g)
            if (text.compare(at, glyphs[g].size(), glyphs[g]) == 0) return static_cast<int>(g);
        return -1;
    };
    std::size_t from = std::string::npos;
    for (std::size_t at = 0; at < text.size() && from == std::string::npos; ++at)
        if (glyph(at) >= 0) from = at;
    if (from == std::string::npos) return ftxui::text(text) | ftxui::color(base);
    std::string filled;
    std::string rest;
    bool share = false;
    std::size_t to = from;
    for (int g = glyph(to); g >= 0; g = glyph(to)) {
        share = share || g >= 2;
        (g % 2 == 0 ? filled : rest) += glyphs[static_cast<std::size_t>(g)];
        to += glyphs[static_cast<std::size_t>(g)].size();
    }
    const std::size_t digit = text.find_first_of("0123456789", to);
    const int percent = digit != std::string::npos && digit <= to + 2 ? std::atoi(text.c_str() + digit) : 0;
    const ftxui::Color fill = share ? this->_theme.accent : percent >= 85 ? this->_theme.error : percent >= 60 ? this->_theme.warn : this->_theme.ok;
    return ftxui::hbox({ftxui::text(text.substr(0, from)) | ftxui::color(base), ftxui::text(filled) | ftxui::color(fill), ftxui::text(rest) | ftxui::color(this->_theme.border),
        ftxui::text(text.substr(to)) | ftxui::color(base)});
}

void cluster::tty_ui::TtyUi::contextSwitch_(void)
{
    // the popup of /context: this session <-> every session of this instance (the global one, its sub-sessions), worked out in the worker
    const std::string line = this->_message.starts_with("# Context · every session") ? "/context" : "/context all";
    const std::string session = this->_active;
    this->_worker.push([this, line, session]() {
        std::optional<cluster::ActionResult> result;
        std::string error;
        try {
            result = cluster::run_slash(this->_manager, session, line);
        } catch (const utils::exception::IException& e) {
            error = std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info());
        }
        this->_screen.Post([this, result, error]() {
            if (this->_mode != Mode::Message) return; // closed meanwhile
            if (!error.empty()) this->status_(error, true);
            else if (result && !result->message.empty()) {
                this->_message = result->message;
                this->_messageError = result->error;
                this->_messageTitle.clear();
            }
        });
        this->_screen.PostEvent(ftxui::Event::Custom);
    });
}

bool cluster::tty_ui::TtyUi::barIn_(const std::string& text) const
{
    for (const char* glyph: {"█", "░", "■", "□"})
        if (text.find(glyph) != std::string::npos) return true;
    return false;
}

ftxui::Elements cluster::tty_ui::TtyUi::infoLines_(const std::string& text, const int width, const std::size_t shown, const std::size_t first,
    std::size_t* body) const
{
    // a text shown in a popup (/usage, /info, /jobs, /tokens, /skills...): a markdown of a few kinds, one element a row - # titles,
    // tables (|...|, a rule under a header row; without one: a table of "name | value"; a rule after its body: the rows under it a
    // total, apart) boxed with round corners, > notes, - bullets, "key: value" lines (the key coloured), ``` blocks; the rest wrapped,
    // its spaces kept when it lines things up. The first table with a total: its body rows told in body, shown (> 0) of them from first
    const Theme& t = this->_theme;
    const std::size_t room = static_cast<std::size_t>(std::max(16, width));
    ftxui::Elements out;
    std::vector<std::string> lines = lines_(text, 100000);
    while (!lines.empty() && cluster::trim(lines.back()).empty()) // no blank row at the end
        lines.pop_back();
    bool fenced = false;
    std::size_t blankAt = std::string::npos; // the size of out after its last blank row (never two in a row)
    const std::function<void(void)> blank = [&out, &blankAt]() {
        if (out.empty() || blankAt == out.size()) return;
        out.push_back(ftxui::text(""));
        blankAt = out.size();
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string line = lines[i].ends_with("\r") ? lines[i].substr(0, lines[i].size() - 1) : lines[i];
        const std::string trimmed = cluster::trim(line);
        if (trimmed.starts_with("```")) {
            fenced = !fenced;
            out.push_back(ftxui::text(fenced ? "╭─" : "╰─") | ftxui::color(t.border));
            continue;
        }
        if (fenced) {
            out.push_back(ftxui::hbox({ftxui::text("│ ") | ftxui::color(t.border), ftxui::text(line) | ftxui::color(t.text)}));
            continue;
        }
        if (trimmed.starts_with("|")) {
            std::vector<std::vector<std::string>> grid;
            bool header = false;
            std::size_t foot = std::string::npos; // a rule after the body: the rows under it (a total)
            for (; i < lines.size() && cluster::trim(lines[i]).starts_with("|"); ++i) {
                std::vector<std::string> cells = cluster::table_cells(lines[i]);
                if (!cells.empty() && std::all_of(cells.begin(), cells.end(), [](const std::string& c) {return !c.empty() && c.find_first_not_of("-: ") == std::string::npos;})) {
                    if (grid.size() == 1) header = true;
                    else if (grid.size() > 1) foot = grid.size();
                    continue;
                }
                for (std::string& c: cells)
                    c = plain_md_(c);
                grid.push_back(cells);
            }
            --i;
            const bool windowed = foot != std::string::npos && body && *body == 0; // the first table with a total
            if (windowed) *body = foot - (header ? 1 : 0);
            const std::size_t from = windowed ? first : 0;
            const std::size_t count = windowed ? shown : 0;
            for (ftxui::Element& row: this->tableRows_(grid, header, width, !header, foot, from, count))
                out.push_back(std::move(row));
            continue;
        }
        const std::size_t hashes = trimmed.find_first_not_of('#');
        if (hashes != std::string::npos && hashes > 0 && hashes <= 4 && trimmed[hashes] == ' ') {
            const std::string title = plain_md_(cluster::trim(trimmed.substr(hashes)));
            if (hashes > 1) blank();
            out.push_back(hashes == 1 ? ftxui::hbox({ftxui::text("▍") | ftxui::color(t.accent), ftxui::text(title) | ftxui::bold | ftxui::color(t.accent)})
                : ftxui::text(title) | ftxui::bold | ftxui::color(t.accent));
            continue;
        }
        if (trimmed.starts_with("> ") || trimmed == ">") {
            for (const std::string& piece: wrap_(plain_md_(cluster::trim(trimmed.substr(1))), room - 2))
                out.push_back(ftxui::hbox({ftxui::text("▏ ") | ftxui::color(t.border), ftxui::text(piece) | ftxui::color(t.muted) | ftxui::italic}));
            continue;
        }
        if (trimmed.starts_with("- ") || trimmed.starts_with("* ")) {
            const std::size_t indent = line.find_first_not_of(' ');
            const std::vector<std::string> pieces = wrap_(plain_md_(trimmed.substr(2)), room - indent - 2);
            for (std::size_t k = 0; k < pieces.size(); ++k)
                out.push_back(ftxui::hbox({ftxui::text(std::string(indent, ' ') + (k == 0 ? "• " : "  ")) | ftxui::color(t.accent), ftxui::text(pieces[k]) | ftxui::color(t.text)}));
            continue;
        }
        if (trimmed.empty()) {
            blank();
            continue;
        }
        const std::size_t colon = line.find(": ");
        const std::string key = colon == std::string::npos ? std::string() : line.substr(0, colon);
        if (!key.empty() && key.size() <= 28 && key.find_first_not_of(' ') == 0 && key.find("://") == std::string::npos && key.find('`') == std::string::npos) {
            const std::vector<std::string> pieces = wrap_(plain_md_(line.substr(colon + 2)), room > width_(key) + 4 ? room - width_(key) - 2 : 10);
            for (std::size_t k = 0; k < pieces.size(); ++k)
                out.push_back(ftxui::hbox({ftxui::text(k == 0 ? key + ": " : std::string(width_(key) + 2, ' ')) | ftxui::color(t.muted) | ftxui::bold,
                    this->barText_(pieces[k], t.text)}));
            continue;
        }
        if (line.starts_with("  ") || line.find("   ") != std::string::npos) { // lined up by its spaces: kept
            out.push_back(ftxui::text(line) | ftxui::color(t.text));
            continue;
        }
        for (const std::string& piece: wrap_(plain_md_(line), room))
            out.push_back(ftxui::text(piece) | ftxui::color(t.text));
    }
    return out;
}

ftxui::Element cluster::tty_ui::TtyUi::panels_(const cluster::Snapshot& s, const int height)
{
    static cluster::Git git; // lives as long as the program (its refresh threads)
    const cluster::Metrics& m = s.metrics;
    ftxui::Elements blocks;  // one line each: scrolled when there are more than the room
    const std::function<void(const std::string&, ftxui::Elements)> section = [&](const std::string& name, ftxui::Elements body) {
        blocks.push_back(ftxui::text(name) | ftxui::bold | ftxui::color(this->_theme.accent));
        for (ftxui::Element& element: body)
            blocks.push_back(std::move(element));
        blocks.push_back(ftxui::text(""));
    };
    // a label / value: one row, or more when both do not fit (never past the panel, never glued)
    const std::function<void(ftxui::Elements&, const std::string&, const std::string&)> put = [&](ftxui::Elements& body, const std::string& left, const std::string& right) {
        for (const auto &[key, value]: cluster::fit_rows(left, right, 36))
            body.push_back(ftxui::hbox({ftxui::text(key) | ftxui::color(this->_theme.muted), ftxui::filler(), ftxui::text(value) | ftxui::color(this->_theme.text)}));
    };

    if (s.spec.panels.contains("tokens")) {
        // the new tokens (in + written to the cache + out) apart from the ones read again from the cache at every step
        const std::function<std::string(const cluster::Usage&)> split = [](const cluster::Usage& u) {
            return cluster::human_tokens(u.input + u.cacheCreation + u.output) + (u.cacheRead > 0 ? " +" + cluster::human_tokens(u.cacheRead) + " cache" : "");
        };
        ftxui::Elements tokens;
        put(tokens, "last turn", m.last.total() > 0 ? split(m.last) : "-"); // none since it was restored: not known, never 0
        const std::function<void(const cluster::Usage&)> detail = [&](const cluster::Usage& u) {
            const std::pair<std::string, std::string> two = cluster::usage_detail2(u);
            tokens.push_back(ftxui::text(" " + two.first) | ftxui::color(this->_theme.muted) | ftxui::dim);
            tokens.push_back(ftxui::text(" " + two.second) | ftxui::color(this->_theme.muted) | ftxui::dim);
        };
        if (m.last.total() > 0) detail(m.last);
        // ~: guessed while it streams, the real ones once the API tells them; a provider telling them at its end only: said so, never a 0
        put(tokens, "current", s.state == cluster::State::Working && m.current.total() == 0 ? "not told yet" : (m.estimated ? "~" : "") + split(m.current));
        const cluster::Usage since = cluster::live_total(m); // the turn running in it
        put(tokens, "total", (m.estimated && m.current.total() > 0 ? "~" : "") + split(since));
        if (m.unsplit) tokens.push_back(ftxui::text(" its kinds: not known (older state)") | ftxui::color(this->_theme.muted) | ftxui::dim);
        else if (since.total() > 0) detail(since);
        put(tokens, "turns", cluster::live_turns(m) > 0 || since.total() == 0 ? std::to_string(cluster::live_turns(m)) : "-");
        section("Tokens", std::move(tokens));
    }
    if (s.spec.panels.contains("context") && m.contextWindow <= 0 && s.context.at == 0) {
        // another agent than Claude Code: its window not told (never a gauge against a guess)
        ftxui::Elements body;
        put(body, m.contextUsed > 0 ? cluster::human_tokens(m.contextUsed) : "used", m.contextUsed > 0 ? "" : "not available");
        put(body, "window", "not available");
        section("Context", std::move(body));
    } else if (s.spec.panels.contains("context")) {
        const bool parts = s.context.at != 0 && !s.context.parts.empty();   // what fills it, told by claude (its estimate after the last turn)
        const std::int64_t used = parts ? std::max(s.context.total, m.contextUsed) : m.contextUsed;
        const std::int64_t window = std::max<std::int64_t>({parts ? s.context.window : 0, m.contextWindow, 1});
        const float ratio = static_cast<float>(used) / static_cast<float>(window);
        const std::string guess = m.estimated && used == m.contextUsed ? "~" : ""; // guessed while the turn streams
        ftxui::Elements body;
        put(body, guess + cluster::human_tokens(used) + " / " + cluster::human_tokens(window), guess + std::to_string(static_cast<int>(ratio * 100)) + "%");
        if (!parts) {
            body.push_back(ftxui::gauge(ratio) | ftxui::color(ratio > 0.8f ? this->_theme.warn : this->_theme.accent));
        } else {
            // like /context of Claude Code: a bar by part (what fills it, the free room, the room kept for the compaction), their legend
            const cluster::ContextUsage& c = s.context;
            const std::int64_t buffer = c.threshold > 0 ? std::max<std::int64_t>(0, window - c.threshold) : 0;
            constexpr int cells = 34;
            std::vector<std::pair<std::int64_t, ftxui::Color>> shares;
            std::int64_t told = 0;
            for (const cluster::ContextPart& part: c.parts)
                if (part.kind == "used" && part.tokens > 0) {
                    shares.emplace_back(part.tokens, context_color_(part.id, this->_theme));
                    told += part.tokens;
                }
            if (used > told) shares.emplace_back(used - told, context_color_("messages", this->_theme)); // the last turn, not counted yet
            ftxui::Elements bar;
            int drawn = 0;
            std::int64_t sum = 0;
            for (const auto &[tokens, color]: shares) {
                sum += tokens;
                const int upTo = std::min(cells, static_cast<int>((sum * cells + window - 1) / window));
                for (; drawn < upTo; ++drawn)
                    bar.push_back(ftxui::text("█") | ftxui::color(color));
            }
            const int freeUpTo = std::max(drawn, cells - static_cast<int>((buffer * cells) / window));
            for (; drawn < freeUpTo; ++drawn)
                bar.push_back(ftxui::text("░") | ftxui::color(this->_theme.border));
            for (; drawn < cells; ++drawn)
                bar.push_back(ftxui::text("▒") | ftxui::color(this->_theme.warn) | ftxui::dim);
            body.push_back(ftxui::hbox(std::move(bar)));
            if (c.threshold > 0)
                put(body, "auto-compact at", cluster::human_tokens(c.threshold) + " (" + std::to_string(c.threshold * 100 / window) + "%)");
            else put(body, "auto-compact", "off");
            if (const cluster::ContextCap cap = cluster::context_cap(this->_manager.config(), s.spec); cap.size != "auto") // the rule that set it
                put(body, "at most " + cap.size, "from: " + cap.from);
            // what came since claude told them (the turn running, the last answer) counted in its messages, ~: guessed until it tells them again
            std::int64_t since = std::max<std::int64_t>(0, used - told);
            for (const cluster::ContextPart& part: c.parts) {
                const bool messages = part.kind == "used" && part.id == "messages";
                const std::int64_t tokens = part.tokens + (messages ? std::exchange(since, 0) : 0);
                if (tokens <= 0 || part.kind == "free") continue;
                const bool aside = part.kind != "used";   // deferred: not in the context; the buffer: kept free
                const std::string mark = part.kind == "buffer" ? "▒ " : aside ? "· " : "■ ";
                body.push_back(ftxui::hbox({ftxui::text(mark) | ftxui::color(part.kind == "buffer" ? this->_theme.warn : aside ? this->_theme.muted
                    : context_color_(part.id, this->_theme)), ftxui::text(cluster::one_line(part.name, 24)) | ftxui::color(aside ? this->_theme.muted : this->_theme.text),
                    ftxui::filler(), ftxui::text((tokens != part.tokens ? " ~" : " ") + cluster::human_tokens(tokens)) | ftxui::color(this->_theme.muted)})
                    | (aside ? ftxui::dim : ftxui::nothing));
            }
            if (since > 0) // no messages told yet: theirs alone
                body.push_back(ftxui::hbox({ftxui::text("■ ") | ftxui::color(context_color_("messages", this->_theme)), ftxui::text("Messages") | ftxui::color(this->_theme.text),
                    ftxui::filler(), ftxui::text(" ~" + cluster::human_tokens(since)) | ftxui::color(this->_theme.muted)}));
            put(body, "free", cluster::human_tokens(std::max<std::int64_t>(0, window - used - buffer)));
        }
        section("Context", std::move(body));
    }
    if (s.spec.panels.contains("cost")) {
        // the turn running: its cost guessed from its tokens so far (claude tells its own at its end, added to the session then)
        const std::optional<double> turn = cluster::running_cost(this->_manager.config(), s);
        ftxui::Elements body;
        put(body, "session", m.costKnown ? (turn ? "~" : "") + cluster::human_cost(cluster::live_cost(this->_manager.config(), s)) : "local / unknown");
        if (turn) {
            // its parts, live with its tokens (input, output, cache written, cache read): what makes the turn cost what it does
            put(body, "this turn", "~" + cluster::human_cost(*turn));
            const std::string model = s.modelUsed.empty() ? s.spec.model : s.modelUsed;
            for (const auto &[name, cost]: cluster::turn_parts(this->_manager.config(), m, model))
                put(body, "  · " + name, "~" + cluster::human_cost(cost));
        }
        put(body, "last turn", m.costKnown && (m.lastCost > 0.0 || m.last.total() > 0) ? cluster::human_cost(m.lastCost) : "-");
        put(body, cluster::keep_warm_on(this->_manager.config(), s) ? "cache ♨" : "cache", cluster::cache_text(this->_manager.config(), s)); // before it unloads
        if (this->_manager.config().budget > 0) put(body, "budget", cluster::human_cost(this->_manager.config().budget));
        // its reset: how long before it (redrawn every second)
        const std::function<std::string(const char*, std::int64_t)> limit = [](const char* name, const std::int64_t reset) {
            const std::string left = cluster::left_time(reset);
            return std::string(name) + (left.empty() ? "" : " (" + left + ")");
        };
        // the limits of its vendor (one value a window, the account's or a turn's: not this session's own old one)
        const std::function<void(const char*, const char*)> window = [&](const char* label, const char* name) {
            const std::optional<cluster::UsageWindow> w = this->_manager.limitWindow(this->_manager.vendorOf(s.spec.backend), name);
            const std::optional<double> now = w ? this->_manager.usedNow(this->_manager.vendorOf(s.spec.backend), name) : std::nullopt; // ~: since its report
            if (w) put(body, limit(label, w->reset), (now ? "~" : "") + cluster::percent_label(now.value_or(w->used) * 100.0)
                + (w->at > 0 && cluster::now() - w->at >= 900 ? " (" + cluster::human_age(w->at) + " old)" : std::string()));
        };
        window("5h limit", "5h");
        for (const auto &[key, value]: cluster::burn_rows(this->_manager.burn(), false)) // A.d: pace, run-out
            put(body, key, value);
        window("7d limit", "7d");
        section("Cost", std::move(body));
    }
    if (s.spec.panels.contains("usage")) {
        // the vendor of the session over every session and run: today, 7 days, lifetime, its limits left
        ftxui::Elements body;
        for (const auto &[left, right]: this->_manager.usageLines(s))
            put(body, left, right);
        section("Usage", std::move(body));
    }
    if (s.spec.panels.contains("skills")) {
        ftxui::Elements body;
        for (const std::string& skill: s.skillsLoaded)
            body.push_back(ftxui::text("● " + skill) | ftxui::color(this->_theme.ok));
        if (s.skillsLoaded.empty()) body.push_back(ftxui::text("none loaded") | ftxui::color(this->_theme.muted) | ftxui::dim);
        body.push_back(ftxui::text(std::to_string(s.skillsAvailable.size()) + " available") | ftxui::color(this->_theme.muted) | ftxui::dim);
        section("Skills", std::move(body));
    }
    if (s.spec.panels.contains("git") || s.spec.panels.contains("diff")) {
        const cluster::GitInfo info = git.info(s.spec.cwd, s.spec.panels.contains("diff"));
        if (info.repository && s.spec.panels.contains("git")) {
            ftxui::Elements body = {ftxui::text(" " + info.branch) | ftxui::color(this->_theme.ok) | ftxui::bold};
            for (std::size_t i = 0; i < info.graph.size() && i < 14; ++i)
                body.push_back(ftxui::text(cluster::one_line(info.graph[i], 34)) | ftxui::color(this->_theme.muted));
            section("Git", std::move(body));
        } else if (s.spec.panels.contains("git") && info.time > 0) {
            section("Git", {ftxui::text("not a repository") | ftxui::color(this->_theme.muted) | ftxui::dim});
        }
        if (info.repository && s.spec.panels.contains("diff")) {
            ftxui::Elements body;
            for (const std::string& stat: info.diffStat)
                body.push_back(ftxui::text(cluster::one_line(stat, 34)) | ftxui::color(this->_theme.muted));
            for (std::size_t i = 0; i < info.diff.size() && i < 40; ++i) {
                const std::string& d = info.diff[i];
                const ftxui::Color tint = d.starts_with("+") ? this->_theme.ok : d.starts_with("-") ? this->_theme.error : this->_theme.muted;
                body.push_back(ftxui::text(cluster::one_line(d, 34)) | ftxui::color(tint));
            }
            if (body.empty()) body.push_back(ftxui::text("no change") | ftxui::color(this->_theme.muted) | ftxui::dim);
            section("Diff", std::move(body));
        }
    }
    if (s.spec.panels.contains("tools")) {
        ftxui::Elements body;
        const std::size_t start = s.tools.size() > 10 ? s.tools.size() - 10 : 0;
        for (std::size_t i = start; i < s.tools.size(); ++i) {
            const cluster::ToolRun& t = s.tools[i];
            const ftxui::Color tint = !t.done ? this->_theme.accent : t.error ? this->_theme.error : this->_theme.ok;
            body.push_back(ftxui::hbox({ftxui::text(t.done ? (t.error ? "✗ " : "✓ ") : "… ") | ftxui::color(tint), ftxui::text(cluster::one_line(t.name + " " + t.summary, 30)) | ftxui::color(this->_theme.muted)}));
        }
        if (body.empty()) body.push_back(ftxui::text("none yet") | ftxui::color(this->_theme.muted) | ftxui::dim);
        section("Tools", std::move(body));
    }
    if (s.spec.panels.contains("tasks")) {
        ftxui::Elements body;
        for (const cluster::Todo& d: s.todos)
            body.push_back(ftxui::hbox({ftxui::text(d.status == "completed" ? "☒ " : d.status == "in_progress" ? "◼ " : "☐ ")
                | ftxui::color(d.status == "completed" ? this->_theme.ok : d.status == "in_progress" ? this->_theme.accent : this->_theme.muted),
                ftxui::text(cluster::one_line(d.content, 30)) | ftxui::color(d.status == "completed" ? this->_theme.muted : this->_theme.text)}));
        for (const cluster::Task& task: this->_manager.tasks())
            if (!task.archived && (task.session == s.spec.id || task.target == s.spec.id) && (task.status == "queued" || task.status == "running"))
                body.push_back(ftxui::text((task.status == "running" ? "▶ " : "◌ ") + task.id + " " + cluster::one_line(task.prompt, 26)) | ftxui::color(this->_theme.muted));
        if (body.empty()) body.push_back(ftxui::text("no todo list, no task") | ftxui::color(this->_theme.muted) | ftxui::dim);
        section("Tasks", std::move(body));
    }
    if (s.spec.panels.contains("files")) {
        ftxui::Elements body;
        for (const std::string& file: s.files)
            body.push_back(ftxui::text(cluster::one_line(cluster::short_path(file), 32)) | ftxui::color(this->_theme.text));
        if (body.empty()) body.push_back(ftxui::text("none") | ftxui::color(this->_theme.muted) | ftxui::dim);
        section("Files", std::move(body));
    }
    if (blocks.empty()) return ftxui::emptyElement();
    // the lines of the room, from the scroll: "▲ n" above, "▼ n more" below (the wheel over them, Ctrl+↑ / ↓)
    const int room = std::max(3, height);
    const int total = static_cast<int>(blocks.size());
    this->_panelScroll = std::clamp(this->_panelScroll, 0, std::max(0, total - room));
    ftxui::Elements shown;
    if (this->_panelScroll > 0) shown.push_back(ftxui::text("▲ " + std::to_string(this->_panelScroll) + " above") | ftxui::color(this->_theme.muted) | ftxui::dim);
    const int from = this->_panelScroll + (this->_panelScroll > 0 ? 1 : 0);
    const int fit = room - (this->_panelScroll > 0 ? 1 : 0);
    const bool more = total - from > fit;
    for (int i = from; i < total && static_cast<int>(shown.size()) < (more ? room - 1 : room); ++i)
        shown.push_back(std::move(blocks[static_cast<std::size_t>(i)]));
    this->_panelHidden = more ? total - from - (room - 1 - (this->_panelScroll > 0 ? 1 : 0)) : 0;
    if (more) shown.push_back(ftxui::text("▼ " + std::to_string(this->_panelHidden) + " more (wheel, Ctrl+↓)") | ftxui::color(this->_theme.muted) | ftxui::dim);
    return ftxui::vbox(std::move(shown)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 36) | ftxui::reflect(this->_panelBox);
}

std::string cluster::tty_ui::TtyUi::fit_path_(const std::string& path, const int room)
{
    // "~/…/its/last/folders": its last folders kept while they fit, never cut inside one (the last one alone: "…/name")
    if (ftxui::string_width(path) <= room) return path;
    const std::vector<std::string> parts = cluster::split(path, '/');
    const std::string head = path.starts_with("~/") ? "~/…" : "…";
    std::string tail;
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
        const std::string next = "/" + *it + tail;
        if (!tail.empty() && ftxui::string_width(head + next) > room) break;
        tail = next;
    }
    return head + tail;
}

std::string cluster::tty_ui::TtyUi::short_mode_(const std::string& mode)
{
    // the permission mode in a narrow header
    if (mode == "bypassPermissions") return "bypass";
    if (mode == "acceptEdits") return "edits";
    return mode;
}

std::string cluster::tty_ui::TtyUi::whereOf_(const cluster::Snapshot& s)
{
    // " · <branch> · <computer> · pid <n>" (its branch read again every 5 s)
    const std::int64_t now = cluster::now();
    if (now - this->_branchAt[s.spec.id] >= 5) {
        this->_branches[s.spec.id] = cluster::git_branch(cluster::expand_home(s.spec.cwd));
        this->_branchAt[s.spec.id] = now;
    }
    const std::string branch = this->_branches[s.spec.id];
    return (branch.empty() ? "" : " · ⎇ " + branch) + " · " + this->_host + (s.pid > 0 ? " · pid " + std::to_string(s.pid) : "");
}
