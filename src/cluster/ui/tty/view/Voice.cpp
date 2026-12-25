/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Voice.cpp

File Description:
##  Terminal front-end: the voice bar, the web devices
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"

const std::pair<std::string, std::string>& cluster::tty_ui::TtyUi::voiceWords_(void)
{
    // the words file and the config: read again every 5 s (edited: shown soon)
    if (cluster::now_ms() - this->_voiceWordsAt < 5000) return this->_voiceWords;
    this->_voiceWordsAt = cluster::now_ms();
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    cluster::VoiceWords words = cluster::voice_words(cluster::voice_words_path(conf.words));
    words.send.insert(words.send.end(), conf.sendWords.begin(), conf.sendWords.end());
    words.cancel.insert(words.cancel.end(), conf.cancelWords.begin(), conf.cancelWords.end());
    this->_voiceWords = {words.send.empty() ? "" : words.send.front(), words.cancel.empty() ? "" : words.cancel.front()};
    return this->_voiceWords;
}

int cluster::tty_ui::TtyUi::voiceLines_(void) const
{
    // the bar (listening, the live text, the reading), then the buttons of the sentences waiting
    const cluster::Voice& voice = *this->_app.voice;
    const std::vector<cluster::Pending> pending = voice.pending();
    if (!voice.listening() && pending.empty() && !voice.speaking()) return 0;
    return std::any_of(pending.begin(), pending.end(), [](const cluster::Pending& p) {return !p.target.empty();}) ? 2 : 1;
}

ftxui::Element cluster::tty_ui::TtyUi::voice_(void)
{
    const cluster::Voice& voice = *this->_app.voice;
    if (this->voiceLines_() == 0) return ftxui::emptyElement();
    const cluster::VoiceConf& conf = this->_manager.config().voice;
    std::string label = voice.listening() ? " ◉ listening " : " ○ voice ";
    const std::vector<std::string> wake = cluster::split(conf.wakeWord, ',');
    if (voice.listening() && conf.mode == "wake")
        label = voice.armed() ? " ◉ armed: say the command " : " ○ waiting for \"" + (wake.empty() ? std::string("?") : wake.front()) + "\" ";
    if (voice.listening() && !voice.ready()) label = " … loading the speech model (~10 s) ";
    ftxui::Elements row = {ftxui::text(label) | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(voice.armed() || (voice.listening() && conf.mode != "wake") ? this->_theme.ok : this->_theme.muted)};
    if (const std::string silent = voice.silent(); !silent.empty()) // muted or at volume 0: said as long as it stays
        row.push_back(ftxui::text(" ⚠ " + silent + " ") | ftxui::bold | ftxui::color(this->_theme.error));
    std::string last;       // the last sentence waiting (to correct)
    int waiting = 0;
    for (const cluster::Pending& p: voice.pending()) {
        const std::int64_t left = p.deadline == 0 ? -1 : std::max<std::int64_t>(0, (p.deadline - std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count() + 999) / 1000);
        if (p.target.empty()) { // live: what is being said, its end
            row.push_back(ftxui::text(" 🎙 " + cluster::tail_utf8(p.text, 110)) | ftxui::italic | ftxui::color(this->_theme.muted));
            continue;
        }
        ++waiting;
        last = p.text;
        const std::optional<cluster::Snapshot> snap = cluster::light_session(this->_manager, p.target);
        const std::string target = p.target == GLOBAL_ID ? std::string("global") : snap && !snap->spec.name.empty() ? snap->spec.name : p.target;
        const std::string when = p.paused ? " (paused while you speak)" : left >= 0 ? " (sent in " + std::to_string(left) + "s)" : " (F5 to end)";
        row.push_back(ftxui::text(" → " + target + ": ") | ftxui::color(this->_theme.accent));
        row.push_back(ftxui::text("\"" + cluster::one_line(p.text, 90) + "\"") | ftxui::bold | ftxui::color(this->_theme.text));
        row.push_back(ftxui::text(when) | ftxui::color(p.paused ? this->_theme.warn : this->_theme.muted));
    }
    if (voice.speaking()) row.push_back(ftxui::text("  speaking (" + this->_manager.config().keys.at("mute") + " mute)") | ftxui::color(this->_theme.muted));
    ftxui::Element bar = ftxui::hbox(std::move(row)) | ftxui::bgcolor(this->_theme.surface);
    if (waiting == 0) return bar;
    // its validation: clicked, or by the keys (Escape: the last one, Ctrl+C: all of them)
    ftxui::Elements buttons = {ftxui::text(" ")};
    buttons.push_back(this->tap_(ftxui::text(" ✓ Send now ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.ok), 0, [this]() {
        this->run_({"voice_confirm", "", "", "", false}, "");
        this->status_("voice prompt sent");
    }));
    buttons.push_back(ftxui::text("  "));
    buttons.push_back(this->tap_(ftxui::text(" ✗ Drop ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.error), 0, [this]() {
        this->_app.voice->cancelLast();
        this->status_("voice prompt dropped");
    }));
    buttons.push_back(ftxui::text("  "));
    buttons.push_back(this->tap_(ftxui::text(" ✎ Correct ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent), 0, [this, last]() {
        this->_pending = {"voice_edit", "Voice: correct the transcription", "text (Enter: sent after the countdown)", last, false};
        this->_popup = cluster::action_popup(this->_manager, this->_pending);
        this->_prompt = last;
        this->_password = false;
        this->_promptReturn = Mode::Normal;
        this->_mode = Mode::Prompt;
    }));
    const std::pair<std::string, std::string>& said = this->voiceWords_();
    buttons.push_back(ftxui::text("   Enter (empty prompt) send · Escape drop" + std::string(waiting > 1 ? " the last (Ctrl+C: all)" : "")
        + (said.first.empty() || said.second.empty() ? std::string() : " · or say \"" + said.first + "\" / \"" + said.second + "\"")) | ftxui::color(this->_theme.muted));
    return ftxui::vbox({bar, ftxui::hbox(std::move(buttons)) | ftxui::bgcolor(this->_theme.surface)});
}

