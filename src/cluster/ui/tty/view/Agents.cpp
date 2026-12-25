/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Agents.cpp

File Description:
##  Terminal front-end: the agents of a session
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

std::string cluster::tty_ui::TtyUi::agent_time_(const cluster::SubAgent& a)
{
    // its time: from its start to its end (running: to now)
    if (a.started <= 0) return "-";
    const std::int64_t s = std::max<std::int64_t>(0, ((a.ended > 0 ? a.ended : cluster::now_ms()) - a.started) / 1000);
    if (s < 60) return std::to_string(s) + " s";
    if (s < 3600) return std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
    return std::to_string(s / 3600) + " h " + std::to_string(s % 3600 / 60) + " min";
}

std::vector<cluster::SubAgent> cluster::tty_ui::TtyUi::agentsOf_(void) const
{
    // the agents of the listed session, the newest first
    const std::optional<cluster::Snapshot> snap = cluster::light_session(this->_manager, this->_agentsSession);
    if (!snap) return {};
    return std::vector<cluster::SubAgent>(snap->agents.rbegin(), snap->agents.rend());
}

const cluster::Json& cluster::tty_ui::TtyUi::jobsNow_(void)
{
    if (const std::int64_t now = cluster::now_ms(); now - this->_jobsAt >= 1000) { // asked at each drawing
        this->_jobsNow = this->_manager.jobsState();
        this->_jobsAt = now;
    }
    return this->_jobsNow;
}

cluster::Json cluster::tty_ui::TtyUi::backgroundOf_(const cluster::Snapshot& s) // xstyle: ignore CPP-SINGLE-STATEMENT (uses what only this file has)
{
    return cluster::background_collect(s, this->jobsNow_(), this->_manager.schedules(), cluster::now_ms(), cluster::background_tail);
}

void cluster::tty_ui::TtyUi::stopBackground_(const cluster::Json& item)
{
    const std::string how = item.value("stop", std::string());
    const std::string id = item.value("id", std::string());
    try {
        if (how == "job") {
            this->status_(this->_manager.jobsCommand("job_kill", {{"id", id}, {"reason", "stopped by the user"}}).value("message", std::string("stopping the job")));
            this->_jobsAt = 0;
        } else if (how == "schedule") {
            this->_manager.cancelSchedule(id);
            this->status_("wake-up cancelled");
        } else {
            this->_manager.stopAgent(this->_agentsSession, id);
            this->status_("stopping it (its session goes on)");
        }
    } catch (const utils::exception::IException& e) {
        this->status_(std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info()), true);
    }
}

void cluster::tty_ui::TtyUi::openAgents_(void)
{
    const std::optional<cluster::Snapshot> snap = this->_manager.snapshot(this->_active == TASKS_ID ? GLOBAL_ID : this->_active);
    this->_jobsAt = 0;
    cluster::Json data = snap ? this->backgroundOf_(*snap) : cluster::Json::object();
    if (cluster::json_field(data, "sections", cluster::Json::array()).empty()) {
        this->status_("nothing in the background of this session yet (agents, shells, monitors, wake-ups, heavy jobs: listed here, F7)");
        return;
    }
    this->_agentsSession = snap->spec.id;
    this->_agentShown.clear();
    this->_agentStopAsk.clear();
    this->_agentScroll = 0;
    this->_background.setData(std::move(data));
    this->_background.open();
    this->_background.onSay = [this](const std::string& text) {this->status_(text);};
    this->_background.onStop = [this](const cluster::Json& item) {this->stopBackground_(item);};
    this->_background.onOpen = [this](const cluster::Json& item) {
        if (item.value("kind", std::string()) == "job") {
            this->openJob_(item.value("id", std::string()));
            return;
        }
        this->_agentShown = item.value("id", std::string()); // its page: what it was asked, what it says, its output
        this->_agentScroll = 0;
    };
    this->_mode = Mode::Agents;
}

