/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Modal.cpp

File Description:
##  Terminal front-end: the popups over the screen
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

ftxui::Element cluster::tty_ui::TtyUi::modal_(void)
{
    const std::function<ftxui::Element(ftxui::Element, const int)> box = [&](ftxui::Element content, const int width) {
        const int fits = std::max(20, std::min(width, this->_screen.dimx() - 2)); // never wider than the screen: its right side never cut
        return this->block_(content | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, fits) | ftxui::borderRounded | ftxui::color(this->_theme.accent)
            | ftxui::bgcolor(this->_theme.surface) | ftxui::clear_under, 1) | ftxui::center;
    };
    // a key of the dialog clicked: the same as typed
    const std::function<ftxui::Element(ftxui::Element, const ftxui::Event&)> press = [&](ftxui::Element element, const ftxui::Event& key) {
        return this->tap_(std::move(element), 1, [this, key]() {(void)this->event_(key);});
    };
    // the buttons of a choice: the one chosen filled in its colour (←/→ / Tab move it, Enter does it), each its key or a click too
    this->_rowId.clear();
    this->_rowKeys.clear();
    const std::function<ftxui::Element(const std::string&, const std::vector<Button>&)> buttons = [&](const std::string& id, const std::vector<Button>& items) {
        this->_rowId = id;
        const int at = this->_rowAt[id] % static_cast<int>(items.size());
        ftxui::Elements row;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const Button& b = items[static_cast<std::size_t>(i)];
            this->_rowKeys.push_back(b.key);
            if (i > 0) row.push_back(ftxui::text("  "));
            row.push_back(press(i == at ? ftxui::text(" " + b.label + " ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(b.color)
                : ftxui::text(" " + b.label + " ") | ftxui::color(b.color), b.key));
        }
        return ftxui::hbox(std::move(row));
    };
    if (this->upgradeShown_()) {
        const cluster::UpgradeOffer offer = this->_manager.upgradeOffer();
        // a choice: under the cursor, filled in its colour with arrows around; the others a quiet button with their key (a click = the key)
        const std::function<ftxui::Element(int, const std::string&, const std::string&, const ftxui::Color&, const ftxui::Event&)> choice = [&](const int index, const std::string& label, const std::string& letter, const ftxui::Color& color, const ftxui::Event& key) {
            const bool focused = this->_upgradeFocus == index;
            return press(focused ? ftxui::text("❯" + label + "[" + letter + "] ❮") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(color)
                : ftxui::text(" " + label + "[" + letter + "]  ") | ftxui::color(color) | ftxui::bgcolor(this->_theme.surface), key);
        };
        // what it brings: the size of the step, its notes (fix / feat, the newest first)
        ftxui::Elements notes;
        for (std::size_t i = 0; i < offer.notes.size() && i < 8; ++i) {
            const std::string& note = offer.notes[i];
            const std::size_t space = note.find(' ');
            const std::string kind = note.substr(0, space);
            notes.push_back(ftxui::hbox({ftxui::text(" " + std::string(kind == "fix" ? "fix " : kind == "feat" ? "new " : kind.substr(0, 4) + std::string(4 - std::min<std::size_t>(4, kind.size()), ' ')))
                | ftxui::bold | ftxui::color(kind == "fix" ? this->_theme.warn : this->_theme.ok), ftxui::text(" " + cluster::one_line(space == std::string::npos ? note : note.substr(space + 1), 84))
                | ftxui::color(this->_theme.text)}));
        }
        if (offer.notes.size() > 8) notes.push_back(ftxui::text("  … " + std::to_string(offer.notes.size() - 8) + " more") | ftxui::color(this->_theme.muted));
        if (notes.empty()) notes.push_back(ftxui::text(" (no notes in that binary)") | ftxui::color(this->_theme.muted) | ftxui::dim);
        return box(ftxui::vbox({ftxui::text(offer.started ? " A newer " + cluster::display_name() + " came while the update waits" : " A newer " + cluster::display_name() + " is installed") | ftxui::bold
                | ftxui::color(this->_theme.text), ftxui::text(""),
            ftxui::hbox({ftxui::text(std::string(" ") + CLUSTER_VERSION + "  →  " + offer.version) | ftxui::bold | ftxui::color(this->_theme.accent),
                ftxui::text(offer.jump.empty() ? std::string() : "   " + offer.jump + (offer.jump == "patch" ? " (fixes and small additions)" : offer.jump == "minor" ? " (new features)" : " (big changes)"))
                | ftxui::color(this->_theme.muted),
                ftxui::text(offer.started ? "   the update waiting went to " + offer.target : std::string()) | ftxui::color(this->_theme.warn)}),
            ftxui::text(""), ftxui::vbox(std::move(notes)), ftxui::text(""),
            ftxui::paragraph(" Update: the agents go on (turns, background shells, Monitors, sub-agents), the core and every terminal / window "
                "switch to the new version by themselves - nothing to start again by hand.") | ftxui::color(this->_theme.text),
            ftxui::text(""),
            ftxui::hbox({choice(0, " Update ", "u", this->_theme.accent, ftxui::Event::Character('u')), ftxui::text("  "),
                choice(1, " Ignore this version ", "i", this->_theme.text, ftxui::Event::Character('i')), ftxui::text("  "),
                choice(2, " Quit " + cluster::display_name() + " ", "q", this->_theme.error, ftxui::Event::Character('q'))}),
            ftxui::paragraph(" ←/→ / Tab: choose · Enter: do it · Esc: later (the palette or a new start ask again)") | ftxui::color(this->_theme.muted) | ftxui::dim}), 92);
    }
    if (const cluster::Link link = this->_manager.link(); link.lost && link.upgrading) {
        // the core being updated: this terminal follows it (the new binary run in place of this one)
        this->_spinning = true;
        static const std::array<const char*, 10> turn = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
        return box(ftxui::vbox({ftxui::text(std::string(" ") + turn[static_cast<std::size_t>(cluster::now_ms() / 100 % 10)] + " Updating " + cluster::display_name() + "…")
            | ftxui::bold | ftxui::color(this->_theme.accent), ftxui::text(""),
            ftxui::paragraph(" the core runs the new version; this terminal switches to it as soon as it is up") | ftxui::color(this->_theme.text)}), 84);
    }
    if (const cluster::Link link = this->_manager.link(); link.lost) {
        // the core lost: over everything, until it is back (Retry now / Quit)
        this->_spinning = true;
        static const std::array<const char*, 10> spin = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
        const std::int64_t now = cluster::now_ms();
        const std::int64_t next = std::max<std::int64_t>(0, link.next - now);
        return box(ftxui::vbox({ftxui::hbox({ftxui::text(std::string(" ") + spin[static_cast<std::size_t>(now / 100 % 10)] + " Reconnecting to " + cluster::display_name() + "…")
                | ftxui::bold | ftxui::color(this->_theme.warn)}), ftxui::text(""),
            ftxui::text(" its core is not reached since " + cluster::took((now - link.since))) | ftxui::color(this->_theme.text),
            ftxui::paragraph(" try " + std::to_string(link.tries) + " · the next one in " + std::to_string((next + 999) / 1000) + " s (the core started again "
                "when it is gone: the sessions resumed)") | ftxui::color(this->_theme.muted),
            ftxui::text(""),
            ftxui::hbox({press(this->_lostChoice == 0 ? ftxui::text(" [r]  Retry now ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent)
                    : ftxui::text(" [r]  Retry now ") | ftxui::color(this->_theme.accent), ftxui::Event::Character('r')), ftxui::text("   "),
                press(this->_lostChoice == 1 ? ftxui::text(" [q]  Quit ") | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.error)
                    : ftxui::text(" [q]  Quit ") | ftxui::color(this->_theme.error), ftxui::Event::Character('q'))}),
            ftxui::text(" ←/→ / Tab: choose · Enter: do it") | ftxui::color(this->_theme.muted) | ftxui::dim}), 84);
    }
    if (this->_mode == Mode::Palette) {
        ftxui::Elements items;
        const int start = std::max(0, this->_selected - 12);
        bool cut = false; // the selected title wider than the palette: ← / → told
        for (int i = start; i < static_cast<int>(this->_actions.size()) && i < start + 24; ++i) {
            const std::string& title = this->_actions[static_cast<std::size_t>(i)].title;
            std::string shown = title;
            if (i == this->_selected && this->_paletteShift > 0) shown = "…" + title.substr(byte_at_(title, this->_paletteShift + 1));
            if (i == this->_selected) cut = width_(title) > PALETTE_TEXT;
            ftxui::Element item = ftxui::text(" " + cut_(shown, PALETTE_TEXT) + " ");
            items.push_back(this->tap_(i == this->_selected ? item | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent)
                : item | ftxui::color(this->_theme.text), 1, [this, i]() {
                    this->_selected = i;
                    this->choose_();
                }));
        }
        if (items.empty()) items.push_back(ftxui::text(" nothing matches") | ftxui::color(this->_theme.muted));
        if (cut) items.push_back(ftxui::text(" ← / → the rest of the selected line") | ftxui::color(this->_theme.muted) | ftxui::dim);
        return box(ftxui::vbox({ftxui::hbox({ftxui::text(" > ") | ftxui::color(this->_theme.accent), this->fieldView_(this->_filter, 72)}),
            ftxui::separatorLight(), ftxui::vbox(std::move(items))}), 80);
    }
    if (this->_mode == Mode::Job) return box(this->jobView_(), std::min(116, std::max(60, ftxui::Terminal::Size().dimx - 6)));
    if (this->_mode == Mode::Simple) return box(this->simpleWindow_(), std::min(this->_simpleWin == "stats" ? 76 : 110, std::max(60, ftxui::Terminal::Size().dimx - 6)));
    if (this->_mode == Mode::Agents) {
        const ftxui::Dimensions screen = ftxui::Terminal::Size();
        return box(this->agentsView_(), this->_agentBig ? std::max(60, screen.dimx - 6) : std::min(112, std::max(60, screen.dimx - 6)));
    }
    if (this->_mode == Mode::Helper) {
        const ftxui::Dimensions screen = ftxui::Terminal::Size();
        const int width = std::min(120, std::max(40, screen.dimx - 4));
        return box(this->helperView_(width - 2, screen.dimy), width);
    }
    if (this->_mode == Mode::Improve) {
        const ftxui::Dimensions screen = ftxui::Terminal::Size();
        const int width = std::min(120, std::max(40, screen.dimx - 4));
        return box(this->improveView_(width - 2, screen.dimy), width);
    }
    if (this->_mode == Mode::Rewind || this->_mode == Mode::Stash) {
        const cluster::PopupColors colors{this->_theme.text, this->_theme.muted, this->_theme.accent, this->_theme.bg, this->_theme.warn, this->_theme.error};
        const bool rewind = this->_mode == Mode::Rewind;
        const cluster::PopupPress popupPress = [this, rewind](ftxui::Element element, const ftxui::Event& pressed, const int row) {
            return this->tap_(std::move(element), 1, [this, rewind, pressed, row]() {
                if (row >= 0 && rewind) this->_rewind.select(row);
                else if (row >= 0) this->_stash.select(row);
                (void)this->event_(pressed);
            });
        };
        return box(rewind ? this->_rewind.render(colors, popupPress) : this->_stash.render(colors, popupPress), 110);
    }
    if (this->_mode == Mode::History) {
        ftxui::Elements items;
        const int start = std::max(0, this->_selected - 12);
        for (int i = start; i < static_cast<int>(this->_historyItems.size()) && i < start + 24; ++i) {
            ftxui::Element item = ftxui::text(" " + cluster::one_line(this->_historyItems[static_cast<std::size_t>(i)], 110) + " ");
            items.push_back(this->tap_(i == this->_selected ? item | ftxui::bold | ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent)
                : item | ftxui::color(this->_theme.text), 1, [this, i]() {
                    this->_selected = i;
                    (void)this->event_(ftxui::Event::Return);
                }));
        }
        if (items.empty()) items.push_back(ftxui::text(this->_historyAll ? " no prompt yet" : " no prompt in this session yet (Tab: every session)") | ftxui::color(this->_theme.muted));
        const std::string scope = this->_historyAll ? " history (every session) > " : " history (" + this->_active + ") > ";
        return box(ftxui::vbox({ftxui::hbox({ftxui::text(scope) | ftxui::color(this->_theme.accent), this->fieldView_(this->_filter, std::max(10, 112 - static_cast<int>(width_(scope))))}),
            ftxui::separatorLight(), ftxui::vbox(std::move(items)), ftxui::text(std::string(" Enter: put in the prompt · Tab: ")
            + (this->_historyAll ? "this session only" : "every session") + " · Esc: close") | ftxui::dim}), 120);
    }
    if (this->_mode == Mode::Prompt) {
        // the words of the action: what it is, what happens, what the field asks (never a confirmation to type unless said), then the keys apart
        const cluster::ActionPopup& popup = this->_popup;
        const ftxui::Color tone = popup.danger ? this->_theme.warn : this->_theme.accent;
        ftxui::Elements lines = {ftxui::text(" " + popup.title) | ftxui::bold | ftxui::color(tone)};
        if (!popup.effect.empty()) lines.push_back(ftxui::paragraph(" " + popup.effect) | ftxui::color(this->_theme.text));
        if (popup.field) {
            lines.push_back(ftxui::text(""));
            lines.push_back(ftxui::text(" " + popup.label) | ftxui::color(this->_theme.muted));
            // a password: stars, no cursor moves, no clipboard (typed and erased at the end only)
            ftxui::Element input = this->_password ? ftxui::hbox({ftxui::text(std::string(static_cast<std::size_t>(width_(this->_prompt)), '*')), ftxui::text("▏") | ftxui::blink})
                : this->_prompt.empty() && !popup.placeholder.empty() ? ftxui::hbox({ftxui::text("▏") | ftxui::blink, ftxui::text(popup.placeholder) | ftxui::color(this->_theme.muted) | ftxui::dim})
                : this->fieldView_(this->_prompt, 72);
            lines.push_back(ftxui::hbox({ftxui::text(" > ") | ftxui::color(tone), input}));
            if (!popup.error.empty()) lines.push_back(ftxui::paragraph("   " + popup.error) | ftxui::color(this->_theme.error));
            if (!popup.receiver.empty()) lines.push_back(ftxui::text("   " + popup.receiver) | ftxui::color(this->_theme.muted) | ftxui::dim);
        }
        lines.push_back(ftxui::separatorLight());
        lines.push_back(ftxui::hbox({press(ftxui::text(" Enter: " + popup.enter) | ftxui::color(tone), ftxui::Event::Return), ftxui::text(" · "),
            press(ftxui::text("Escape: " + popup.escape), ftxui::Event::Escape)}));
        return box(ftxui::vbox(std::move(lines)), 80);
    }
    if (this->_mode == Mode::Plugins) {
        if (now_ms_() - this->_plugRead > 1000) this->plugLoad_();
        this->_spinning = true; // the core works (clone, install): its result shown as it comes
        const ftxui::Dimensions size = ftxui::Terminal::Size();
        const int width = std::max(80, size.dimx - 6);
        const int height = std::max(16, size.dimy - 6);
        const cluster::Json sources = this->plugSources_();
        const cluster::Json opened = this->plugOpened_();
        const cluster::Json items = opened.is_null() ? cluster::Json::array() : cluster::json_field(opened, "items", cluster::Json::array());
        const std::size_t count = opened.is_null() ? sources.size() : items.size();
        if (count > 0) this->_plugSel = std::min(this->_plugSel, count - 1);
        const std::int64_t now = cluster::now();
        const std::function<std::string(const std::int64_t)> ago = [now](const std::int64_t when) {
            return when <= 0 ? std::string("never") : now - when < 60 ? std::string("just now") : cluster::human_age(when) + " ago";
        };
        const std::function<std::string(const cluster::Json&)> counts = [](const cluster::Json& s) {
            return std::to_string(s.value("offered", 0)) + " offered · " + std::to_string(s.value("installed", 0)) + " installed · " + std::to_string(s.value("enabled", 0)) + " on";
        };
        ftxui::Elements list;
        const int listHeight = (height - 4) / (opened.is_null() ? 2 : 1);
        const int first = std::max(0, static_cast<int>(this->_plugSel) - listHeight / 2);
        for (int k = first; k < static_cast<int>(count) && k < first + listHeight; ++k) {
            const bool on = static_cast<std::size_t>(k) == this->_plugSel;
            ftxui::Element element;
            if (opened.is_null()) { // a source: its name, its state, its counts and last sync
                const cluster::Json& s = sources[static_cast<std::size_t>(k)];
                const std::string kind = s.value("kind", std::string("git"));
                const std::string icon = kind == "zip" ? "▤ " : kind == "folder" ? "▣ " : "⎇ ";
                const bool paused = s.value("paused", false);
                const bool broken = !s.value("error", std::string()).empty();
                element = ftxui::vbox({ftxui::hbox({ftxui::text(icon + s.value("slug", std::string())) | ftxui::bold
                        | ftxui::color(broken ? this->_theme.warn : paused ? this->_theme.muted : this->_theme.accent),
                        ftxui::text(s.value("pending", false) ? "  being listed…" : paused ? "  off" : "") | ftxui::color(this->_theme.muted)}),
                    ftxui::text("   " + counts(s) + " · " + (kind == "folder" ? std::string("in place") : ago(s.value("synced", std::int64_t{0}))))
                        | ftxui::color(this->_theme.muted)});
            } else { // an item: its tick, its state, its name and kind
                const cluster::Json& i = items[static_cast<std::size_t>(k)];
                const bool installed = i.value("installed", false);
                const bool enabled = i.value("enabled", true);
                const std::string mark = !installed ? "○" : enabled ? "●" : "◐";
                const bool ticked = this->_plugMarked.contains(i.value("id", std::string()));
                element = ftxui::hbox({ftxui::text(ticked ? " [x] " : " [ ] ") | ftxui::color(ticked ? this->_theme.accent : this->_theme.border),
                    ftxui::text(mark + " ") | ftxui::color(!installed ? this->_theme.muted : enabled ? this->_theme.ok : this->_theme.warn),
                    ftxui::text(i.value("name", std::string())) | ftxui::color(this->_theme.text), ftxui::text(" " + i.value("kind", std::string())) | ftxui::color(this->_theme.muted)});
            }
            list.push_back(this->tap_(on && !this->_plugTree ? element | ftxui::bgcolor(this->_theme.border) : element, 1, [this, k]() {
                if (this->_plugSel == static_cast<std::size_t>(k)) (void)this->event_(this->_plugSource.empty() ? ftxui::Event::Return : ftxui::Event::Character(' '));
                else this->_plugSel = static_cast<std::size_t>(k); // clicked: chosen; again: opened (a source) / ticked (an item)
                this->_plugTree = false;
                this->_plugFile.clear();
            }));
        }
        if (count == 0) list.push_back(ftxui::paragraph(opened.is_null() ? " no source yet: a to add one (a repository link, a folder, a .zip; drop a file here)"
            : " nothing offered by this source") | ftxui::color(this->_theme.muted));
        ftxui::Elements info;
        ftxui::Element right = ftxui::text("");
        const cluster::Json source = !opened.is_null() ? opened : count > 0 ? sources[this->_plugSel] : cluster::Json(nullptr);
        if (!source.is_null()) { // the source: where, what, when, its settings
            const std::string kind = source.value("kind", std::string("git"));
            const int hours = this->_plug.value("sync_hours", 24);
            info.push_back(ftxui::text(" " + source.value("url", std::string())) | ftxui::bold | ftxui::color(this->_theme.text));
            info.push_back(ftxui::text(" " + kind + (source.value("marketplace", std::string()).empty() ? std::string(" · skills") : " · marketplace " + source.value("marketplace", std::string()))
                + " · " + std::to_string(source.value("skills", 0)) + " skill(s), " + std::to_string(source.value("plugins", 0)) + " plugin(s)") | ftxui::color(this->_theme.muted));
            info.push_back(ftxui::text(" " + counts(source)) | ftxui::color(this->_theme.text));
            info.push_back(ftxui::text(kind == "folder" ? std::string(" a folder read in place: nothing to sync") : " last sync " + ago(source.value("synced", std::int64_t{0}))
                + (source.value("auto", true) ? hours > 0 ? " · auto every " + std::to_string(hours) + " h" : " · auto at each start" : " · auto sync off (u: by hand)"))
                | ftxui::color(this->_theme.muted));
            if (!source.value("commit", std::string()).empty() || source.value("commit_time", std::int64_t{0}) > 0)
                info.push_back(ftxui::text(" " + (kind == "git" ? "last commit " + source.value("commit", std::string()) : kind == "zip" ? std::string("the .zip")
                    : std::string("its newest SKILL.md")) + (source.value("commit_time", std::int64_t{0}) > 0 ? " · " + ago(source.value("commit_time", std::int64_t{0}))
                    : std::string())) | ftxui::color(this->_theme.muted));
            info.push_back(ftxui::text(source.value("paused", false) ? " turned off: everything of it off, kept installed (p: on)" : " on (p: turn it all off)")
                | ftxui::color(source.value("paused", false) ? this->_theme.warn : this->_theme.ok));
            if (!source.value("error", std::string()).empty()) info.push_back(ftxui::paragraph(" " + source.value("error", std::string())) | ftxui::color(this->_theme.warn));
            info.push_back(ftxui::text(" " + cluster::short_path(source.value("dir", std::string()))) | ftxui::color(this->_theme.border));
        }
        if (!opened.is_null() && count > 0) { // an item of it: its information, the tree of its files, the file previewed
            const cluster::Json& item = items[this->_plugSel];
            const std::filesystem::path root = item.value("path", source.value("dir", std::string()));
            ftxui::Elements about;
            about.push_back(ftxui::hbox({ftxui::text(" " + item.value("name", std::string())) | ftxui::bold | ftxui::color(this->_theme.text), ftxui::text("  " + item.value("kind", std::string())
                + " · " + (!item.value("installed", false) ? "not installed" : item.value("enabled", true) ? "installed, on" : "installed, off")) | ftxui::color(this->_theme.muted)}));
            about.push_back(ftxui::paragraph(" " + (item.value("description", std::string()).empty() ? std::string("no description") : item.value("description", std::string())))
                | ftxui::color(this->_theme.text));
            ftxui::Elements tree;
            const std::vector<std::tuple<int, std::filesystem::path, bool>> nodes = this->plugNodes_(root);
            const int treeHeight = height - 14;
            if (!nodes.empty()) this->_plugNode = std::min(this->_plugNode, nodes.size() - 1);
            const int top = std::max(0, static_cast<int>(this->_plugNode) - treeHeight / 2);
            for (int k = top; k < static_cast<int>(nodes.size()) && k < top + treeHeight; ++k) {
                const auto &[depth, path, dir] = nodes[static_cast<std::size_t>(k)];
                const bool open = this->_plugOpen.contains(path.string());
                const std::string name = std::string(static_cast<std::size_t>(depth) * 2, ' ') + (dir ? (open ? "▾ " : "▸ ") : "  ") + path.filename().string();
                ftxui::Element node = ftxui::text(" " + name) | ftxui::color(dir ? this->_theme.accent : path.string() == this->_plugFile ? this->_theme.ok : this->_theme.text);
                const bool here = this->_plugTree && static_cast<std::size_t>(k) == this->_plugNode;
                tree.push_back(this->tap_(here ? node | ftxui::bgcolor(this->_theme.border) : node, 1, [this, k, path, dir]() {
                    this->_plugTree = true;
                    this->_plugNode = static_cast<std::size_t>(k);
                    if (dir) {
                        if (this->_plugOpen.contains(path.string())) this->_plugOpen.erase(path.string());
                        else this->_plugOpen.insert(path.string());
                    } else {
                        this->_plugFile = path.string();
                        this->_plugScroll = 0;
                    }
                }));
            }
            const int previewWidth = width - 44 - 34 - 4;
            ftxui::Elements preview = this->_plugFile.empty() ? ftxui::Elements{ftxui::text(" Enter / f: its files, a file: previewed here") | ftxui::color(this->_theme.muted)}
                : this->plugPreview_(this->_plugFile, treeHeight, previewWidth);
            if (!this->_plugFile.empty()) preview.insert(preview.begin(), ftxui::text(" " + std::filesystem::path(this->_plugFile).filename().string() + "  (PageUp / PageDown)")
                | ftxui::bold | ftxui::color(this->_theme.accent));
            right = ftxui::vbox({ftxui::vbox(std::move(about)), ftxui::separatorLight() | ftxui::color(this->_theme.border),
                ftxui::hbox({ftxui::vbox(std::move(tree)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 34) | ftxui::frame, ftxui::separatorLight() | ftxui::color(this->_theme.border),
                    ftxui::vbox(std::move(preview)) | ftxui::flex}) | ftxui::flex}) | ftxui::flex;
        }
        ftxui::Elements bottom;
        if (this->_plugAdd) {
            bottom.push_back(ftxui::hbox({ftxui::text(" source › ") | ftxui::color(this->_theme.accent) | ftxui::bold,
                this->lineView_(this->_plugInput, std::max(20, width - 60), 1)}));
            std::string hints;
            for (const std::string& h: this->_plugHints)
                hints += h + "  ";
            bottom.push_back(ftxui::text(hints.empty() ? " a repository (owner/repo, https / git URL), a folder, a .zip · Tab: complete the path · Enter: add · Esc"
                : " " + hints) | ftxui::color(this->_theme.muted));
        } else if (opened.is_null()) {
            bottom.push_back(ftxui::paragraph(" ↑↓ · Enter / →: what it offers · u sync · U sync all · s auto sync on / off · p turn the source off / on · i install all of it · "
                "r remove all of it · a add a source (or drop a file / folder) · d drop the source · Esc close") | ftxui::color(this->_theme.muted) | ftxui::dim);
        } else {
            bottom.push_back(ftxui::paragraph(" Space tick · A all / none · i install · r remove · e on / off (the ticked ones, else the one chosen) · Enter / f its files · "
                "u sync · s auto sync · p source off / on · ← / Esc the sources") | ftxui::color(this->_theme.muted) | ftxui::dim);
        }
        bottom.push_back(ftxui::paragraph(" ● on  ◐ off  ○ not installed · applied by the core, for the sessions started after it" + std::string(this->_plug.value("busy", false)
            ? " · the core is working on them…" : "")) | ftxui::color(this->_theme.muted) | ftxui::dim);
        const std::string title = opened.is_null() ? " Plugins and skills · " + std::to_string(sources.size()) + " source(s)"
            : " ‹ " + opened.value("slug", std::string()) + " · " + counts(opened) + (this->_plugMarked.empty() ? std::string() : " · " + std::to_string(this->_plugMarked.size()) + " ticked");
        return box(ftxui::vbox({this->tap_(ftxui::text(title) | ftxui::bold | ftxui::color(this->_theme.text), 1, [this]() {
                if (!this->_plugSource.empty()) (void)this->plugEvent_(ftxui::Event::Escape); // the title of a source: back to the sources
            }), ftxui::separatorLight() | ftxui::color(this->_theme.border),
            ftxui::hbox({ftxui::vbox(std::move(list)) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, 44), ftxui::separatorLight() | ftxui::color(this->_theme.border),
                opened.is_null() ? ftxui::vbox(std::move(info)) | ftxui::flex : ftxui::vbox({ftxui::vbox(std::move(info)), ftxui::separatorLight() | ftxui::color(this->_theme.border), right}) | ftxui::flex})
                | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, height - 4),
            ftxui::separatorLight() | ftxui::color(this->_theme.border), ftxui::vbox(std::move(bottom))}), width);
    }
    if (this->_mode == Mode::Form) {
        // a slot per field (wide), the one focused framed; its choices / yes-no clicked; Submit / Cancel
        const int width = std::clamp(ftxui::Terminal::Size().dimx - 8, 50, 110);
        const int slot = width - 6;
        ftxui::Elements rows = {ftxui::text(" " + this->_formTitle) | ftxui::bold | ftxui::color(this->_theme.text), ftxui::text("")};
        for (std::size_t i = 0; i < this->_form.size(); ++i) {
            const FormField& f = this->_form[i];
            if (this->formHidden_(i)) { // a field that does not apply here (the parent of an annex / a global): "none", greyed
                rows.push_back(ftxui::text(" " + f.label) | ftxui::color(this->_theme.muted));
                rows.push_back(ftxui::text("    none (this kind has no " + cluster::lower(f.label) + ")") | ftxui::color(this->_theme.muted) | ftxui::dim);
                continue;
            }
            const bool on = i == this->_formFocus;
            const ftxui::Color edge = on ? this->_theme.accent : this->_theme.border;
            const std::string hint = f.type == "choice" ? (on ? " · ←→ to choose" : "") : f.type == "bool" ? (on ? " · Space to switch" : "") : "";
            rows.push_back(this->tap_(ftxui::hbox({ftxui::text(" " + f.label) | (on ? ftxui::bold | ftxui::color(this->_theme.accent) : ftxui::color(this->_theme.text)),
                ftxui::text(hint) | ftxui::color(this->_theme.muted)}), 1, [this, i]() {this->_formFocus = i;}));
            ftxui::Element body;
            if (f.type == "choice") {
                ftxui::Elements chips = {ftxui::text(on ? " ◀ " : "   ") | ftxui::color(this->_theme.muted)};
                for (const std::string& option: f.options) {
                    if (f.off.contains(option)) { // not available here: greyed, not clickable
                        chips.push_back(ftxui::text(" " + option + " ") | ftxui::color(this->_theme.muted) | ftxui::dim | ftxui::strikethrough);
                        continue;
                    }
                    chips.push_back(this->tap_(ftxui::text(" " + option + " ") | (option == f.value ? ftxui::color(this->_theme.bg) | ftxui::bgcolor(on ? this->_theme.accent
                        : this->_theme.muted) : ftxui::color(this->_theme.text)), 1, [this, i, option]() {
                            this->_formFocus = i;
                            this->_form[i].value = option;
                        }));
                }
                chips.push_back(ftxui::text(on ? " ▶" : "") | ftxui::color(this->_theme.muted));
                const auto about = f.about.find(f.value);
                ftxui::Elements lines = {ftxui::hbox(std::move(chips))};
                if (about != f.about.end()) lines.push_back(ftxui::text("    " + about->second) | ftxui::color(this->_theme.muted));
                std::map<std::string, std::string> why; // the reason -> the options it greys
                for (const std::string& option: f.options)
                    if (const auto told = f.about.find(option); f.off.contains(option) && told != f.about.end())
                        why[told->second] += (why[told->second].empty() ? "" : ", ") + option;
                for (const auto &[reason, options]: why) // never a struck option without saying why
                    lines.push_back(ftxui::paragraph("    " + options + ": " + reason) | ftxui::color(this->_theme.muted) | ftxui::dim);
                body = ftxui::vbox(std::move(lines));
            } else if (f.type == "bool") {
                const bool yes = f.value == "yes";
                body = ftxui::hbox({ftxui::text(" "), this->tap_(ftxui::text(yes ? " ☑ yes " : " ☐ no ") | (on ? ftxui::bold | ftxui::color(this->_theme.accent)
                    : ftxui::color(this->_theme.text)), 1, [this, i]() {
                        this->_formFocus = i;
                        this->_form[i].value = this->_form[i].value == "yes" ? "no" : "yes";
                    })});
            } else {
                const std::string shown = cluster::one_line(f.value, static_cast<std::size_t>(slot - 3));
                const std::string hint = f.value.empty() && !on ? (f.type == "date" ? "YYYY-MM-DD" : f.type == "number" ? "a number" : "") : "";
                ftxui::Element content = on ? this->fieldView_(f.value, slot - 3)
                    : ftxui::hbox({ftxui::text(hint.empty() ? shown : hint) | ftxui::color(hint.empty() ? this->_theme.text : this->_theme.muted), ftxui::filler()});
                body = this->tap_(content | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, slot) | ftxui::bgcolor(this->_theme.bg), 1, [this, i]() {this->_formFocus = i;});
            }
            rows.push_back(ftxui::hbox({ftxui::text(" "), (f.type == "text" || f.type == "number" || f.type == "date" ? body | ftxui::borderRounded : body)
                // the field focused is edited like the prompt (cursor, selection, words, undo, mouse), a long value scrolls sideways
                | ftxui::color(edge)}));
        }
        const std::size_t count = this->_form.size();
        rows.push_back(ftxui::text(""));
        rows.push_back(ftxui::hbox({ftxui::text(" "),
            this->tap_(ftxui::text(" Submit ") | ftxui::bold | (this->_formFocus == count ? ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.ok)
                : ftxui::color(this->_theme.ok)), 1, [this]() {this->formSubmit_();}), ftxui::text("   "),
            this->tap_(ftxui::text(" Cancel ") | (this->_formFocus == count + 1 ? ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.error)
                : ftxui::color(this->_theme.error)), 1, [this]() {this->_mode = Mode::Normal;})}));
        rows.push_back(ftxui::paragraph(" ↑↓ / Tab: field · ←→: choice · Space: yes / no · Enter: next, Submit · Ctrl+S: submit · Esc: cancel") | ftxui::color(this->_theme.muted)
            | ftxui::dim);
        return box(ftxui::vbox(std::move(rows)), width);
    }
    if (this->_mode == Mode::Message) {
        // its titles, tables (boxed, round corners), notes, bullets and keys styled; taller than the screen: scrolled (↑↓, PgUp / PgDn)
        const int width = std::clamp(this->_screen.dimx() - 8, 30, 112);
        ftxui::Elements rows;
        if (this->_messageError) {
            for (const std::string& line: wrap_(this->_message, static_cast<std::size_t>(width - 4)))
                rows.push_back(ftxui::text(line) | ftxui::color(this->_theme.error));
        } else if (!this->_messageTitle.empty()) {
            rows.push_back(ftxui::text(this->_messageTitle) | ftxui::bold | ftxui::color(this->_theme.accent));
            rows.push_back(ftxui::text(""));
            for (const std::string& line: wrap_(this->_message, static_cast<std::size_t>(width - 4)))
                rows.push_back(ftxui::text(line) | ftxui::color(this->_theme.text));
        }
        if (this->_message != this->_messageShown) {
            this->_messageShown = this->_message;
            this->_messageScroll = 0;
            this->_messageTableScroll = 0;
        }
        const int room = std::max(4, this->_screen.dimy() - 6);
        this->_messageTableRows = 0;
        if (!this->_messageError && this->_messageTitle.empty()) {
            // a table with a total taller than the room: its body scrolls (↑↓, the wheel), its header and its total stay in sight
            std::size_t body = 0;
            rows = this->infoLines_(this->_message, width - 4, 0, 0, &body);
            const int excess = static_cast<int>(rows.size()) - room;
            if (body > 3 && excess > 0) {
                const int shown = std::max(3, static_cast<int>(body) - excess);
                this->_messageTableScroll = std::clamp(this->_messageTableScroll, 0, static_cast<int>(body) - shown);
                this->_messageTableRows = static_cast<int>(body);
                this->_messageTableShown = shown;
                std::size_t again = 0;
                rows = this->infoLines_(this->_message, width - 4, static_cast<std::size_t>(shown), static_cast<std::size_t>(this->_messageTableScroll), &again);
            }
        }
        const int total = static_cast<int>(rows.size());
        this->_messageScroll = std::clamp(this->_messageScroll, 0, std::max(0, total - room));
        ftxui::Elements lines;
        for (int k = this->_messageScroll; k < total && k < this->_messageScroll + room; ++k)
            lines.push_back(ftxui::hbox({ftxui::text(" "), std::move(rows[static_cast<std::size_t>(k)]), ftxui::text(" ")}));
        const bool scrolled = total > room;
        lines.push_back(ftxui::text(""));
        const std::string other = !this->_message.starts_with("# Context") ? "" : this->_message.starts_with("# Context · every session") ? " · Tab: this session"
            : " · Tab: every session";
        this->_messageFits = !scrolled;
        const std::string tableScroll = this->_messageTableRows == 0 || scrolled ? std::string() : " · ↑↓ PgUp PgDn: the rows (" + std::to_string(this->_messageTableScroll + 1)
            + "-" + std::to_string(this->_messageTableScroll + this->_messageTableShown) + " / " + std::to_string(this->_messageTableRows) + ")";
        lines.push_back(ftxui::text(" Escape / Enter: close" + other + tableScroll + (scrolled ? " · ↑↓ PgUp PgDn: scroll (" + std::to_string(this->_messageScroll + 1) + "-"
            + std::to_string(std::min(total, this->_messageScroll + room)) + " / " + std::to_string(total) + ")" : std::string())) | ftxui::color(this->_theme.muted) | ftxui::dim);
        return this->block_(ftxui::vbox(std::move(lines)) | ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, width) | ftxui::size(ftxui::WIDTH, ftxui::GREATER_THAN, 40)
            | ftxui::borderRounded | ftxui::color(this->_theme.accent) | ftxui::bgcolor(this->_theme.surface) | ftxui::clear_under, 1) | ftxui::center; // as wide as its text
    }
    if (this->_mode == Mode::Machine) {
        const bool old = this->_machineStartup && this->_machineKind == 2;
        const bool forced = this->_machineStartup && this->_machineKind == 3; // --rescan
        const std::string title = old ? " The map of this computer is " + std::to_string(cluster::machine_days_old()) + " days old: sync it?"
            : forced && cluster::machine_days_old() >= 0 ? " Sync the map of this computer? (last " + cluster::machine_age() + ")" : " Map this computer?";
        const std::string no = !this->_machineStartup || forced ? "" : old ? " (proposed again in " + std::to_string(this->_manager.config().machineDays) + " days)"
            : " (not asked again: settings > Global session)";
        // a short or narrow terminal: its text scrolls (↑↓, the wheel), its buttons and keys always in sight
        const int width = std::max(20, std::min(90, this->_screen.dimx() - 2));
        const std::vector<std::string> scope = wrap_(cluster::machine_scope(), static_cast<std::size_t>(width - 4));
        const bool apart = static_cast<int>(width_("  [y] yes    [n] / Esc no" + no + " ")) > width - 2; // why "no" under the buttons
        const std::string quit = " [q] / Ctrl+C / " + this->_manager.config().keys.at("quit") + "  quit (asked again at the next start)";
        const int under = 7 + (static_cast<int>(width_(title)) > width - 2 ? 1 : 0) + (apart && !no.empty() ? 2 : 0) + (this->_machineStartup ? 2 : 0); // the rows around its text
        const int total = static_cast<int>(scope.size());
        const int room = std::clamp(this->_screen.dimy() - under, 1, std::max(1, total));
        this->_machineScroll = std::clamp(this->_machineScroll, 0, std::max(0, total - room));
        ftxui::Elements lines = {ftxui::paragraph(title) | ftxui::bold, ftxui::text("")};
        for (int k = this->_machineScroll; k < total && k < this->_machineScroll + room; ++k)
            lines.push_back(ftxui::text(" " + scope[static_cast<std::size_t>(k)]) | ftxui::color(this->_theme.text));
        lines.push_back(total > room ? ftxui::text(" ↑↓: read on (" + std::to_string(this->_machineScroll + room) + " / " + std::to_string(total) + ")")
            | ftxui::color(this->_theme.muted) : ftxui::text(""));
        lines.push_back(buttons("machine", {{"[y] yes", ftxui::Event::Character('y'), this->_theme.accent},
            {"[n] / Esc no" + (apart ? std::string() : no), ftxui::Event::Character('n'), this->_theme.muted}}));
        if (apart && !no.empty()) lines.push_back(ftxui::paragraph(no) | ftxui::color(this->_theme.muted));
        lines.push_back(ftxui::text(" ←/→ / Tab: choose · Enter: do it") | ftxui::color(this->_theme.muted) | ftxui::dim);
        if (this->_machineStartup) lines.push_back(ftxui::paragraph(quit) | ftxui::color(this->_theme.muted));
        return box(ftxui::vbox(std::move(lines)), 90);
    }
    if (this->_mode == Mode::Profile && this->_question < this->_questions.size()) {
        // one question about the user at a time, its suggestion ready (Enter keeps it)
        const cluster::ProfileQuestion& q = this->_questions[this->_question];
        ftxui::Elements lines = {ftxui::text(" About you (for the global session) - " + std::to_string(this->_question + 1) + "/" + std::to_string(this->_questions.size())) | ftxui::bold,
            ftxui::text(""), ftxui::text(" " + q.question) | ftxui::color(this->_theme.text),
            ftxui::hbox({ftxui::text(" › ") | ftxui::color(this->_theme.accent), this->fieldView_(this->_answer, 82)})};
        if (!q.choices.empty()) {
            ftxui::Elements choices = {ftxui::text(" ← → ") | ftxui::color(this->_theme.muted)};
            for (const std::string& choice: q.choices)
                choices.push_back(this->tap_(ftxui::text(" " + (choice.empty() ? std::string("(none)") : choice) + " ") | (choice == this->_answer
                    ? ftxui::color(this->_theme.bg) | ftxui::bgcolor(this->_theme.accent) : ftxui::color(this->_theme.text)), 1, [this, choice]() {
                        if (this->_answer == choice) (void)this->event_(ftxui::Event::Return); // clicked again: ok
                        else this->_answer = choice;
                    }));
            lines.push_back(ftxui::hbox(std::move(choices)));
        }
        lines.push_back(ftxui::text(""));
        lines.push_back(ftxui::hbox({press(ftxui::text(" Enter: ok"), ftxui::Event::Return), ftxui::text(" · "), press(ftxui::text("Esc: skip it"), ftxui::Event::Escape),
            ftxui::text(" · Ctrl+S: skip the rest (config.toml [user], F9 > User)")}) | ftxui::color(this->_theme.muted) | ftxui::dim);
        return box(ftxui::vbox(std::move(lines)), 90);
    }
    const std::optional<cluster::Ask> asked = this->askNow_();
    this->_askChatBox = ftxui::Box{};
    this->_askPreviewBox = ftxui::Box{};
    this->_askListBox = ftxui::Box{};
    this->_askReviewBox = ftxui::Box{};
    if (!asked || !asked->review) {
        this->_askReviewScroll = 0;
        this->_askReviewMore = 0;
    }
    if (this->_mode == Mode::Question && asked) {
        // like the questions of Claude Code: one at a time, its options, other (typed); the keys, the mouse and the voice
        const cluster::Ask& a = *asked;
        if (a.requestId != this->_linkAsk) {
            this->_linkAsk = a.requestId;
            const std::optional<cluster::Snapshot> asker = this->_manager.snapshot(a.session);
            this->_linkCwd = asker ? asker->spec.cwd : std::string("~");
        }
        const cluster::Json& q = a.questions[a.index];
        const cluster::Json options = cluster::json_field(q, "options", cluster::Json::array());
        const bool multi = q.value("multiSelect", false);
        const std::vector<cluster::AskCategory> categories = cluster::ask_categories(a.questions);
        const bool sorted = !categories.empty(); // sorted in categories: a menu of them, each question shown in its category
        const cluster::AskCategory* within = sorted ? &categories[cluster::ask_category(categories, a.index)] : nullptr;
        const std::size_t from = within ? within->from : 0;
        const std::size_t to = within ? within->to : a.questions.size();
        if (a.review) {
            // like Claude Code: every answer, then Submit / Cancel (back: the last question to edit); a category: its answers, Done back
            // to the menu; the review of all: by category
            const bool scoped = sorted && !a.whole;
            const std::size_t width = static_cast<std::size_t>(std::max(30, std::min(92, this->_screen.dimx() - 8)));
            ftxui::Elements lines = {ftxui::hbox({ftxui::text(" " + a.name + " asks") | ftxui::bold,
                ftxui::text(scoped ? "  · review · " + within->name : sorted ? "  · review your answers, by category" : "  · review your answers") | ftxui::color(this->_theme.accent),
                ftxui::text(a.session != this->_active ? "  (it waits for your answer)" : "") | ftxui::color(this->_theme.warn)}), ftxui::text("")};
            const std::size_t head = lines.size(); // the questions and their answers after it: scrolled when taller than their room
            const cluster::Json sent = cluster::answers_noted(a, a.answers); // with the notes of their options
            const std::size_t first = scoped ? from : 0, past = scoped ? to : a.questions.size(); // a category: its questions only
            for (std::size_t n = first; n < past; ++n) {
                for (const cluster::AskCategory& c: categories)
                    if (!scoped && c.from == n) {
                        const std::size_t given = cluster::ask_answered(a, c);
                        lines.push_back(ftxui::hbox({ftxui::text(" " + c.name) | ftxui::bold | ftxui::color(this->_theme.accent),
                            ftxui::text("  " + std::to_string(given) + "/" + std::to_string(c.to - c.from) + " answered") | ftxui::color(this->_theme.muted)}));
                    }
                const cluster::Json& each = a.questions[n];
                const std::string header = each.value("header", std::string());
                for (ftxui::Element& line: this->mdRows_((header.empty() ? "" : header + " · ") + each.value("question", std::string()), static_cast<int>(width) - 1,
                    ftxui::color(this->_theme.muted), " ", " "))
                    lines.push_back(std::move(line));
                const std::string answer = sent.value(each.value("question", std::string()), std::string());
                const std::vector<std::string> said = wrap_(answer.empty() ? std::string("(no answer)") : answer, width - 7);
                const bool adapted = a.adapted.contains(n); // carried over a rewrite of the session: to check
                for (std::size_t l = 0; l < said.size(); ++l)
                    lines.push_back(ftxui::text(std::string(l == 0 ? (adapted ? " ⚠ → " : "   → ") : "     ") + said[l] + (adapted && l + 1 == said.size() ? "  (adapted by the session: check it)" : "") + " ")
                        | ftxui::bold | ftxui::color(answer.empty() || adapted ? this->_theme.warn : this->_theme.ok));
                lines.push_back(ftxui::text(""));
            }
            { // taller than its room (a long answer, many questions): a part of it, the lines above and below told, Submit / Cancel always in sight
                ftxui::Elements body(std::make_move_iterator(lines.begin() + static_cast<std::ptrdiff_t>(head)), std::make_move_iterator(lines.end()));
                lines.resize(head);
                if (!body.empty()) body.pop_back(); // the blank line after the last answer
                const int total = static_cast<int>(body.size());
                const int room = std::clamp(this->_screen.dimy() * 3 / 5, 8, std::max(8, this->_screen.dimy() - 9));
                this->_askReviewRoom = room;
                if (total <= room) {
                    this->_askReviewScroll = 0;
                    this->_askReviewMore = 0;
                    lines.push_back(ftxui::vbox(std::move(body)) | ftxui::reflect(this->_askReviewBox));
                } else {
                    const int shown = room - 2; // a line for each mark
                    this->_askReviewScroll = std::clamp(this->_askReviewScroll, 0, total - shown);
                    this->_askReviewMore = total - shown - this->_askReviewScroll;
                    const int above = this->_askReviewScroll;
                    ftxui::Elements part = {ftxui::text(above > 0 ? " ▲ " + std::to_string(above) + " line(s) above (↑ or the wheel)" : "")
                        | ftxui::color(this->_theme.muted) | ftxui::dim};
                    for (int k = above; k < above + shown; ++k)
                        part.push_back(std::move(body[static_cast<std::size_t>(k)]));
                    part.push_back(ftxui::text(this->_askReviewMore > 0 ? " ▼ " + std::to_string(this->_askReviewMore) + " more line(s) (↓ or the wheel)" : "")
                        | ftxui::color(this->_theme.muted) | ftxui::dim);
                    lines.push_back(ftxui::vbox(std::move(part)) | ftxui::reflect(this->_askReviewBox));
                }
                lines.push_back(ftxui::text(""));
            }
            if (sorted) { // a category: Done (back to the menu); all of them: Submit; Esc: the menu
                lines.push_back(ftxui::text(scoped ? " Done with " + within->name + "?" : " Ready to submit your answers?") | ftxui::bold);
                lines.push_back(ftxui::text(""));
                lines.push_back(ftxui::hbox({this->tap_(ftxui::text(scoped ? " 1. Done (Enter) " : " 1. Submit (Enter) ") | ftxui::color(this->_theme.ok), 1,
                        [this]() {this->askNext_();}), ftxui::text("   "),
                    this->tap_(ftxui::text(" Esc: the menu ") | ftxui::color(this->_theme.accent), 1, [this]() {this->_manager.asking().toMenu();}), ftxui::text("   "),
                    this->tap_(ftxui::text(scoped ? " ← back to edit " : " ← back ") | ftxui::color(this->_theme.muted), 1, [this]() {this->_manager.asking().back();})}));
                return box(ftxui::vbox(std::move(lines)), 96);
            }
            lines.push_back(ftxui::text(" Ready to submit your answers?") | ftxui::bold);
            lines.push_back(ftxui::text(""));
            lines.push_back(ftxui::hbox({this->tap_(ftxui::text(" 1. Submit (Enter) ") | ftxui::color(this->_theme.ok), 1,
                    [this]() {this->askNext_();}), ftxui::text("   "),
                this->tap_(ftxui::text(" 2. Cancel (Esc) ") | ftxui::color(this->_theme.error), 1, [this]() {
                    this->_manager.asking().decline();
                    this->status_("question declined");
                    this->_mode = Mode::Normal;
                }), ftxui::text("   "),
                this->tap_(ftxui::text(" ← back to edit ") | ftxui::color(this->_theme.muted), 1, [this]() {this->_manager.asking().back();})}));
            return box(ftxui::vbox(std::move(lines)), 96);
        }
        ftxui::Elements lines;
        const bool anyPreview = !a.menu
            && std::any_of(options.begin(), options.end(), [](const cluster::Json& o) {return o.is_object() && !o.value("preview", std::string()).empty();});
        // its width from the screen it is drawn on (never wider: its right side never cut), every text of it wrapped on that width
        const int boxWidth = cluster::ask_box_width(this->_screen.dimx(), anyPreview);
        std::size_t inner = static_cast<std::size_t>(std::max(16, boxWidth - 4));
        const std::size_t full = inner; // a text across the whole popup (the options beside a preview: their own column)
        const std::function<ftxui::Element(const std::string&, const ftxui::Decorator&)> hint = [&](const std::string& said, const ftxui::Decorator& style) {
            ftxui::Elements rows; // a line of the popup wrapped on its width (never cut at its border)
            for (const std::string& row: wrap_(said, static_cast<std::size_t>(std::max(10, boxWidth - 3))))
                rows.push_back(ftxui::text(" " + row) | style);
            return ftxui::vbox(std::move(rows));
        };
        const std::function<int(const ftxui::Elements&)> height = [](const ftxui::Elements& rows) {
            int sum = 0; // the lines they take on the screen
            for (const ftxui::Element& row: rows) {
                row->ComputeRequirement();
                sum += std::max(1, row->requirement().min_y);
            }
            return sum;
        };
        // under the options: the session at the questions, the fill asked, the editor of the chat, the keys of the popup; built first and
        // measured: the options and the chat share what is left of the screen (nothing pushed out of it, nothing squeezed)
        ftxui::Elements after;
        const std::string cancelKey = this->_manager.config().keys.at("interrupt");
        const std::function<ftxui::Element(const std::string&)> stop = [this, &cancelKey](const std::string& what) { // the request under way, cancelled
            return this->tap_(ftxui::text("  ✕ cancel (" + cancelKey + ")") | ftxui::color(this->_theme.error), 1, [this, what]() {this->askCancel_(what);});
        };
        const std::size_t stopWidth = width_("  ✕ cancel (" + cancelKey + ")");
        if (a.telling || a.global) { // the session at the questions (rewriting them, or the global answering them): its turn live, like its own line
            static const std::vector<std::string> spinner = {"·", "✢", "✳", "✶", "✻", "✽", "✻", "✶", "✳", "✢"};
            const std::int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            const std::vector<std::string> work = cluster::ask_work(a);
            after.push_back(ftxui::text(""));
            for (std::size_t k = 0; k < work.size(); ++k) {
                const std::string head = k == 0 ? " ⟲ " : k == 1 ? " " + spinner[static_cast<std::size_t>(ms / 120) % spinner.size()] + " " : "   ";
                const ftxui::Color ink = k == 0 ? this->_theme.ok : k == 1 ? this->_theme.accent : this->_theme.muted;
                const std::size_t taken = k == 0 ? 6 + stopWidth : 6; // the first one: its cancel after it
                after.push_back(ftxui::hbox({ftxui::text(head) | ftxui::color(ink) | ftxui::bold,
                    ftxui::text(cluster::one_line(work[k], full > taken + 2 ? full - taken : 2)) | ftxui::color(ink) | (k == 0 ? ftxui::bold : ftxui::nothing),
                    k == 0 ? stop(a.telling ? "tell" : "global") : ftxui::emptyElement()}));
            }
            this->_spinning = true; // drawn again at the pace of the spinners: its time going on
        }
        if (!a.reading.empty()) { // a free text being read by a session: its line, to cancel it
            after.push_back(ftxui::hbox({ftxui::text(" ⟲ your text is being read") | ftxui::color(this->_theme.ok), stop("read")}));
        }
        if (!a.fillSaid.empty()) { // the chat would fill answers: allowed once for these questions (then without asking), or ignored
            const std::string allow = this->_manager.config().keys.at("allow");
            const std::string deny = this->_manager.config().keys.at("deny");
            after.push_back(hint("⚠ the chat would fill: " + a.fillSaid + " (never sent: you send it)", ftxui::color(this->_theme.warn)));
            ftxui::Elements choices = {this->tap_(ftxui::text(" " + allow + " allow (these questions: no more asking) ") | ftxui::bold | ftxui::color(this->_theme.okInk)
                | ftxui::bgcolor(this->_theme.ok), 1, [this]() {this->status_(this->_manager.asking().fill(true));}),
                this->tap_(ftxui::text(" " + deny + " ignore (asked again next time) ") | ftxui::color(this->_theme.muted), 1,
                    [this]() {this->status_(this->_manager.asking().fill(false));})};
            if (boxWidth >= 86) choices.insert(choices.begin() + 1, ftxui::text("  "));
            after.push_back(boxWidth >= 86 ? ftxui::hbox(std::move(choices)) : ftxui::vbox(std::move(choices))); // narrow: one under the other
        }
        if (this->_askChat && (this->_askEdit == "chat" || this->_askEdit == "tell")) {
            // the editor of the prompt: several lines (Alt+Enter / Shift+Enter), completion, blocks, pictures, colours; its list under it
            const bool tell = this->_askEdit == "tell";
            // its width from what is beside it (a long name of the session: never past the border, its hint never cut to a letter); too
            // narrow: the hint under it
            const std::string head = tell ? " to " + a.name + " › " : " chat › ";
            const std::string keys = " Enter send · Esc back ";
            const int beside = static_cast<int>(full) - static_cast<int>(width_(head)) - static_cast<int>(width_(keys));
            const ftxui::Element said = ftxui::text(head) | ftxui::color(tell ? this->_theme.ok : this->_theme.accent) | ftxui::bold;
            if (beside >= 24) {
                after.push_back(ftxui::hbox({said, this->prompt_(beside, true) | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, beside),
                    ftxui::text(keys) | ftxui::color(this->_theme.muted) | ftxui::dim}));
            } else {
                after.push_back(ftxui::hbox({said, this->prompt_(std::max(10, static_cast<int>(full) - static_cast<int>(width_(head))), true) | ftxui::flex}));
                after.push_back(ftxui::text(keys) | ftxui::color(this->_theme.muted) | ftxui::dim);
            }
            after.push_back(this->completion_(true));
        }
        // the keys of the popup: a line each, or side by side in a short form when the screen is short (the options keep their room)
        const ftxui::Decorator link = ftxui::color(this->_theme.accent);
        const ftxui::Decorator quiet = ftxui::color(this->_theme.muted) | ftxui::dim;
        std::vector<AskHelp> helps;
        if (const std::string running = cluster::ask_cancellable(a); !running.empty())
            helps.push_back({cancelKey + ": cancel the request under way (the questions as they were)", cancelKey + " cancel", ftxui::color(this->_theme.error),
                [this, running]() {this->askCancel_(running);}});
        if (!this->_askChat && a.can("chat"))
            helps.push_back({"Alt+C: chat about this (a small model, short answers; the session untouched)", "Alt+C chat", link, [this]() {
                this->_askChat = true;
                this->_askTell = false;
            }});
        if (a.can("tell") && !(this->_askChat && this->_askTell))
            helps.push_back({"Alt+R: tell " + a.name + " (its own conversation: it rewrites the questions here, your answers kept, ⚠ adapted)", "Alt+R tell " + a.name, link,
                [this]() {
                    this->_askChat = true;
                    this->_askTell = true;
                }});
        if (a.can("session"))
            helps.push_back({"Alt+S: a whole session about it (its model, tables, pictures, no length; the question waits)", "Alt+S a session", link,
                [this]() {this->askSession_();}});
        if (!this->linksShown_().empty()) // the files, folders and pages its texts name
            helps.push_back({this->firstKey_("links") + ": the links of the question one by one (Enter opens it, Esc leaves)", this->firstKey_("links") + " links", link,
                [this]() {(void)this->linkKey_(ftxui::Event::Special(this->firstKey_("links")), this->firstKey_("links"));}});
        helps.push_back({this->firstKey_("question") + ": later (it waits, a chip in the bar)", this->firstKey_("question") + " later", link, [this]() {this->askToggle_();}});
        helps.push_back({"the keys of xcluster still work, this question waiting (" + this->firstKey_("settings") + " settings, " + this->firstKey_("new_session")
            + " a new session, " + this->firstKey_("next_session") + " the next one, " + this->firstKey_("graph") + " the graph, " + this->firstKey_("palette")
            + " the palette, a click outside...)", "", quiet, nullptr});
        if (!a.global && a.can("global")) // given: the popup stays, the global session's turn shown live above
            helps.push_back({this->_manager.config().keys.at("global") + (a.session == GLOBAL_ID ? ": the global session chooses itself"
                : ": the global session answers them all for you (shown live here)"),
                this->_manager.config().keys.at("global") + " the global answers", link, [this]() {
                    const std::string done = this->_manager.asking().toGlobal();
                    this->status_(done, done != "the global session answers it" && done != "the global session chooses itself");
                }});
        if (!a.menu && !a.review && cluster::ask_interpreted(q))
            helps.push_back({this->_manager.config().keys.at("global") + ": your free text read by the session / the global one (now: "
                + (a.byGlobal || a.session == GLOBAL_ID ? "the global session" : a.name) + ")", this->_manager.config().keys.at("global") + " who reads it", link,
                [this]() {this->_manager.asking().reader();}});
        if (this->_manager.config().voice.enabled)
            helps.push_back({std::string("voice: a number or an option · valide / suivant · retour · autre <answer>") + (a.can("global") ? " · la globale" : "")
                + " · annule", "", quiet, nullptr});
        int helpLines = 0; // the two forms measured: the long one while it leaves the options their room
        std::vector<int> briefWidths;
        for (const AskHelp& help: helps) {
            helpLines += static_cast<int>(std::max<std::size_t>(1, wrap_(help.said, static_cast<std::size_t>(std::max(10, boxWidth - 3))).size()));
            if (!help.brief.empty())
                briefWidths.push_back(static_cast<int>(width_(" " + help.brief + " ·")));
        }
        const int briefLines = cluster::flow_rows(briefWidths, boxWidth);
        bool brief = false;
        const std::function<void(void)> addHelps = [&]() {
            if (!brief) {
                for (const AskHelp& help: helps)
                    after.push_back(help.act ? this->tap_(hint(help.said, help.style), 1, help.act) : hint(help.said, help.style));
                return;
            }
            ftxui::Elements pieces;
            for (const AskHelp& help: helps)
                if (!help.brief.empty())
                    pieces.push_back(this->tap_(ftxui::text(" " + help.brief + " ·") | help.style, 1, help.act));
            after.push_back(ftxui::flexbox(std::move(pieces)) | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, briefLines));
        };
        // "Chat about this": a side chat about the questions (the session untouched), in its own area: wrapped on the whole width,
        // within the room the rest leaves, scrolled (the newest at the bottom)
        const bool chatShown = !a.chat.empty() || a.chatting;
        ftxui::Elements chat; // its lines (each said in Markdown: the replies of the session, its rewrites, what the user typed)
        if (chatShown) {
            if (a.chat.size() != this->_askChatSeen) {
                this->_askChatSeen = a.chat.size();
                this->_askChatScroll = 0;
            }
            for (const auto &[role, said]: a.chat) {
                const bool user = role == "user" || role == "told";
                const bool session = role == "session";     // what the session said back (Alt+R)
                const bool local = role == "xcluster";      // a line of xcluster: a command of the chat (/model, /help)
                const ftxui::Color ink = local ? this->_theme.muted : session ? this->_theme.ok : user ? this->_theme.text : this->_theme.accent;
                if (!chat.empty()) chat.push_back(ftxui::text(""));
                const std::string head = role == "told" ? " you → " + a.name + " › " : session ? " ⟲ " + a.name + " › " : user ? " you › " : local ? " · " : " ✻ ";
                for (ftxui::Element& line: this->mdRows_(said, static_cast<int>(full) - 2, ftxui::color(ink), head, std::string(width_(head), ' ')))
                    chat.push_back(std::move(line));
            }
            if (a.chatting) { // its line: its time, its tokens as they come (drawn at the pace of the spinners)
                chat.push_back(ftxui::hbox({ftxui::text(" ✻ ") | ftxui::color(this->_theme.accent) | ftxui::bold, ftxui::text(cluster::chat_thinking(a)) | ftxui::color(this->_theme.accent),
                    stop("chat")}));
                this->_spinning = true;
            }
        }
        int tailLines = height(after) + helpLines + (chatShown ? 3 : 0); // the chat: a blank line and its frame around its lines
        int chatRoom = 0;
        if (a.menu) { // sorted in categories: the menu of them (the chat, the keys of the popup below it as on a question)
            lines = this->askMenu_(a, inner);
            if (this->_screen.dimy() - 2 - height(lines) - tailLines < (chatShown ? 4 : 0)) { // a short screen: the keys in their short form
                brief = true;
                tailLines -= helpLines - briefLines;
            }
            chatRoom = cluster::ask_rooms(this->_screen.dimy() - 2 - height(lines) - tailLines, 0, 0, static_cast<int>(chat.size()), chatShown).chat;
        } else {
            const int questionWidth = boxWidth - 1;
            const std::string questionText = q.value("question", std::string()); // the translated view ([language] translate_popups): tagged
            std::vector<std::string> texts = {questionText};
            for (const cluster::Json& option: options) {
                texts.push_back(option.value("label", std::string()));
                texts.push_back(option.value("description", std::string()));
            }
            const std::map<std::string, std::string> translated = !this->_manager.config().languageTerminal ? std::map<std::string, std::string>()
                : cluster::translated_together(texts, [this](const std::string& text) {return this->_manager.translator().get(text, "popups");},
                    [this](const std::string& text) {return this->_manager.translator().on("popups") && cluster::translatable(text, this->_manager.config().languageTarget);});
            const std::function<std::string(const std::string&)> shownAs = [&translated](const std::string& text) {
                const auto it = translated.find(text);
                return it == translated.end() ? text : it->second;
            };
            const ftxui::Elements questionLines = this->mdRows_(translated.contains(questionText) ? shownAs(questionText) + "  _"
                + cluster::translated_tag(this->_manager.config().languageTarget, this->_manager.translator().engineOf(questionText)) + "_" : questionText,
                questionWidth, ftxui::color(this->_theme.text), " ", " ");
            ftxui::Elements title = {ftxui::text(" " + a.name + " asks") | ftxui::bold, ftxui::text(sorted ? "  · " + within->name : "") | ftxui::color(this->_theme.accent),
                ftxui::text(to - from > 1 ? "  (" + std::to_string(a.index - from + 1) + "/" + std::to_string(to - from) + ")" : "") | ftxui::color(this->_theme.muted),
                [&a, from, to, this]() { // the questions (of its category): ✔ answered, ◉ this one, ○ not answered, ⚠ (yellow) its answer adapted by a rewrite
                    ftxui::Elements marks = {ftxui::text(to - from > 1 ? "  " : "")};
                    for (std::size_t i = from; to - from > 1 && i < to; ++i)
                        marks.push_back(i != a.index && a.adapted.contains(i) ? ftxui::text("⚠ ") | ftxui::color(this->_theme.warn)
                            : ftxui::text(i == a.index ? "◉ " : a.answers.contains(a.questions[i].value("question", std::string())) ? "✔ " : "○ ") | ftxui::color(this->_theme.accent));
                    return ftxui::hbox(std::move(marks));
                }(),
                ftxui::text(a.session != this->_active ? "  (it waits for your answer)" : "") | ftxui::color(this->_theme.warn)};
            ftxui::Element header = ftxui::text(q.value("header", std::string()) + " ") | ftxui::color(this->_theme.accent);
            ftxui::Element named = ftxui::hbox(title);
            named->ComputeRequirement();
            header->ComputeRequirement();
            if (named->requirement().min_x + header->requirement().min_x + 1 <= boxWidth) { // its header at the right of its title, else under it
                title.push_back(ftxui::filler());
                title.push_back(header);
                lines = {ftxui::hbox(std::move(title))};
            } else
                lines = {ftxui::hbox(std::move(title)), ftxui::hbox({ftxui::filler(), header})};
            lines.push_back(ftxui::text(""));
            lines.push_back(ftxui::vbox(questionLines));
            lines.push_back(ftxui::text(""));
            if (a.adapted.contains(a.index)) { // its answer carried over a rewrite of the session: the user checks it (Enter validates it as it is)
                lines.pop_back();
                lines.push_back(hint("⚠ its answer was adapted to the rewritten question: check it (Enter keeps it)", ftxui::color(this->_theme.warn)));
                lines.push_back(ftxui::text(""));
            }
            // the options: the label, then its description, each wrapped on the width of the popup (never cut); Other: what
            // is typed, wrapped too, the cursor at its end; the preview beside them with room for both columns, else under them
            const bool sideBySide = anyPreview && cluster::ask_side_by_side(boxWidth);
            const bool previewUnder = anyPreview && !sideBySide && this->_screen.dimy() >= 24; // a screen too short: left out (the description is in the list)
            const int leftWidth = 54; // the list of the options when the preview is beside it
            inner = sideBySide ? static_cast<std::size_t>(leftWidth - 4) : inner;
            std::vector<ftxui::Elements> parts;                                     // the lines of each option (and of the row after Other)
            std::vector<std::function<ftxui::Element(ftxui::Element)>> rowOf;      // its row from them: the colours of the cursor, its click
            const int shown = static_cast<int>(options.size()) + (cluster::ask_other(q) ? 1 : 0);
            for (int i = 0; i < shown; ++i) {
                const bool other = i == static_cast<int>(options.size());
                const bool recorded = !multi && !other && a.answers.value(q.value("question", std::string()), std::string()) == options[static_cast<std::size_t>(i)].value("label", std::string());
                const std::string mark = multi ? (a.picked.contains(i) ? "[x] " : "[ ] ") : (i == a.cursor ? "› " : "  "); // Other too: its tick, typed or not
                const std::string head = " " + mark + std::to_string(i + 1) + ". ";
                const std::string indent(static_cast<std::size_t>(width_(head)), ' ');
                const bool typing = other && i == a.cursor && !this->_askChat;  // its answer edited here: a field with its cursor
                const std::string label = other ? "Other: " + a.other : shownAs(options[static_cast<std::size_t>(i)].value("label", std::string()))
                    + (options[static_cast<std::size_t>(i)].value("default", false) ? "  (default)" : "") + (recorded ? "  ✔" : "");
                const std::string description = !other ? shownAs(options[static_cast<std::size_t>(i)].value("description", std::string()))
                    : cluster::ask_interpreted(q) ? std::string("read by ") + (a.byGlobal || a.session == GLOBAL_ID ? "the global session" : a.name)
                        + ": it gives back values, you confirm" : std::string();
                ftxui::Elements rows;
                if (typing && this->_askEdit == "other") { // its field: the editor of the prompt (completion, blocks, pictures, colours), its list under it
                    rows.push_back(ftxui::hbox({ftxui::text(head + "Other: "), this->prompt_(std::max(8, static_cast<int>(inner) - static_cast<int>(width_(head)) - 7), true)
                        | ftxui::flex}));
                    rows.push_back(this->completion_(true));
                } else for (ftxui::Element& line: this->mdRows_(label, static_cast<int>(inner), ftxui::nothing, head, indent))
                    rows.push_back(std::move(line));
                if (!description.empty())
                    for (ftxui::Element& line: this->mdRows_(description, static_cast<int>(inner) - 2, ftxui::color(this->_theme.muted), indent + "- ", indent + "  "))
                        rows.push_back(std::move(line));
                const auto noted = a.notes.find(a.index);
                const auto note = noted == a.notes.end() ? std::map<int, std::string>::const_iterator() : noted->second.find(i);
                if (!other && this->_askNote == i && this->_askEdit == "note") { // its note written here: the editor of the prompt
                    rows.push_back(ftxui::hbox({ftxui::text(indent + "✎ note: ") | ftxui::color(this->_theme.accent),
                        this->prompt_(std::max(8, static_cast<int>(inner) - static_cast<int>(width_(indent)) - 8), true) | ftxui::flex}));
                    rows.push_back(ftxui::text(indent + "  Enter keep · Esc leave · sent with its answer") | ftxui::color(this->_theme.muted) | ftxui::dim);
                    rows.push_back(this->completion_(true));
                } else if (!other && noted != a.notes.end() && note != noted->second.end()) { // its note: every line of it (never cut)
                    if (!cluster::path_links(note->second, this->_linkCwd).empty())
                        for (ftxui::Element& line: this->mdRows_(note->second, static_cast<int>(inner), ftxui::color(this->_theme.accent), indent + "✎ ", indent + "  "))
                            rows.push_back(std::move(line));
                    else for (const std::string& line: wrap_("✎ " + note->second, std::max<std::size_t>(8, inner - static_cast<std::size_t>(width_(head)) - 2)))
                        rows.push_back(ftxui::text(indent + line) | ftxui::color(this->_theme.accent));
                }
                const int count = static_cast<int>(options.size());
                parts.push_back(std::move(rows));
                // clicked: chosen (one choice: answered; several: ticked; Other: typed on); on a link of its text: the link only
                rowOf.push_back([this, i, count, multi, focused = i == a.cursor](ftxui::Element row) {
                    return this->click_(focused ? row | ftxui::bold | ftxui::bgcolor(this->_theme.border) : row | ftxui::color(this->_theme.text), 1,
                        [this, i, count, multi]() {
                            if (this->onLink_()) return false;
                            this->_manager.asking().choose(i);
                            if (!multi && i < count) this->askNext_();
                            return true;
                        });
                });
            }
            if (multi) { // like Claude Code: a row after Other to go on (the ticks kept): the next question, the review, or sent
                const int next = static_cast<int>(options.size()) + 1;
                const bool lastQuestion = a.index + 1 >= to; // of its category, with categories
                const std::string word = !lastQuestion ? "Next →" : to - from > 1 ? "Review →" : sorted ? "Done →" : "Submit →";
                parts.push_back({ftxui::text(std::string(" ") + (a.cursor == next ? "› " : "  ") + word) | ftxui::color(this->_theme.accent)});
                rowOf.push_back([this, focused = a.cursor == next](ftxui::Element row) {
                    return this->tap_(focused ? row | ftxui::bold | ftxui::bgcolor(this->_theme.border) : row, 1, [this]() {
                        if (!this->_manager.asking().forward()) this->status_("choose an option first (Enter)", true);
                    });
                });
            }
            // the preview of the option under the cursor: beside the list, or under it; an option without one shows its label and its
            // whole description there (every option has something to look at), Other what is typed; within its rows, scrolled
            const int paneWidth = sideBySide ? boxWidth - leftWidth - 6 : boxWidth - 6;
            const std::function<ftxui::Element(int)> previewPane = [&](const int maxRows) {
                const bool onOption = a.cursor >= 0 && a.cursor < static_cast<int>(options.size());
                const std::string previewText = onOption ? options[static_cast<std::size_t>(a.cursor)].value("preview", std::string()) : std::string();
                ftxui::Element pane = ftxui::text(" (your own answer: type it on Other)") | ftxui::color(this->_theme.muted) | ftxui::dim;
                const std::string previewOn = a.requestId + ":" + std::to_string(a.index) + ":" + std::to_string(a.cursor);
                if (previewOn != this->_askPreviewOn) { // another option: its preview from its top
                    this->_askPreviewOn = previewOn;
                    this->_askPreviewScroll = 0;
                }
                this->_askPreviewMore = 0;
                if (onOption && previewText.empty()) {
                    const cluster::Json& option = options[static_cast<std::size_t>(a.cursor)];
                    ftxui::Elements about = this->mdRows_(shownAs(option.value("label", std::string())), std::max(10, paneWidth), ftxui::bold | ftxui::color(this->_theme.accent), "", "");
                    about.push_back(ftxui::text(""));
                    for (ftxui::Element& line: this->mdRows_(shownAs(option.value("description", std::string())), std::max(10, paneWidth), ftxui::color(this->_theme.text), "", ""))
                        about.push_back(std::move(line));
                    about.push_back(ftxui::text(""));
                    about.push_back(ftxui::text("(no preview for this option)") | ftxui::color(this->_theme.muted) | ftxui::dim);
                    pane = this->askScrolled_(std::move(about), maxRows);
                }
                if (!previewText.empty()) {
                    try {
                        pane = this->askPreview_(previewText, paneWidth, maxRows);
                    } catch (const std::exception&) { // a block of a shape not expected: its text, the rest of the popup stays
                        pane = hint(cluster::one_line(previewText, 400), ftxui::color(this->_theme.muted));
                    }
                }
                return pane | ftxui::reflect(this->_askPreviewBox);
            };
            ftxui::Element under; // the preview under the options: its lines counted out of the room of the list
            int underLines = 0;
            if (previewUnder) {
                under = previewPane(std::clamp(this->_screen.dimy() / 3, 6, 14));
                under->ComputeRequirement();
                underLines = 1 + std::max(1, under->requirement().min_y);
            }
            // the keys: flowed between two hints (never cut at the border of the popup), each row after the margin, their rows counted
            const bool lastOne = a.index + 1 >= to;
            std::vector<std::pair<std::string, std::optional<ftxui::Event>>> keys = {{"↑↓ move · ", std::nullopt},
                {std::string(options.size() > 9 ? "1-9 / 0" : "1-9") + (multi ? " tick · " : " choose · "), std::nullopt},
                {multi ? "Enter / Space tick · " : "Enter validates · ", ftxui::Event::Return}};
            if (a.index > from) keys.push_back({"← / Shift+Tab back · ", ftxui::Event::ArrowLeft});
            else if (sorted) keys.push_back({"← the menu · ", ftxui::Event::ArrowLeft});
            if (to - from > 1 || multi || sorted)
                keys.push_back({lastOne ? (to - from > 1 ? "→ / Tab review · " : sorted ? "→ / Tab the menu · " : "→ / Tab send · ") : "→ / Tab next (the answer kept) · ",
                    ftxui::Event::ArrowRight});
            if (cluster::ask_other(q)) keys.push_back({"type on Other · ", std::nullopt});
            if (a.can("notes")) keys.push_back({"n a note on the option · ", ftxui::Event::Character('n')});
            keys.push_back({sorted ? "Esc the menu" : "Esc decline", ftxui::Event::Escape});
            ftxui::Elements pieces;
            std::vector<int> widths;
            for (const auto &[said, key]: keys) {
                widths.push_back(static_cast<int>(width_(said)));
                pieces.push_back(key ? press(ftxui::text(said), *key) : ftxui::text(said));
            }
            ftxui::Elements keyRows;
            for (const std::vector<std::size_t>& row: cluster::flow_lines(widths, boxWidth - 1)) {
                ftxui::Elements line = {ftxui::text(" ")};
                for (const std::size_t i: row)
                    line.push_back(std::move(pieces[i]));
                keyRows.push_back(ftxui::hbox(std::move(line)));
            }
            const int keysRows = static_cast<int>(keyRows.size());
            // the room of the options: the screen less the rest of the popup; the option under the cursor whole (else scrolled in
            // itself), the chat its share, the other options around it with a mark of the ones above / below
            std::vector<int> heights;
            int listLines = 0;
            for (const ftxui::Elements& part: parts) {
                heights.push_back(height(part));
                listLines += heights.back();
            }
            const std::size_t focus = static_cast<std::size_t>(std::clamp(a.cursor, 0, static_cast<int>(parts.size()) - 1));
            // the least the options get: a mark above / below and two lines of the one under the cursor (and some of the chat)
            const int least = 6 + (chatShown ? std::min(static_cast<int>(chat.size()), 6) : 0);
            int free = this->_screen.dimy() - 2 - height(lines) - underLines - 1 - keysRows - tailLines;
            if (free < least && helpLines > briefLines) { // a short screen: the keys under the options in their short form
                brief = true;
                free += helpLines - briefLines;
            }
            if (free < least && underLines > 0) { // still short: the preview under them left out (the description is in the list)
                free += underLines;
                underLines = 0;
                under = nullptr;
            }
            const cluster::AskRooms rooms = cluster::ask_rooms(free, listLines, heights[focus], static_cast<int>(chat.size()), chatShown);
            chatRoom = rooms.chat;
            const cluster::AskWindow window = cluster::ask_window(heights, focus, rooms.list);
            const std::string optionOn = a.requestId + ":" + std::to_string(a.index) + ":" + std::to_string(a.cursor);
            if (optionOn != this->_askOptionOn) { // another option: from its top
                this->_askOptionOn = optionOn;
                this->_askOptionScroll = 0;
            }
            this->_askOptionMore = 0;
            ftxui::Elements optionRows;
            if (window.first > 0)
                optionRows.push_back(this->tap_(ftxui::text(" ↑ " + std::to_string(window.first) + " more option(s) above (↑)") | ftxui::color(this->_theme.muted) | ftxui::dim, 1,
                    [this]() {this->_manager.asking().move(-1);}));
            for (std::size_t i = window.first; i <= window.last; ++i) {
                ftxui::Elements part = std::move(parts[i]);
                if (i == focus && window.clipped) {
                    // taller than the room: a part of its lines (Ctrl+↑ / ↓, the wheel over the list), a mark of the lines above / below
                    std::vector<int> each;
                    for (const ftxui::Element& row: part) {
                        row->ComputeRequirement();
                        each.push_back(std::max(1, row->requirement().min_y));
                    }
                    const int count = static_cast<int>(part.size());
                    int lastStart = count - 1; // the start showing its end: the scroll stops there
                    for (int fit = each[static_cast<std::size_t>(lastStart)]; lastStart > 0 && fit + each[static_cast<std::size_t>(lastStart) - 1] <= window.lines;)
                        fit += each[static_cast<std::size_t>(--lastStart)];
                    this->_askOptionScroll = std::clamp(this->_askOptionScroll, 0, lastStart);
                    const int start = this->_askOptionScroll;
                    int end = start;
                    for (int used = 0; end < count && (end == start || used + each[static_cast<std::size_t>(end)] <= window.lines); ++end)
                        used += each[static_cast<std::size_t>(end)];
                    int above = 0;
                    int below = 0;
                    for (int k = 0; k < count; ++k) {
                        if (k < start) above += each[static_cast<std::size_t>(k)];
                        else if (k >= end) below += each[static_cast<std::size_t>(k)];
                    }
                    ftxui::Elements cut = {ftxui::text(above > 0 ? "   ▲ " + std::to_string(above) + " line(s) above (Ctrl+↑)" : "") | ftxui::color(this->_theme.muted) | ftxui::dim};
                    for (int k = start; k < end; ++k)
                        cut.push_back(std::move(part[static_cast<std::size_t>(k)]));
                    cut.push_back(ftxui::text(below > 0 ? "   ▼ " + std::to_string(below) + " more line(s) (Ctrl+↓)" : "") | ftxui::color(this->_theme.muted) | ftxui::dim);
                    this->_askOptionMore = below;
                    part = std::move(cut);
                }
                optionRows.push_back(rowOf[i](ftxui::vbox(std::move(part))));
            }
            if (window.last + 1 < parts.size())
                optionRows.push_back(this->tap_(ftxui::text(" ↓ " + std::to_string(parts.size() - window.last - 1) + " more option(s) below (↓)") | ftxui::color(this->_theme.muted)
                    | ftxui::dim, 1, [this]() {this->_manager.asking().move(1);}));
            ftxui::Element list = ftxui::vbox(std::move(optionRows)) | ftxui::reflect(this->_askListBox);
            if (sideBySide) {
                lines.push_back(ftxui::hbox({list | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, leftWidth), ftxui::separatorLight() | ftxui::color(this->_theme.border),
                    ftxui::hbox({ftxui::text(" "), previewPane(std::max(3, rooms.list))}) | ftxui::flex}));
            } else {
                lines.push_back(list);
                if (under) {
                    lines.push_back(ftxui::separatorLight() | ftxui::color(this->_theme.border));
                    lines.push_back(ftxui::hbox({ftxui::text(" "), under}));
                }
            }
            lines.push_back(ftxui::text(""));
            lines.push_back(ftxui::vbox(std::move(keyRows)) | ftxui::color(this->_theme.muted) | ftxui::dim);
        }
        if (chatShown) { // its lines within its room: the marks of the ones above / below inside it
            const int total = static_cast<int>(chat.size());
            const int room = std::max(1, chatRoom);
            this->_askChatScroll = std::clamp(this->_askChatScroll, 0, std::max(0, total - 1));
            const int marks = total > room ? 1 + (this->_askChatScroll > 0 ? 1 : 0) : 0;
            const int shown = std::max(1, std::min(total, room - marks));
            this->_askChatScroll = std::min(this->_askChatScroll, std::max(0, total - shown));
            const int last = total - this->_askChatScroll;
            const int first = std::max(0, last - shown);
            ftxui::Elements area;
            if (first > 0)
                area.push_back(ftxui::text(" ▲ " + std::to_string(first) + " line(s) above (PgUp, the wheel)") | ftxui::color(this->_theme.muted) | ftxui::dim);
            for (int k = first; k < last; ++k)
                area.push_back(chat[static_cast<std::size_t>(k)]);
            if (this->_askChatScroll > 0)
                area.push_back(ftxui::text(" ▼ " + std::to_string(this->_askChatScroll) + " newer line(s) (PgDn)") | ftxui::color(this->_theme.muted) | ftxui::dim);
            lines.push_back(ftxui::text(""));
            lines.push_back(ftxui::window(ftxui::text(" chat about this ") | ftxui::color(this->_theme.muted), ftxui::vbox(std::move(area)))
                | ftxui::color(this->_theme.border) | ftxui::reflect(this->_askChatBox));
        }
        addHelps();
        for (ftxui::Element& line: after)
            lines.push_back(std::move(line));
        return box(ftxui::vbox(std::move(lines)), boxWidth);
    }
    if (this->_mode == Mode::Normal && asked && asked->session == this->_active && !this->askShown_(*asked)) {
        const cluster::Json& q = asked->questions[asked->index];
        ftxui::Elements waits = {ftxui::text(" " + asked->name + " waits for your answer") | ftxui::bold, ftxui::text("")};
        for (ftxui::Element& line: this->mdRows_(q.value("question", std::string()), std::min(80, this->_screen.dimx() - 2) - 1, ftxui::color(this->_theme.muted), " ", " ", 0))
            waits.push_back(std::move(line));
        waits.push_back(ftxui::text(""));
        waits.push_back(ftxui::text(" its question is on the global session: " + this->_manager.config().keys.at("global") + " (or a click) to answer it") | ftxui::color(this->_theme.warn));
        return box(this->click_(ftxui::vbox(std::move(waits)) | ftxui::dim, 0, [this]() {
            if (this->onLink_()) return false;
            (void)this->shortcut_("global");
            return true;
        }), 80);
    }
    const std::optional<cluster::WebStatus> webNow = this->_mode == Mode::WebApprove ? cluster::web_status(this->_manager) : std::nullopt;
    if (this->_mode == Mode::WebApprove && webNow) {
        // who it is: its name, its address, its browser, since when
        const cluster::WebStatus& status = *webNow;
        auto it = std::find_if(status.devices.begin(), status.devices.end(), [this](const cluster::WebDevice& d) {return d.id == this->_webAsk;});
        if (it == status.devices.end() || it->state != "waiting") {
            this->_mode = Mode::Normal;
        } else {
            const cluster::WebDevice& d = *it;
            return box(ftxui::vbox({ftxui::text(" A device asks to connect to the web access") | ftxui::bold, ftxui::text(""),
                ftxui::text("   name     " + d.name) | ftxui::color(this->_theme.text), ftxui::text("   address  " + d.address) | ftxui::color(this->_theme.text),
                ftxui::paragraph("   browser  " + cluster::one_line(d.agent, 160)) | ftxui::color(this->_theme.muted),
                ftxui::text("   asked    " + cluster::human_age(d.since / 1000) + " ago (its code was right)") | ftxui::color(this->_theme.muted), ftxui::text(""),
                buttons("device", {{"[a] Allow", ftxui::Event::Character('a'), this->_theme.accent}, {"[t] Allow and trust", ftxui::Event::Character('t'), this->_theme.ok},
                    {"[d] Deny", ftxui::Event::Character('d'), this->_theme.error}, {"Esc later", ftxui::Event::Escape, this->_theme.muted}}),
                ftxui::paragraph(" trusted: no code, no approval next time (palette: Web devices, to remove it)") | ftxui::color(this->_theme.muted) | ftxui::dim}), 90);
        }
    }
    if (this->_mode == Mode::WebDevices) {
        // each device: ticked by Space or a click; kicked, its trust removed
        const std::optional<cluster::WebStatus> web = cluster::web_status(this->_manager);
        ftxui::Elements lines = {ftxui::hbox({ftxui::text(" Web devices") | ftxui::bold, ftxui::filler(),
            ftxui::text(!web ? "no web access " : !web->on ? "closed " : web->url + " · code " + web->pin + (web->ping >= 0 ? " · ping " + std::to_string(web->ping) + " ms " : " "))
            | ftxui::color(this->_theme.accent)}), ftxui::text("")};
        const std::vector<std::pair<std::string, cluster::WebDevice>> rows = this->webRows_();
        if (rows.empty()) lines.push_back(ftxui::text("   nobody connected, no trusted or banned device") | ftxui::color(this->_theme.muted));
        std::string title;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto &[key, d] = rows[i];
            const std::string section = key.substr(0, 2) == "t:" ? " trusted (no code, no approval)" : key.substr(0, 2) == "b:" ? " banned (refused, its code too)" : " connected / waiting";
            if (section != title) {
                lines.push_back(ftxui::text(section) | ftxui::bold | ftxui::color(key.starts_with("b:") ? this->_theme.error : this->_theme.muted));
                title = section;
            }
            const bool picked = this->_webPicked.contains(key);
            const std::string state = d.state == "trusted" ? "last " + (d.seen > 0 ? cluster::human_age(d.seen / 1000) + " ago" : std::string("never"))
                : d.state == "banned" ? "since " + cluster::human_age(d.since / 1000) + " ago"
                : d.state + (d.trusted ? " · trusted" : "");
            const std::string ping = d.state != "connected" ? "" : d.ping < 0 ? "  ping …" : "  ping " + std::to_string(d.ping) + " ms";
            ftxui::Element row = ftxui::hbox({ftxui::text(std::string(picked ? " [x] " : " [ ] ") + d.name + "  "), ftxui::text(d.address + "  ") | ftxui::color(this->_theme.muted),
                ftxui::text(state) | ftxui::color(d.state == "connected" ? this->_theme.ok : d.state == "waiting" ? this->_theme.warn : this->_theme.muted),
                ftxui::text(ping + " ") | ftxui::color(d.ping > 300 ? this->_theme.warn : this->_theme.accent), ftxui::filler()});
            const int index = static_cast<int>(i);
            lines.push_back(this->tap_(index == this->_webCursor ? row | ftxui::bold | ftxui::bgcolor(this->_theme.border) : row | ftxui::color(this->_theme.text), 1,
                [this, index, key]() {
                    this->_webCursor = index;
                    if (!this->_webPicked.erase(key)) this->_webPicked.insert(key);
                }));
        }
        lines.push_back(ftxui::text(""));
        if (!this->_webConfirm.empty()) {
            // a dangerous action: its y first
            lines.push_back(ftxui::hbox({ftxui::text(this->_webConfirm == "ban" ? " Ban the device(s)? Refused from now, their code too, until unbanned  "
                : " Kick every device? A new code too  ") | ftxui::bold | ftxui::color(this->_theme.error),
                buttons("web-confirm", {{"[n] / Esc no", ftxui::Event::Character('n'), this->_theme.muted}, {"[y] yes", ftxui::Event::Character('y'), this->_theme.error}})}));
        } else {
            lines.push_back(ftxui::hbox({press(ftxui::text(" [k] kick the ticked ") | ftxui::color(this->_theme.accent), ftxui::Event::Character('k')), ftxui::text(" "),
                press(ftxui::text(" [K] kick all ") | ftxui::color(this->_theme.error), ftxui::Event::Character('K')), ftxui::text(" "),
                press(ftxui::text(" [b] ban ") | ftxui::color(this->_theme.error), ftxui::Event::Character('b')), ftxui::text(" "),
                press(ftxui::text(" [n] unban ") | ftxui::color(this->_theme.ok), ftxui::Event::Character('n')), ftxui::text(" "),
                press(ftxui::text(" [u] trust no more ") | ftxui::color(this->_theme.warn), ftxui::Event::Character('u')), ftxui::text(" "),
                press(ftxui::text(" [a/t/d] a waiting one ") | ftxui::color(this->_theme.muted), ftxui::Event::Character('a')), ftxui::text(" "),
                press(ftxui::text(" Esc ") | ftxui::color(this->_theme.muted), ftxui::Event::Escape)}));
        }
        lines.push_back(ftxui::paragraph(" ↑↓ · Space / a click: tick · none ticked: the one under the cursor · ping: the round trip of its page") | ftxui::color(this->_theme.muted) | ftxui::dim);
        return box(ftxui::vbox(std::move(lines)), 100);
    }
    if (this->_mode == Mode::QuitAsk) {
        ftxui::Elements lines = {ftxui::text(" Sessions still running") | ftxui::bold, ftxui::text("")};
        for (const cluster::Snapshot& s: this->_manager.list(true))
            if (s.state == cluster::State::Working || s.queued > 0)
                lines.push_back(ftxui::text("   " + s.spec.name + "  " + (s.state == cluster::State::Working ? "working" : "idle")
                    + (s.queued > 0 ? " · " + std::to_string(s.queued) + " prompt(s) queued" : std::string())) | ftxui::color(this->_theme.muted));
        lines.push_back(ftxui::text(""));
        lines.push_back(press(ftxui::paragraph(" [b] / Enter  keep them running in background: the core goes on without interface, its web access closed, and stops")
            | ftxui::color(this->_theme.accent), ftxui::Event::Character('b')));
        lines.push_back(ftxui::paragraph("              by itself once every session is idle (" + cluster::display_name() + " opened again meanwhile shows them)") | ftxui::color(this->_theme.muted));
        lines.push_back(press(ftxui::text(" [s] / " + this->_manager.config().keys.at("quit") + "  stop everything: the turns interrupted, the sessions kept for the next start")
            | ftxui::color(this->_theme.warn), ftxui::Event::Character('s')));
        lines.push_back(press(ftxui::text(" [Esc]  back") | ftxui::color(this->_theme.muted), ftxui::Event::Escape));
        return box(ftxui::vbox(std::move(lines)), 110);
    }
    if (this->_mode == Mode::Restore) {
        const std::vector<cluster::SessionSpec> previous = this->_manager.previous();
        ftxui::Elements lines = {ftxui::text(" Restore the previous run?") | ftxui::bold, ftxui::text("")};
        for (const cluster::SessionSpec& spec: previous)
            lines.push_back(ftxui::text("   " + spec.name + "  " + spec.backend + "  " + cluster::short_path(spec.cwd)) | ftxui::color(this->_theme.muted));
        lines.push_back(ftxui::text("   global session: its conversation") | ftxui::color(this->_theme.muted));
        lines.push_back(ftxui::text(""));
        lines.push_back(press(ftxui::text(" [r] / Enter / Esc  restore") | ftxui::color(this->_theme.accent), ftxui::Event::Character('r')));
        lines.push_back(press(ftxui::text(" [n]  start new: the sessions to the trash (" + std::to_string(this->_manager.config().trashDays)
            + " days), a new global conversation") | ftxui::color(this->_theme.accent), ftxui::Event::Character('n')));
        lines.push_back(ftxui::text(" [q] / Ctrl+C / " + this->_manager.config().keys.at("quit") + "  quit (asked again at the next start)") | ftxui::color(this->_theme.muted));
        return box(ftxui::vbox(std::move(lines)), 90);
    }
    return ftxui::emptyElement();
}
