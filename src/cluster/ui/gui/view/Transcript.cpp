/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Transcript.cpp

File Description:
##  Window front-end: the transcript of a session drawn
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/Background.hpp"
#include "cluster/ui/gui/GuiUi.hpp"
#include "cluster/base/Field.hpp"

void cluster::gui_ui::SessionView::update(const cluster::Snapshot& s, const cluster::Style& st, cluster::Manager& manager, const bool compact, cluster::Reveal& reveal, const bool expanded)
{
    this->drawnBy = &manager;
    static cluster::Git git; // lives as long as the program (its refresh threads)
    const cluster::Metrics& m = s.metrics;
    this->id = s.spec.id;

    // header
    if (cluster::now() - this->branchAt >= 5) { // its git branch, read again every 5 s
        this->branch = cluster::git_branch(cluster::expand_home(s.spec.cwd));
        this->branchAt = cluster::now();
    }
    const std::string model = cluster::model_label(s.spec.backend, s.modelUsed);
    const bool busy = cluster::background_busy(s); // its turn over, its background still running: purple, said
    const std::string tone = s.state == cluster::State::Error ? st.error : s.state == cluster::State::Working ? st.ok : s.state == cluster::State::Waiting ? st.warn
        : busy ? busy_color_(st) : st.muted;
    const std::function<QString(const std::string&, const std::string&)> chip = [&st](const std::string& color, const std::string& text) {
        return pill_(text, color, mix_(st.surface, color, 0.2));
    };
    const cluster::Json kind = cluster::kind_style_json(s.spec); // its kind: a badge in its colour after its name
    QString head = "<span style=\"font-size:11.5pt\"><b>" + esc_(s.spec.name) + "</b></span>&nbsp;"
        + pill_(kind.value("icon", std::string()) + " " + kind.value("label", std::string()), st.bg, kind.value("color", st.muted), false, true, 8.5) + "&nbsp;"
        + (manager.stayAwake() ? pill_("☾ awake", st.bg, st.warn, false, true, 8.5) + "&nbsp;" : QString()) + "&nbsp;" + chip(tone, busy ? std::string("~_~ background") : std::string(cluster::state_label(s))) + "&nbsp; "
        + chip(st.accent, model) + "&nbsp; " + chip(manager.authKind(s.spec.backend) == "api" ? st.warn : st.ok, manager.authKind(s.spec.backend))
        + "&nbsp; " + chip(st.muted, cluster::effort_label(s.spec.effort, manager.config().effort, s.spec.backend, s.modelUsed)) + "&nbsp; " + chip(st.muted, "mode " + s.spec.mode)
        + (compact ? QString() : "&nbsp;&nbsp;<a href=\"cluster-folder:\" style=\"color:" + q_(st.muted) + ";text-decoration:none;font-family:monospace;font-size:9pt\">"
            + esc_(cluster::short_path(s.spec.cwd)) + "</a>" + span_(st.muted, "<span style=\"font-family:monospace;font-size:9pt\">" + esc_(
                (this->branch.empty() ? std::string() : "  ⎇ " + this->branch) + "  " + cluster::host_name() + (s.pid > 0 ? "  pid " + std::to_string(s.pid) : ""))
            + "</span>") + "&nbsp; <a href=\"cluster-terminal:\" style=\"color:" + q_(st.accent) + ";text-decoration:none;font-size:9pt\">terminal</a>"
            + (s.warning.empty() || cluster::now() - s.warningAt >= 60 ? QString() : "<br>" + span_(st.warn, "⚠ " + esc_(cluster::one_line(s.warning, 160))))
            + (cluster::resumable(s).empty() ? QString() : "&nbsp; <a href=\"cluster-resume:\" style=\"color:" + q_(st.warn) + ";text-decoration:none;font-weight:600\">"
                + (cluster::resumable(s) == "retry" ? QString("retry now") : cluster::resumable(s) == "failed" ? QString("retry") : QString("continue")) + "</a>"));
    if (const std::string work = cluster::background_badge(s, manager.jobsState(), true); !work.empty()) // what runs behind it, a counter per kind (a click: the list)
        head += "&nbsp; <a href=\"cluster-agents:\" style=\"text-decoration:none\">" + chip(st.accent, work) + "</a>";
    if (!s.lastError.empty()) head += "<br>" + span_(st.error, esc_(cluster::one_line(s.lastError, 200)));
    if (!s.remoteUrl.empty() || !s.bridgeState.empty())
        head += "<br>" + span_(st.accent, "Remote Control " + esc_(s.bridgeState.empty() ? std::string("on") : s.bridgeState) + (s.remoteUrl.empty() ? QString()
            : ": <a href=\"" + q_(s.remoteUrl) + "\">" + esc_(s.remoteUrl) + "</a>")) + span_(st.muted, "  (live on claude.ai and here)");
    this->header->setText(head);
    // the links of the transcript in the accent (the dark blue of Qt unreadable on a dark style)
    const QString links = "a { color: " + q_(st.accent) + "; text-decoration: none; }";
    if (this->log->document()->defaultStyleSheet() != links) this->log->document()->setDefaultStyleSheet(links);
    if (this->outline) {
        const QColor color(q_(this->property("active").toBool() ? st.accent : st.border));
        if (color != this->outline->color) {
            this->outline->color = color;
            this->outline->update();
        }
    }

    this->transcript(s, st, manager, compact, reveal, expanded);

    // the pinned item: the display as it is now (a checklist ticked, a form submitted: drawn again), or the message
    const cluster::Json pinned = compact ? cluster::Json() : cluster::display_pinned(s);
    if (!pinned.is_object()) {
        this->pinBox->setVisible(false);
        this->pinKey.clear();
        this->pinHtml.clear();
    } else {
        const std::string title = s.spec.pin.value("title", std::string("pinned"));
        this->pinFolded = s.spec.pinFolded;
        const std::string drawn = pinned.dump(-1, ' ', false, cluster::JSON_LENIENT) + "|" + title + "|" + st.name + "|" + (this->pinFolded ? "f" : "") + std::to_string(this->width() / 40);
        this->pinBox->setVisible(true);
        if (drawn != this->pinKey) {
            this->pinKey = drawn;
            this->pinFold->setText(QString(this->pinFolded ? "▸ " : "▾ ") + "📌 " + q_(cluster::one_line(title, 80)));
            this->pinLog->setVisible(!this->pinFolded);
            QString html;
            if (pinned.contains("role")) html = "<p>" + span_(st.text, esc_(pinned.value("text", std::string()))) + "</p>";
            else html = this->displayHtml(pinned, s.spec.id + "-pin-" + std::to_string(s.spec.pin.value("at", std::int64_t{0})), st, false);
            QScrollBar* pinBar = this->pinLog->verticalScrollBar();
            const int pinValue = pinBar->value();
            this->pinHtml = html;
            this->pinLog->setHtml(html);
            this->pinLog->document()->setTextWidth(std::max(200, this->width() - 70));
            // its height: the item whole up to a third of the view, scrolling inside past it
            const int wanted = static_cast<int>(this->pinLog->document()->size().height()) + 16;
            this->pinLog->setFixedHeight(std::clamp(wanted, 40, std::max(80, this->height() / 3)));
            pinBar->setValue(pinValue);
        }
    }

    // permission bar (a question of this sub-session shown on the global session: it waits there)
    this->permBar->setVisible(s.asked() > 0);
    const std::optional<cluster::Ask> asked = manager.asking().current();
    if (asked && asked->session == s.spec.id && s.spec.id != GLOBAL_ID && manager.config().questionsToGlobal) {
        this->permLabel->setText(span_(st.muted, q_(s.spec.name + " waits for your answer: its question is on the global session ("
            + manager.config().keys.at("global") + ")"), true));
    } else if (const cluster::Permission* first = s.firstAsked()) {
        const cluster::Permission& p = *first;
        this->permLabel->setText(span_(p.safety ? st.error : st.warn, p.safety ? "safety check" : "permission", true) + "  " + esc_(p.tool + ": " + cluster::one_line(p.description, 140))
            + (p.reason.empty() ? QString() : "<br>" + span_(st.muted, esc_("why: " + cluster::one_line(p.reason, 240)))));
    }

    // panels
    if (compact) return;
    QString p;
    const std::function<QString(const std::string&, const std::string&)> line = [&](const std::string& left, const std::string& right) -> QString {
        return "<tr><td>" + span_(st.muted, esc_(left)) + "&nbsp;</td><td align=\"right\">" + esc_(right) + "</td></tr>"; // never glued
    };
    const std::function<QString(const std::string&)> title = [&](const std::string& name) -> QString {return "<p style=\"margin-top:8px\">" + span_(st.accent, esc_(name), true) + "</p>";};
    if (s.spec.panels.contains("tokens")) {
        // the new tokens apart from the ones read again from the cache at every step
        const std::function<std::string(const cluster::Usage&)> split = [](const cluster::Usage& u) {
            return cluster::human_tokens(u.input + u.cacheCreation + u.output) + (u.cacheRead > 0 ? " +" + cluster::human_tokens(u.cacheRead) + " cache" : "");
        };
        p += title("Tokens") + "<table width=\"100%\">" + line("last turn", m.last.total() > 0 ? split(m.last) : "-")
            + (m.last.total() > 0 ? "<tr><td colspan=\"2\">" + span_(st.muted, esc_(cluster::usage_detail2(m.last).first)) + "<br>" + span_(st.muted, esc_(cluster::usage_detail2(m.last).second)) + "</td></tr>" : QString())
            // a provider telling its counts at the end of a turn only: said so, never a 0
            + line("current", s.state == cluster::State::Working && m.current.total() == 0 ? "not told yet" : (m.estimated ? "~" : "") + split(m.current)) + line("total", (m.estimated && m.current.total() > 0 ? "~" : "") + split(cluster::live_total(m))) // ~: guessed while it streams
            + (m.unsplit ? "<tr><td colspan=\"2\">" + span_(st.muted, "its kinds: not known (older state)") + "</td></tr>"
                : cluster::live_total(m).total() > 0 ? "<tr><td colspan=\"2\">" + span_(st.muted, esc_(cluster::usage_detail2(cluster::live_total(m)).first)) + "<br>" + span_(st.muted, esc_(cluster::usage_detail2(cluster::live_total(m)).second)) + "</td></tr>" : QString())
            + line("turns", cluster::live_turns(m) > 0 || cluster::live_total(m).total() == 0 ? std::to_string(cluster::live_turns(m)) : "-") + "</table>";
    }
    if (s.spec.panels.contains("context") && m.contextWindow <= 0 && s.context.at == 0) {
        // another agent than Claude Code: its window not told (never a gauge against a guess)
        p += title("Context") + "<table width=\"100%\">" + line(m.contextUsed > 0 ? cluster::human_tokens(m.contextUsed) : std::string("used"), m.contextUsed > 0 ? "" : "not available")
            + line("window", "not available") + "</table>";
    } else if (s.spec.panels.contains("context")) {
        // like /context of Claude Code once claude told what fills it: a bar by part, the free room, the room kept for the compaction, a legend
        const bool parts = s.context.at != 0 && !s.context.parts.empty();
        const std::int64_t used = parts ? std::max(s.context.total, m.contextUsed) : m.contextUsed;
        const std::int64_t window = std::max<std::int64_t>({parts ? s.context.window : 0, m.contextWindow, 1});
        const int percent = static_cast<int>(std::min<std::int64_t>(100, 100 * used / window));
        const std::string guess = m.estimated && used == m.contextUsed ? "~" : ""; // guessed while the turn streams
        p += title("Context") + "<table width=\"100%\">" + line(guess + cluster::human_tokens(used) + " / " + cluster::human_tokens(window), guess + std::to_string(percent) + "%")
            + "</table><table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>";
        if (!parts) {
            p += (percent > 0 ? "<td width=\"" + QString::number(percent) + "%\" bgcolor=\"" + q_(percent > 80 ? st.warn : st.accent) + "\">&nbsp;</td>" : QString())
                + (percent < 100 ? "<td bgcolor=\"" + q_(st.border) + "\">&nbsp;</td>" : QString()) + "</tr></table>";
        } else {
            const std::int64_t buffer = s.context.threshold > 0 ? std::max<std::int64_t>(0, window - s.context.threshold) : 0;
            const std::function<QString(std::int64_t, const std::string&)> cell = [&](const std::int64_t tokens, const std::string& color) -> QString {
                const int width = static_cast<int>(tokens * 1000 / window);
                return width <= 0 ? QString() : "<td width=\"" + QString::number(width / 10.0, 'f', 1) + "%\" bgcolor=\"" + q_(color) + "\">&nbsp;</td>";
            };
            std::int64_t told = 0;
            for (const cluster::ContextPart& part: s.context.parts)
                if (part.kind == "used" && part.tokens > 0) told += part.tokens;
            // what came since claude told them (the turn running, the last answer) counted in its messages, ~: guessed until it tells them again
            std::int64_t since = std::max<std::int64_t>(0, used - told);
            QString legend;
            const std::function<void(const std::string&, const std::string&, const std::string&, const std::string&)> row =
                [&](const std::string& mark, const std::string& color, const std::string& name, const std::string& tokens) {
                    legend += "<tr><td>" + span_(color, QString::fromStdString(mark)) + span_(mark == "\u25a0 " ? st.text : st.muted, esc_(name)) + "</td><td align=\"right\">"
                        + span_(st.muted, esc_(tokens)) + "</td></tr>";
                };
            for (const cluster::ContextPart& part: s.context.parts) {
                const bool messages = part.kind == "used" && part.id == "messages";
                const std::int64_t tokens = part.tokens + (messages ? std::exchange(since, 0) : 0);
                if (tokens <= 0 || part.kind == "free") continue;
                const std::string color = part.kind == "used" && !cluster::context_color(part.id).empty() ? cluster::context_color(part.id) : part.kind == "buffer" ? st.warn : st.muted;
                if (part.kind == "used") p += cell(tokens, color);
                row(part.kind == "buffer" ? "\u2592 " : part.kind == "used" ? "\u25a0 " : "\u00b7 ", color, part.name, (tokens != part.tokens ? "~" : "") + cluster::human_tokens(tokens));
            }
            if (since > 0) { // no messages told yet: theirs alone
                p += cell(since, cluster::context_color("messages"));
                row("\u25a0 ", cluster::context_color("messages"), "Messages", "~" + cluster::human_tokens(since));
            }
            p += cell(std::max<std::int64_t>(0, window - used - buffer), st.border) + cell(buffer, st.warn) + "</tr></table><table width=\"100%\">"
                + (s.context.threshold > 0 ? line("auto-compact at", cluster::human_tokens(s.context.threshold) + " (" + std::to_string(s.context.threshold * 100 / window) + "%)")
                    : line("auto-compact", "off"))
                + (cluster::context_cap(manager.config(), s.spec).size == "auto" ? QString() : line("at most " + cluster::context_cap(manager.config(), s.spec).size,
                    "from: " + cluster::context_cap(manager.config(), s.spec).from))
                + (cluster::overview_waits(s.spec.id).empty() ? QString() : line("waits", cluster::overview_waits(s.spec.id) + " (/update session: now)"))
                + legend + line("free", cluster::human_tokens(std::max<std::int64_t>(0, window - used - buffer))) + "</table>";
        }
    }
    if (s.spec.panels.contains("cost")) {
        // the turn running: its cost guessed from its tokens so far (claude tells its own at its end, added to the session then)
        const std::optional<double> turn = cluster::running_cost(manager.config(), s);
        const std::function<QString()> turnParts = [&]() {
            QString rows;
            const std::string model = s.modelUsed.empty() ? s.spec.model : s.modelUsed;
            for (const auto &[name, cost]: cluster::turn_parts(manager.config(), m, model))
                rows += line("  · " + name, "~" + cluster::human_cost(cost));
            return rows;
        };
        p += title("Cost") + "<table width=\"100%\">" + line("session", m.costKnown ? (turn ? "~" : "") + cluster::human_cost(cluster::live_cost(manager.config(), s)) : "local / unknown")
            + (turn ? line("this turn", "~" + cluster::human_cost(*turn)) : QString())
            + (turn ? turnParts() : QString())   // its cost by part, live with its tokens
            + line("last turn", m.costKnown && (m.lastCost > 0.0 || m.last.total() > 0) ? cluster::human_cost(m.lastCost) : "-")
            + line(cluster::keep_warm_on(manager.config(), s) ? "cache ♨" : "cache", cluster::cache_text(manager.config(), s)); // before it unloads
        if (manager.config().budget > 0) p += line("budget", cluster::human_cost(manager.config().budget));
        // its reset: how long before it
        const std::function<std::string(const char*, std::int64_t)> limit = [](const char* name, const std::int64_t reset) {
            const std::string left = cluster::left_time(reset);
            return std::string(name) + (left.empty() ? "" : " (" + left + ")");
        };
        // the limits of its vendor (one value a window, the account's or a turn's: not this session's own old one)
        const std::function<void(const char*, const char*)> window = [&](const char* label, const char* name) {
            const std::optional<cluster::UsageWindow> w = manager.limitWindow(manager.vendorOf(s.spec.backend), name);
            const std::optional<double> now = w ? manager.usedNow(manager.vendorOf(s.spec.backend), name) : std::nullopt; // ~: since its report
            if (w) p += line(limit(label, w->reset), (now ? "~" : "") + cluster::percent_label(now.value_or(w->used) * 100.0)
                + (w->at > 0 && cluster::now() - w->at >= 900 ? " (" + cluster::human_age(w->at) + " old)" : std::string()));
        };
        window("5h limit", "5h");
        for (const auto &[burnKey, burnValue]: cluster::burn_rows(manager.burn(), false)) // A.d: pace, run-out
            p += line(burnKey, burnValue);
        window("7d limit", "7d");
        p += "</table>";
    }
    if (s.spec.panels.contains("usage")) {
        // the vendor of the session over every session and run: today, 7 days, lifetime, its limits left
        p += title("Usage") + "<table width=\"100%\">";
        for (const auto &[left, right]: manager.usageLines(s))
            p += line(left, right);
        p += "</table>";
    }
    if (s.spec.panels.contains("skills")) {
        p += title("Skills");
        for (const std::string& skill: s.skillsLoaded)
            p += "<div>" + span_(st.ok, "● " + esc_(skill)) + "</div>";
        p += "<div>" + span_(st.muted, esc_(s.skillsLoaded.empty() ? "none loaded" : "") + " · " + QString::number(s.skillsAvailable.size()) + " available") + "</div>";
    }
    if (s.spec.panels.contains("git") || s.spec.panels.contains("diff")) {
        const cluster::GitInfo info = git.info(s.spec.cwd, s.spec.panels.contains("diff"));
        if (s.spec.panels.contains("git")) {
            p += title("Git");
            if (!info.repository) p += span_(st.muted, info.time > 0 ? "not a repository" : "…");
            else {
                p += "<div>" + span_(st.ok, " " + esc_(info.branch), true) + "</div><pre style=\"margin:0\">";
                for (std::size_t i = 0; i < info.graph.size() && i < 16; ++i)
                    p += esc_(cluster::one_line(info.graph[i], 40)) + "\n";
                p += "</pre>";
            }
        }
        if (info.repository && s.spec.panels.contains("diff")) {
            p += title("Diff") + "<pre style=\"margin:0\">";
            for (const std::string& stat: info.diffStat)
                p += esc_(cluster::one_line(stat, 40)) + "\n";
            for (std::size_t i = 0; i < info.diff.size() && i < 60; ++i) {
                const std::string& d = info.diff[i];
                p += span_(d.starts_with("+") ? st.ok : d.starts_with("-") ? st.error : st.muted, esc_(cluster::one_line(d, 40))) + "\n";
            }
            p += "</pre>";
        }
    }
    if (s.spec.panels.contains("tools")) {
        p += title("Tools");
        const std::size_t start = s.tools.size() > 12 ? s.tools.size() - 12 : 0;
        for (std::size_t i = start; i < s.tools.size(); ++i) {
            const cluster::ToolRun& t = s.tools[i];
            p += "<div>" + span_(!t.done ? st.accent : t.error ? st.error : st.ok, t.done ? (t.error ? "✗ " : "✓ ") : "… ") + span_(st.muted, esc_(cluster::one_line(t.name + " " + t.summary, 36))) + "</div>";
        }
    }
    if (s.spec.panels.contains("tasks")) {
        p += title("Tasks");
        for (const cluster::Todo& d: s.todos)
            p += "<div>" + span_(d.status == "completed" ? st.ok : d.status == "in_progress" ? st.accent : st.muted, d.status == "completed" ? "☒ " : d.status == "in_progress" ? "◼ " : "☐ ")
                + esc_(cluster::one_line(d.content, 34)) + "</div>";
        for (const cluster::Task& task: manager.tasks())
            if (!task.archived && (task.session == s.spec.id || task.target == s.spec.id) && (task.status == "queued" || task.status == "running"))
                p += "<div>" + span_(st.muted, q_((task.status == "running" ? "▶ " : "◌ ") + task.id + " " + cluster::one_line(task.prompt, 30))) + "</div>";
        if (s.todos.empty()) p += "<div>" + span_(st.muted, "no todo list") + "</div>";
    }
    if (s.spec.panels.contains("files")) {
        p += title("Files");
        for (const std::string& file: s.files)
            p += "<div>" + esc_(cluster::one_line(cluster::short_path(file), 38)) + "</div>";
    }
    this->panels->setText(p);
    this->panels->setVisible(!p.isEmpty() && !this->plain);
    if (this->plain) this->header->setVisible(false);
}