ftxui::Element cluster::tty_ui::TtyUi::agentsView_(void)
{
    const std::vector<cluster::SubAgent> agents = this->agentsOf_();
    const std::optional<cluster::Snapshot> snap = cluster::light_session(this->_manager, this->_agentsSession);
    const std::string owner = !snap ? this->_agentsSession : snap->spec.global ? std::string("the global session") : snap->spec.name;
    const std::string effort = snap ? cluster::effort_label(snap->spec.effort, this->_manager.config().effort, snap->spec.backend, snap->modelUsed) : std::string();
    const ftxui::Dimensions screen = ftxui::Terminal::Size();
    if (this->_agentShown.empty()) {
        if (!snap) return ftxui::text(" this session is not kept any more (Esc)") | ftxui::color(this->_theme.muted);
        const cluster::Json data = this->backgroundOf_(*snap);
        for (const cluster::Json& section: cluster::json_field(data, "sections", cluster::Json::array()))
            if (section["counts"].value("running", 0) > 0) this->_spinning = true; // the times go on
        this->_background.setData(data);
        const int width = (this->_agentBig ? std::max(60, screen.dimx - 6) : std::min(112, std::max(60, screen.dimx - 6))) - 4;
        const int height = this->_agentBig ? std::max(10, screen.dimy - 6) : std::min(26, std::max(10, screen.dimy - 6));
        const Theme& t = this->_theme;
        return this->_background.render(width, height, {t.bg, t.surface, t.text, t.muted, t.accent, t.ok, t.warn, t.error, t.busy});
    }
    const int room = this->_agentBig ? std::max(8, screen.dimy - 10) : 18;
    if (std::any_of(agents.begin(), agents.end(), [](const cluster::SubAgent& a) {return a.status == "running";})) this->_spinning = true; // its time goes on
    const std::function<ftxui::Color(const cluster::SubAgent&)> tint = [this](const cluster::SubAgent& a) {
        return a.stopping || a.status == "stopped" ? this->_theme.warn : a.status == "failed" ? this->_theme.error : a.status == "running" ? this->_theme.ok : this->_theme.muted;
    };
    const std::function<std::string(const cluster::SubAgent&)> word = [](const cluster::SubAgent& a) {
        return a.stopping ? std::string("stopping…") : a.status == "running" ? std::string("● running") : a.status == "done" ? std::string("✓ done")
            : a.status == "failed" ? std::string("✗ failed") : std::string("■ stopped");
    };
    const std::function<std::string(const cluster::SubAgent&)> meta = [&effort](const cluster::SubAgent& a) {
        std::string line = a.kind == "shell" ? "$ shell in the background · ⏱ " + TtyUi::agent_time_(a) : (a.type.empty() ? std::string("agent") : a.type) + (a.background ? " · background · " : " · foreground · ")
            + (a.model.empty() ? std::string() : a.model + " · ") + (a.effort.empty() ? effort + " (its session)" : "think " + a.effort) + " · ⏱ " + agent_time_(a);
        if (a.tokens > 0) line += " · " + cluster::human_tokens(a.tokens) + " tokens";
        if (!a.label.empty()) line += a.label == "dangerous" ? " · ⚠ dangerous" : " · safe"; // an update stops a young safe one, waits for the rest
        if (a.toolUses > 0) line += " · " + std::to_string(a.toolUses) + (a.toolUses > 1 ? " tools" : " tool");
        if (!a.lastTool.empty()) line += " · last " + a.lastTool;
        return line;
    };
    ftxui::Elements rows;
    // its activity: its words, its tools and their results, the newest at the bottom (↑↓ scroll)
    const auto found = std::find_if(agents.begin(), agents.end(), [this](const cluster::SubAgent& a) {return a.taskId == this->_agentShown || a.toolUseId == this->_agentShown;});
    if (found == agents.end()) {
        rows.push_back(ftxui::text(" this agent is not kept any more (Esc: the list)") | ftxui::color(this->_theme.muted));
    } else {
        const cluster::SubAgent& a = *found;
        // every text whole and wrapped (the command, the tools, their results); only a very long one folded, f shows it all
        const std::function<ftxui::Element(const std::string&, const std::string&, ftxui::Color, bool)> block =
            [this](const std::string& lead, const std::string& text, const ftxui::Color color, const bool dim) {
            std::string shown = cluster::clean_utf8(text);
            std::vector<std::string> parts = cluster::split(shown, '\n');
            std::string more;
            if (!this->_agentFull && (parts.size() > 8 || shown.size() > 900)) {
                if (parts.size() > 8) parts.resize(8);
                shown.clear();
                for (const std::string& part: parts)
                    shown += (shown.empty() ? "" : "\n") + part;
                if (shown.size() > 900) shown = cluster::head_utf8(shown, 900);
                more = "   … " + std::to_string(text.size() - shown.size()) + " more characters (f: everything)";
            }
            ftxui::Elements lines;
            for (const std::string& line: cluster::split(shown, '\n'))
                lines.push_back(ftxui::paragraph(line.empty() ? " " : line) | ftxui::color(color) | (dim ? ftxui::dim : ftxui::nothing));
            if (!more.empty()) lines.push_back(ftxui::text(more) | ftxui::color(this->_theme.muted));
            return ftxui::hbox({ftxui::text(lead) | ftxui::color(this->_theme.accent), ftxui::vbox(std::move(lines)) | ftxui::flex});
        };
        rows.push_back(ftxui::hbox({block(" ", a.description.empty() ? a.type : a.description, this->_theme.accent, false) | ftxui::bold | ftxui::flex,
            ftxui::text(" " + word(a) + " ") | ftxui::color(tint(a))}));
        rows.push_back(ftxui::text(" " + meta(a)) | ftxui::color(this->_theme.muted));
        rows.push_back(ftxui::separatorLight() | ftxui::color(this->_theme.border));
        ftxui::Elements lines;
        if (!a.prompt.empty()) lines.push_back(block(a.kind == "shell" ? " $ " : " asked › ", a.prompt, this->_theme.muted, false));
        if (!a.script.empty())
            lines.push_back(this->tap_(ftxui::text(" script: " + cluster::short_path(a.script) + "  (e: open it)") | ftxui::color(this->_theme.accent), 1,
                [this, path = a.script]() {this->editFile_(path);}));
        if (!a.outputFile.empty())
            lines.push_back(this->tap_(ftxui::text(" log: " + cluster::short_path(a.outputFile) + "  (o: open it)") | ftxui::color(this->_theme.accent), 1,
                [this, path = a.outputFile]() {this->editFile_(path);}));
        for (const cluster::Entry& e: a.entries) {
            if (e.kind == cluster::EntryKind::User && !a.prompt.empty()) continue;
            if (e.kind == cluster::EntryKind::Tool) lines.push_back(block(" ▸ " + e.tool + " ", e.text, this->_theme.muted, false));
            else if (e.kind == cluster::EntryKind::ToolResult) lines.push_back(block("   ", e.text, this->_theme.muted, true));
            else if (e.kind == cluster::EntryKind::Error) lines.push_back(block("   ", e.text, this->_theme.error, false));
            else lines.push_back(block(" ", e.text, this->_theme.text, false));
        }
        if (!a.outputFile.empty()) { // a shell: its output, each line whole (wrapped); its start dropped beyond 6000 characters, a megabyte with f (read at each frame)
            constexpr std::size_t WHOLE = 1 << 20;
            std::string out = cluster::read_end(a.outputFile, this->_agentFull ? WHOLE : 6001);
            if (!this->_agentFull && out.size() > 6000) out = "… (f: its whole output)\n" + out.substr(out.size() - 6000);
            else if (out.size() == WHOLE) out = "… (its last megabyte)\n" + out;
            for (const std::string& line: cluster::split(cluster::clean_utf8(out), '\n'))
                lines.push_back(ftxui::hbox({ftxui::text(" "), ftxui::paragraph(line.empty() ? " " : line) | ftxui::color(this->_theme.text)}));
        }
        if (!a.summary.empty()) lines.push_back(block(" ⤷ ", a.summary, this->_theme.accent, false));
        if (lines.empty()) lines.push_back(ftxui::text(" nothing said or done yet") | ftxui::color(this->_theme.muted));
        this->_agentScroll = std::clamp(this->_agentScroll, 0, std::max(0, static_cast<int>(lines.size()) - 1));
        const int end = static_cast<int>(lines.size()) - this->_agentScroll;
        const int begin = std::max(0, end - room);
        if (begin > 0) rows.push_back(ftxui::text(" … " + std::to_string(begin) + " before (↑)") | ftxui::color(this->_theme.muted) | ftxui::dim);
        for (int i = begin; i < end; ++i)
            rows.push_back(lines[static_cast<std::size_t>(i)]);
    }
    if (!this->_agentStopAsk.empty())
        rows.push_back(ftxui::text(" Stop this agent? its session goes on   [y] stop · [n] no ") | ftxui::bold | ftxui::color(this->_theme.warn));
    rows.push_back(ftxui::separatorLight() | ftxui::color(this->_theme.border));
    rows.push_back(ftxui::text(" ↑↓ / PgUp PgDn: scroll · f: " + std::string(this->_agentFull ? "fold the long blocks" : "everything, nothing folded") + " · s: stop it · e / o: its script / log · b: "
            + std::string(this->_agentBig ? "small window" : "whole screen") + " · Esc: the list") | ftxui::color(this->_theme.muted) | ftxui::dim);
    return ftxui::vbox(std::move(rows));
}