std::vector<std::pair<std::string, cluster::WebDevice>> cluster::tty_ui::TtyUi::webRows_(void) const
{
    // the devices waiting and connected ("d:<id>"), the trusted ones ("t:<id>"), the banned ones ("b:<id>")
    std::vector<std::pair<std::string, cluster::WebDevice>> rows;
    const std::optional<cluster::WebStatus> status = cluster::web_status(this->_manager);
    if (!status) return rows;
    for (const cluster::WebDevice& d: status->devices)
        rows.emplace_back("d:" + d.id, d);
    for (const cluster::WebDevice& d: status->trusted)
        rows.emplace_back("t:" + d.id, d);
    for (const cluster::WebDevice& d: status->banned)
        rows.emplace_back("b:" + d.id, d);
    return rows;
}

void cluster::tty_ui::TtyUi::webDo_(const std::string& what)
{
    // kick (the ticked ones, else the one under the cursor), all, untrust, ban / unban, a waiting one answered
    const std::vector<std::pair<std::string, cluster::WebDevice>> rows = this->webRows_();
    std::vector<std::string> devices;
    std::vector<std::string> trusted;
    std::vector<std::string> banned;
    const std::function<void(const std::string&, const std::string&)> put = [&](const std::string& key, const std::string& id) {
        (key.starts_with("t:") ? trusted : key.starts_with("b:") ? banned : devices).push_back(id);
    };
    for (const auto &[key, d]: rows)
        if (this->_webPicked.contains(key)) put(key, d.id);
    if (devices.empty() && trusted.empty() && banned.empty() && this->_webCursor < static_cast<int>(rows.size()))
        put(rows[static_cast<std::size_t>(this->_webCursor)].first, rows[static_cast<std::size_t>(this->_webCursor)].second.id);
    try {
        if (what == "kick_all") {
            cluster::web_act(this->_manager, "kick");
            this->status_("web: every device disconnected, a new code");
        } else if (what == "kick" && !devices.empty()) {
            cluster::web_act(this->_manager, "kick", devices);
            this->status_("web: " + std::to_string(devices.size()) + " disconnected");
        } else if (what == "untrust") {
            std::vector<std::string> ids = trusted;
            if (ids.empty()) ids = devices; // a connected trusted device: its trust
            cluster::web_act(this->_manager, "untrust", ids);
            this->status_("web: trusted no more");
        } else if (what == "ban") {
            std::vector<std::string> ids = devices;
            ids.insert(ids.end(), trusted.begin(), trusted.end());
            if (!ids.empty()) cluster::web_act(this->_manager, "ban", ids);
            this->status_("web: " + std::to_string(ids.size()) + " banned (refused from now: [n] unbans)");
        } else if (what == "unban" && !banned.empty()) {
            cluster::web_act(this->_manager, "unban", banned);
            this->status_("web: " + std::to_string(banned.size()) + " unbanned");
        } else if (what == "allow" || what == "trust" || what == "deny") {
            for (const auto &[key, d]: rows)
                if (d.state == "waiting" && (std::find(devices.begin(), devices.end(), d.id) != devices.end())) cluster::web_act(this->_manager, "approve", {}, d.id, what);
        }
        this->_webPicked.clear();
    } catch (const utils::exception::IException& e) {
        this->status_(e.info(), true);
    }
    this->_webPicked.clear();
}