void cluster::gui_ui::SessionView::transcript(const cluster::Snapshot& s, const cluster::Style& st, cluster::Manager& manager, const bool compact, cluster::Reveal& reveal, const bool expanded)
{
    // in two parts: the entries that stay as they are (built again only when they change), then the tail (the one being typed, the text
    // streamed, the live block), replaced alone: what moves never costs the length of the transcript
    this->stale = false;
    const cluster::Config& config = manager.config();
    const cluster::Frame frame = reveal.step(s, config.typewriter, config.typewriterSpeed);
    const std::int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    constexpr std::size_t NONE = static_cast<std::size_t>(-1);
    const bool live = (!s.thinking.empty() && !compact) || s.state == cluster::State::Working;  // the live thinking, the turn going on
    this->working = s.state == cluster::State::Working;
    this->typing = frame.typed != NONE || frame.partialBytes < s.partial.size();
    const std::size_t start = s.entries.size() > this->shownEntries ? s.entries.size() - this->shownEntries : 0;
    const std::size_t cut = std::max(start, std::min(frame.typed != NONE ? frame.typed : frame.visible, s.entries.size()));
    std::size_t bytes = 0;      // an entry changed (a display ticked / clicked / updated): built again
    for (std::size_t i = start; i < cut; ++i)
        bytes += s.entries[i].text.size();
    const bool translating = config.languageWindow && manager.translator().on();    // its translations arriving: looked for again every 2 s
    const std::string key = s.spec.id + "|" + std::to_string(cut) + "|" + std::to_string(start) + "|" + std::to_string(bytes) + "|" + std::to_string(s.older)
        + "|" + std::to_string(this->shownEntries) + (cluster::now_ms() - this->olderAsked < 3000 ? "|loading" : "") + "|" + cluster::state_name(s.state) + "|" + st.name
        + (expanded ? "|e" : "") + (translating ? "|" + std::to_string(ms / 2000) : std::string());
    const std::string moving = std::to_string(frame.typedBytes) + "|" + std::to_string(frame.partialBytes) + "|" + std::to_string(s.thinking.size())
        + (this->working ? "|" + std::to_string(ms / 150) : std::string())
        + (live ? "|" + std::to_string(this->log->viewport()->height()) : std::string()); // its live block pinned at the bottom: drawn again when the view is resized
    const bool rebuilt = key != this->lastKey;
    if (rebuilt || moving != this->tailKey) {
        this->lastKey = key;
        this->tailKey = moving;
        QString html;
        const QString more = " (" + q_(config.keys.contains("expand") ? config.keys.at("expand") : std::string("Ctrl+O")) + " to expand)";
        const std::function<QString(const std::string&)> pre = [](const std::string& text) {return "<pre style=\"margin:0;white-space:pre-wrap\">" + esc_(text) + "</pre>";};
        // a text of a tool: its paths that exist as links (a click opens them, a picture previewed on hover)
        const std::function<QString(const std::string&)> paths = [&s](const std::string& text) {
            QString out;
            std::size_t at = 0;
            for (const cluster::PathLink& link: cluster::path_links(text, s.spec.cwd, cluster::path_folders(text, s.spec.cwd))) {
                if (link.start < at) continue;
                out += esc_(text.substr(at, link.start - at)) + "<a href=\"" + QUrl::fromLocalFile(q_(link.path)).toString(QUrl::FullyEncoded) + "\">" + esc_(link.label) + "</a>";
                at = link.end;
            }
            return out + esc_(text.substr(at));
        };
        // an empty anchor at the start of each entry (xc-e<index>): the right click finds the entry under the mouse by it
        const std::function<QString(const std::size_t)> entryAnchor = [](const std::size_t index) {return "<a name=\"xc-e" + QString::number(index) + "\"></a>";};
        const std::function<void(const std::size_t)> draw = [&](const std::size_t i) {
            const cluster::Entry& e = s.entries[i];
            const std::string text = i == frame.typed ? e.text.substr(0, frame.typedBytes) : e.text;
            if (e.origin == "warm" || (e.kind == cluster::EntryKind::User && e.text == KEEP_WARM_PROMPT)) { // a keep-warm wake-up: one dim line, its answer not drawn
                if (e.kind == cluster::EntryKind::User) html += "<p>" + entryAnchor(i) + "<small>" + span_(st.muted, "♨ kept warm") + "</small></p>";
                return;
            }
            switch (e.kind) {
                case cluster::EntryKind::User: {
                    if (const std::string resume = cluster::resume_line(e.text); !resume.empty()) { // Retry / Continue: a notice, its text in the details
                        html += "<div style=\"margin-top:10px\">" + entryAnchor(i) + span_(st.muted, esc_(resume)) + "</div>";
                        if (expanded) html += "<div style=\"margin-left:16px\">" + span_(st.muted, esc_(e.text)) + "</div>";
                        break;
                    }
                    // an @/path of an attachment (a file that exists) -> link
                    static const std::regex attached(R"(@(/[^\s]+))");
                    const std::function<QString(std::string)> linked = [this, &manager, &st](std::string rest) {
                        QString part;
                        std::smatch match;
                        while (std::regex_search(rest, match, attached)) {
                            const std::string path = match[1].str();
                            std::error_code exists;
                            if (!std::filesystem::is_regular_file(path, exists)) { // not a file: left as typed
                                part += this->sessionLinks(manager, match.prefix().str() + match[0].str(), st.accent);
                                rest = match.suffix().str();
                                continue;
                            }
                            part += this->sessionLinks(manager, match.prefix().str(), st.accent) + "<a href=\"" + QUrl::fromLocalFile(q_(path)).toString() + "\">📄 "
                                + esc_(std::filesystem::path(path).filename().string()) + "</a>";
                            rest = match.suffix().str();
                        }
                        return part + this->sessionLinks(manager, rest, st.accent);
                    };
                    if (text.find_first_of("/#$") != std::string::npos && this->knownAt != manager.version()) {
                        this->known = cluster::slash_known(manager, s.spec.id);
                        this->knownAt = manager.version();
                    }
                    // its skills, files, pictures and pastes a little apart: a lighter weight, the tokens underlined (dotted); its pictures and long
                    // pastes as they were in the prompt ([Image #N], [Pasted text #N +L lines]): links, previewed on hover, a click opens them
                    const cluster::SentShown sent = cluster::sent_shown(text, e.tool, this->known, manager.config().pasteLines, manager.config().pasteChars);
                    QString body;
                    const std::function<void(std::size_t, std::size_t)> runs = [&body, &sent, &linked](std::size_t b, const std::size_t to) {
                        while (b < to) {
                            std::size_t end = b;
                            while (end < to && sent.marks[end] == sent.marks[b])
                                ++end;
                            const QString part = linked(sent.text.substr(b, end - b));
                            body += sent.marks[b] == 1 ? "<span style=\"font-weight:500;text-decoration:underline\">" + part + "</span>"
                                : sent.marks[b] == 2 ? "<span style=\"font-weight:400\">" + part + "</span>" : part;
                            b = end;
                        }
                    };
                    std::size_t done = 0;
                    for (const cluster::SentPart& part: sent.parts) {
                        runs(done, part.start);
                        QString href = QUrl::fromLocalFile(q_(part.path)).toString();
                        if (part.path.empty()) {
                            href = "cluster-paste:" + QString::number(static_cast<qulonglong>(std::hash<std::string>{}(part.text)));
                            this->pastes[href] = {part.label, part.text};
                        }
                        body += "<a href=\"" + href + "\" style=\"font-weight:500;text-decoration:underline\">" + esc_(part.label) + "</a>";
                        done = part.end;
                    }
                    runs(done, sent.text.size());
                    // coloured by its origin (mcp / task), with its label; the user: the accent, as before
                    std::string ink = st.accent;
                    QString lead = "› ";
                    if (cluster::origin_colors().enabled) {
                        const std::string origin = cluster::prompt_origin(e.origin, e.text);
                        if (const std::string color = cluster::origin_color(origin, st.dark); !color.empty()) ink = color;
                        if (const std::string label = cluster::origin_label(origin); !label.empty()) lead += q_(label) + " · ";
                    }
                    html += "<p>" + entryAnchor(i) + span_(ink, lead + body, true) + "</p>";
                    break;
                }
                case cluster::EntryKind::Assistant: {
                    // the translated view ([language]): its translation once known (display only), tagged; Ctrl+K > Original: the originals
                    const std::optional<std::string> translated = manager.config().languageWindow ? manager.translator().get(e.text, "answers") : std::nullopt;
                    const std::string shown = translated ? *translated : text;
                    // its markdown tables drawn as tables (the cells of the terminal's: its font is not fixed, the | would not line up), the rest as written
                    std::vector<std::string> lines;
                    for (std::size_t from = 0, to = 0; from <= shown.size(); from = to + 1) { // every line: split() drops the empty ones
                        to = std::min(shown.find('\n', from), shown.size());
                        lines.push_back(shown.substr(from, to - from));
                    }
                    const std::vector<std::string> folders = cluster::path_folders(shown, s.spec.cwd);
                    std::string pending;
                    bool first = true;
                    bool fence = false;
                    const std::function<void(void)> flush = [this, &manager, &st, &s, &html, &pending, &first, &folders, i, &entryAnchor]() {
                        while (pending.ends_with('\n'))
                            pending.pop_back();
                        if (!pending.empty() || first)
                            html += "<p>" + (first ? entryAnchor(i) : QString()) + span_(st.text, (first ? QString("⏺ ") : QString())
                                + this->sessionLinks(manager, pending, st.accent, s.spec.cwd, folders)) + "</p>";
                        pending.clear();
                        first = false;
                    };
                    for (std::size_t k = 0; k < lines.size(); ++k) {
                        if (cluster::trim(lines[k]).starts_with("```")) fence = !fence;
                        const std::optional<cluster::Table> table = fence || lines[k].find('|') == std::string::npos ? std::nullopt : cluster::table_at(lines, k);
                        if (table && table->header) {
                            flush();
                            html += table_html_(table->grid, true, st, false, table->foot, table->align);
                            k = table->end - 1;
                            continue;
                        }
                        pending += lines[k] + "\n";
                    }
                    flush();
                    if (translated)
                        html += "<p>" + span_(st.muted, esc_(cluster::translated_tag(manager.config().languageTarget, manager.translator().engineOf(e.text)) + " · Ctrl+K > Original")) + "</p>";
                    break;
                }
                case cluster::EntryKind::Thinking:
                    // like Claude Code: folded, Ctrl+O shows it
                    if (compact) break;
                    // its line a link: clicked like the key (shown in full / folded again)
                    html += "<div style=\"margin-top:10px\"><a href=\"cluster-expand:\" style=\"text-decoration:none\">" + span_(st.muted, "<i>∴ Thinking" + (expanded ? QString("…") : more) + "</i>")
                        + "</a></div>";
                    if (expanded) html += "<div style=\"margin-left:16px\">" + span_(st.muted, "<i>" + pre(text) + "</i>") + "</div>";
                    break;
                case cluster::EntryKind::Tool:
                    if (e.tool == "TodoWrite") html += "<div style=\"margin-top:10px\">" + entryAnchor(i) + span_(st.ok, "⏺ <b>Update Todos</b>") + "</div><div style=\"margin-left:16px\">" + span_(st.text, pre(text)) + "</div>";
                    else html += "<div style=\"margin-top:10px\">" + entryAnchor(i) + span_(st.ok, "⏺ <b>" + esc_(e.tool) + "</b>") + span_(st.text, "(" + paths(text) + ")") + "</div>";
                    break;
                case cluster::EntryKind::ToolResult: {
                    // the first lines (Ctrl+O: all)
                    if (compact) break;
                    QStringList parts = q_(text).split('\n');
                    const qsizetype total = parts.size();
                    if (!expanded && total > 3) parts = parts.mid(0, 3);
                    const QString shown = parts.join('\n').trimmed().isEmpty() ? QString("(no output)") : parts.join('\n');
                    if (const std::string said = shown.toStdString(); cluster::answers_result(said)) {
                        // the answers of a question: like a prompt sent (its tokens underlined, its ::sessions links)
                        if (this->knownAt != manager.version()) {
                            this->known = cluster::slash_known(manager, s.spec.id);
                            this->knownAt = manager.version();
                        }
                        const std::vector<std::uint8_t> marks = cluster::answer_marks(said, this->known);
                        QString body;
                        for (std::size_t b = 0; b < said.size();) {
                            std::size_t end = b;
                            while (end < said.size() && marks[end] == marks[b])
                                ++end;
                            const QString part = this->sessionLinks(manager, said.substr(b, end - b), st.accent);
                            body += marks[b] != 0 ? "<span style=\"font-weight:500;text-decoration:underline;color:" + q_(st.accent) + "\">" + part + "</span>" : part;
                            b = end;
                        }
                        html += "<div style=\"margin-left:12px\">" + entryAnchor(i) + span_(st.text, "<pre style=\"margin:0;white-space:pre-wrap\">⎿  " + body + "</pre>") + "</div>";
                    } else html += "<div style=\"margin-left:12px\">" + entryAnchor(i) + span_(st.muted, "<pre style=\"margin:0;white-space:pre-wrap\">"
                        + paths(("⎿  " + shown).replace("\n", "\n   ").toStdString()) + "</pre>") + "</div>";
                    if (total > parts.size()) // a link: clicked like the key
                        html += "<div style=\"margin-left:12px\"><a href=\"cluster-expand:\" style=\"text-decoration:none\">" + span_(st.muted, pre("   … +"
                            + std::to_string(total - parts.size()) + " lines" + more.toStdString())) + "</a></div>";
                    break;
                }
                case cluster::EntryKind::System: html += "<div style=\"margin-top:10px\">" + entryAnchor(i) + span_(st.muted, "· " + this->sessionLinks(manager, text, st.accent, s.spec.cwd)) + "</div>"; break;
                case cluster::EntryKind::Error: html += "<div style=\"margin-top:10px\">" + entryAnchor(i) + span_(st.error, "✗ " + this->sessionLinks(manager, text, st.accent, s.spec.cwd)) + "</div>"; break;
                case cluster::EntryKind::Display: {
                    const cluster::Json d = cluster::json_parse(e.text, nullptr, false);
                    if (d.is_object()) {
                        // of an unexpected shape (an agent wrote it, it stays in the log): said in its place, never the end of this window at each drawing
                        try {
                            QString block = this->displayHtml(d, s.spec.id + "-" + std::to_string(e.time) + "-" + std::to_string(i), st, expanded);
                            html += block.left(block.indexOf('>') + 1) + entryAnchor(i) + block.mid(block.indexOf('>') + 1);   // its anchor inside its first element
                        } catch (const std::exception&) {
                            html += "<div>" + entryAnchor(i) + span_(st.muted, "· (a display of an unexpected shape)") + "</div>";
                        }
                    }
                    break;
                }
            }
        };
        // an entry of an unexpected shape: said in its place, the others drawn
        const std::function<void(const std::size_t)> draw_entry = [&](const std::size_t i) {
            const qsizetype before = html.size();
            try {
                draw(i);
            } catch (const std::exception& e) {
                html.truncate(before);
                html += "<div>" + entryAnchor(i) + span_(st.muted, "· this entry could not be drawn: " + esc_(cluster::one_line(e.what(), 120))) + "</div>";
            }
        };
        QScrollBar* bar = this->log->verticalScrollBar();
        const bool bottom = bar->value() >= bar->maximum() - 4;
        const int value = bar->value();
        const int maximum = bar->maximum();
        // scrolled up: the entry at the top of the view (the last anchor xc-e<index> before it) and how far the view is inside it, to keep that line where it is
        long topEntry = -1;
        int inside = 0;
        QTextDocument* document = this->log->document();
        if (rebuilt) {
            if (!bottom) {
                const int position = this->log->cursorForPosition(QPoint(0, 0)).position();
                QTextBlock topBlock;
                for (QTextBlock block = document->begin(); block.isValid() && block.position() <= position; block = block.next())
                    for (QTextBlock::iterator it = block.begin(); !it.atEnd() && it.fragment().position() <= position; ++it)
                        for (const QString& name: it.fragment().charFormat().anchorNames())
                            if (name.startsWith("xc-e")) {
                                topEntry = name.mid(4).toLong();
                                topBlock = block;
                            }
                if (topEntry >= 0) inside = value - static_cast<int>(document->documentLayout()->blockBoundingRect(topBlock).top());
            }
            if (start > 0 || s.older > 0) { // more above: drawn once the top is reached, else read again from the log of the core
                const std::size_t above = start + s.older;
                html += "<p>" + span_(st.muted, "<i>↑ " + QString::number(above) + (above == 1 ? " older entry" : " older entries")
                    + (cluster::now_ms() - this->olderAsked < 3000 ? " - loading…" : " - scroll up to see them") + "</i>") + "</p>";
            }
            for (std::size_t i = start; i < cut; ++i)
                draw_entry(i);
            this->stableHtml = std::exchange(html, QString());
            this->log->setHtml(this->stableHtml);
            this->tailAt = document->characterCount() - 1;
        }
        if (frame.typed != NONE && frame.typed >= start && frame.typed < s.entries.size()) draw_entry(frame.typed);
        // the text streamed (typed), then the live thinking and the state of the turn (like Claude Code)
        if (frame.typed == NONE && frame.partialBytes > 0) html += "<p>" + span_(st.text, "⏺ " + esc_(s.partial.substr(0, frame.partialBytes))) + "</p>";
        this->typedHtml = html;
        this->liveSince = 0;
        for (auto it = s.entries.rbegin(); this->working && it != s.entries.rend() && this->liveSince == 0; ++it)
            if (it->kind == cluster::EntryKind::User) this->liveSince = it->time;
        this->drawTail(html + this->liveBlock(s, st, manager, compact, expanded));
        int target = bottom ? bar->maximum() : value;
        if (rebuilt) {
            if (topEntry >= 0) // entries put back in front or dropped from it since: its index moved with them
                topEntry += static_cast<long>(this->olderSeen) - static_cast<long>(s.older);
            this->olderSeen = s.older;
            if (topEntry >= 0) {
                const QString wanted = "xc-e" + QString::number(topEntry);
                for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
                    bool found = false;
                    for (QTextBlock::iterator it = block.begin(); !it.atEnd() && !found; ++it)
                        found = it.fragment().charFormat().anchorNames().contains(wanted);
                    if (found) {
                        target = static_cast<int>(document->documentLayout()->blockBoundingRect(block).top()) + inside;
                        break;
                    }
                }
            }
            // the pictures no longer drawn dropped (a display out of the entries drawn, another session)
            for (auto it = this->pictures.begin(); it != this->pictures.end();) {
                const QString named = "\"" + it->first + "\"";
                it = this->stableHtml.contains(named) || this->pinHtml.contains(named) ? std::next(it) : this->pictures.erase(it);
            }
        }
        bar->setValue(target);
        // new output below the view while scrolled up: a cue under it (the view stays where it is)
        if (bottom) this->newCue->setVisible(false);
        else if (bar->maximum() > maximum) this->newCue->setVisible(true);
    }
    {
        // its top reached, or too short to fill its view (its older entries not in memory): more entries drawn, or more read again from the
        // log of the core (every interface sees them), never a view almost empty until it is scrolled
        QScrollBar* bar = this->log->verticalScrollBar();
        if ((bar->maximum() > 0 && bar->value() <= bar->minimum()) || (bar->maximum() == 0 && this->log->isVisible())) {
            if (start > 0) {
                this->shownEntries += 400;
                this->stale = true;
            } else if (s.older > 0 && cluster::now_ms() - this->olderAsked >= 3000) {
                this->olderAsked = cluster::now_ms();
                this->shownEntries += 400;
                this->stale = true;
                cluster::guarded([m = &manager, id = s.spec.id]() {
                    try {
                        (void)m->loadOlder(id, 400);
                    } catch (const std::exception&) {} // the core gone: asked again at the top
                }).detach();
            }
        }
    }
}