bool cluster::tty_ui::TtyUi::agentsKey_(const ftxui::Event& event)
{
    const std::vector<cluster::SubAgent> agents = this->agentsOf_();
    if (this->_agentShown.empty()) { // the list: its view, b its size, e / o the files of a shell
        const bool file = event == ftxui::Event::Character('e') || event == ftxui::Event::Character('o');
        if (event == ftxui::Event::Character('b') || event == ftxui::Event::Character('B')) {
            this->_agentBig = !this->_agentBig;
        } else if (file && !this->_background.asking()) {
            const auto found = std::find_if(agents.begin(), agents.end(), [this](const cluster::SubAgent& a) {
                return this->_background.chosen() == "a:" + (a.taskId.empty() ? a.toolUseId : a.taskId);
            });
            const std::string path = found == agents.end() ? std::string() : event == ftxui::Event::Character('e') ? found->script : found->outputFile;
            if (path.empty()) this->status_(event == ftxui::Event::Character('e') ? "no script known for it" : "no log known for it");
            else this->editFile_(path);
        } else if (this->_background.key(event) == cluster::BackgroundView::Result::Close) {
            this->_mode = Mode::Normal;
        }
        return true;
    }
    if (!this->_agentStopAsk.empty()) { // y: stopped (stop_task), the session goes on
        if (event == ftxui::Event::Character('y') || event == ftxui::Event::Character('Y')) {
            try {
                this->_manager.stopAgent(this->_agentsSession, this->_agentStopAsk);
                this->status_("stopping the agent (its session goes on)");
            } catch (const utils::exception::IException& e) {
                this->status_(std::string(e.info()).empty() ? std::string(e.what()) : std::string(e.info()), true);
            }
            this->_agentStopAsk.clear();
        } else if (event == ftxui::Event::Character('n') || event == ftxui::Event::Character('N') || event == ftxui::Event::Escape) {
            this->_agentStopAsk.clear();
        }
        return true;
    }
    const std::function<const cluster::SubAgent*(void)> chosen = [&]() -> const cluster::SubAgent* {
        const auto found = std::find_if(agents.begin(), agents.end(), [this](const cluster::SubAgent& a) {return a.taskId == this->_agentShown || a.toolUseId == this->_agentShown;});
        return found == agents.end() ? nullptr : &*found;
    };
    if (event == ftxui::Event::Escape) {
        this->_agentShown.clear();
    } else if (event == ftxui::Event::Character('b') || event == ftxui::Event::Character('B')) {
        this->_agentBig = !this->_agentBig;
    } else if (event == ftxui::Event::Character('f') || event == ftxui::Event::Character('F')) {
        this->_agentFull = !this->_agentFull; // its activity: everything (nothing folded) or the long blocks folded
    } else if (event == ftxui::Event::Character('e') || event == ftxui::Event::Character('o')) { // a shell: its script / its log in the editor
        const cluster::SubAgent* a = chosen();
        const std::string path = a == nullptr ? std::string() : event == ftxui::Event::Character('e') ? a->script : a->outputFile;
        if (path.empty()) this->status_(event == ftxui::Event::Character('e') ? "no script known for it" : "no log known for it");
        else this->editFile_(path);
    } else if (event == ftxui::Event::Character('s') || event == ftxui::Event::Character('S') || event == ftxui::Event::Delete) {
        const cluster::SubAgent* a = chosen();
        if (a == nullptr || a->status != "running") this->status_("this agent already ended");
        else if (a->taskId.empty()) this->status_("claude did not tell its task yet: stop the turn of the session instead (" + this->_manager.config().keys.at("interrupt") + ")", true);
        else this->_agentStopAsk = a->taskId;
    } else {
        if (event == ftxui::Event::ArrowUp) ++this->_agentScroll;
        else if (event == ftxui::Event::ArrowDown) this->_agentScroll = std::max(0, this->_agentScroll - 1);
        else if (event == ftxui::Event::PageUp) this->_agentScroll += 10;
        else if (event == ftxui::Event::PageDown) this->_agentScroll = std::max(0, this->_agentScroll - 10);
        else if (event == ftxui::Event::End) this->_agentScroll = 0;
    }
    return true;
}