void cluster::gui_ui::SessionView::beat(const cluster::Snapshot& s, const cluster::Style& st, cluster::Manager& manager, const bool compact, const bool expanded)
{
    // a turn going on: its live block alone drawn again (spinner, times, tools), its session read without its entries
    if (s.state != cluster::State::Working) return; // its end: the next full drawing
    QScrollBar* bar = this->log->verticalScrollBar();
    const bool bottom = bar->value() >= bar->maximum() - 4;
    const int value = bar->value();
    const int maximum = bar->maximum();
    this->drawTail(this->typedHtml + this->liveBlock(s, st, manager, compact, expanded));
    bar->setValue(bottom ? bar->maximum() : value);
    if (!bottom && bar->maximum() > maximum) this->newCue->setVisible(true);
}

QString cluster::gui_ui::SessionView::liveBlock(const cluster::Snapshot& s, const cluster::Style& st, cluster::Manager& manager, const bool compact, const bool expanded)
{
    const cluster::Config& config = manager.config();
    const std::int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    QString liveHtml;
    if (!s.thinking.empty() && !compact) liveHtml += "<div>" + span_(st.muted, "<i>∴ " + (expanded ? "<pre style=\"margin:0;white-space:pre-wrap\">" + esc_(s.thinking) + "</pre>" : esc_(cluster::one_line(s.thinking.substr(s.thinking.size() > 400 ? s.thinking.size() - 400 : 0), 160))) + "</i>") + "</div>";
    if (s.state == cluster::State::Working) {
        static const std::vector<std::string> spinner = {"·", "✢", "✳", "✶", "✻", "✽", "✻", "✶", "✳", "✢"};
        // its step and how long, the tools running, the tokens as they come (Ctrl+O: every step)
        const cluster::Json turn = cluster::turn_state(s);
        const std::string tokens = turn.value("tokens", std::string());
        liveHtml += "<p>" + span_(st.accent, esc_(spinner[static_cast<std::size_t>(ms / 120) % spinner.size()] + " " + turn.value("verb", std::string()) + "… "
            + cluster::took(turn.value("step_ms", 0LL)) + "  (turn " + cluster::took(turn.value("turn_ms", this->liveSince > 0 ? (cluster::now() - this->liveSince) * 1000 : 0LL))
            + (tokens.empty() ? "" : " · ↓ " + tokens) + " · " + config.keys.at("interrupt") + " to interrupt" + (expanded ? "" : " · Ctrl+O details") + ")"));
        if (!turn.value("detail", std::string()).empty()) liveHtml += "<br>" + span_(st.muted, esc_("  ⎿ " + turn.value("detail", std::string())));
        for (const cluster::Json& tool: turn["tools"])
            liveHtml += "<br>" + span_(st.muted, esc_("  ⎿ " + tool.value("name", std::string()) + "  " + cluster::one_line(tool.value("summary", std::string()), 110)
                + "  " + cluster::took(tool.value("ms", 0LL))));
        if (expanded) {
            for (const cluster::Json& round: turn["rounds"]) { // a line per request to the model, what it did, its pictures (a link opens one)
                liveHtml += "<br>" + span_(round.value("current", false) ? st.accent : st.muted, esc_("  │ " + round.value("text", std::string())));
                if (const std::string about = round.value("about", std::string()); !about.empty()) liveHtml += "<br>" + span_(st.text, esc_("  │    ✻ " + about)); // what it does
                if (const std::string did = round.value("did", std::string()); !did.empty()) liveHtml += "<br>" + span_(st.muted, esc_("  │    ↳ " + did));
                for (const cluster::Json& picture: cluster::json_field(round, "pictures", cluster::Json::array()))
                    liveHtml += "<br>" + span_(st.muted, "  │    ") + "<a href=\"cluster-picture:" + QString::fromUtf8(QUrl::toPercentEncoding(q_(picture.get<std::string>())))
                        + "\">" + esc_("📷 " + cluster::short_path(picture.get<std::string>())) + "</a>";
            }
            if (turn.value("hidden_thinking", false)) liveHtml += "<br>" + span_(st.muted, "<i>the text of its thinking is not sent by the model: its tokens only</i>");
        }
        liveHtml += "</p>";
    }
    if (liveHtml.isEmpty()) return liveHtml;
    return liveHtml.left(liveHtml.indexOf('>') + 1) + "<a name=\"xc-live\"></a>" + liveHtml.mid(liveHtml.indexOf('>') + 1);
}

void cluster::gui_ui::SessionView::drawTail(const QString& html)
{
    // what is after the entries that stay replaced: they are never laid out again
    QTextDocument* document = this->log->document();
    QTextCursor cursor(document);
    cursor.setPosition(std::min(this->tailAt, document->characterCount() - 1));
    const QTextBlockFormat last = cursor.blockFormat(); // the last block of the entries: kept as it was
    cursor.beginEditBlock();
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    cursor.setBlockFormat(this->tailAt > 0 ? last : QTextBlockFormat()); // never the margin that pinned the live block before
    if (!html.isEmpty()) {
        QTextBlockFormat format;
        format.setTopMargin(html.startsWith("<p") ? 12 : 0);
        if (this->tailAt > 0) cursor.insertBlock(format, QTextCharFormat());
        cursor.insertHtml(html);
    }
    cursor.endEditBlock();
    this->pinLive();
}

void cluster::gui_ui::SessionView::pinLive(void)
{
    // a transcript shorter than its view: the live block pinned at its bottom (just above the prompt), never floating under the last entry
    QTextDocument* document = this->log->document();
    for (QTextBlock block = document->findBlock(this->tailAt); block.isValid(); block = block.next()) {
        bool found = false;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd() && !found; ++it)
            found = it.fragment().charFormat().anchorNames().contains("xc-live");
        if (!found) continue;
        const qreal room = this->log->viewport()->height() - 2;
        QTextCursor cursor(block);
        QTextBlockFormat format = block.blockFormat();
        for (int pass = 0; pass < 3; ++pass) { // its margin collapsed with the one above: measured again
            const qreal gap = room - document->size().height();
            if (gap < 1) break;
            format.setTopMargin(format.topMargin() + gap);
            cursor.setBlockFormat(format);
        }
        break;
    }
}
