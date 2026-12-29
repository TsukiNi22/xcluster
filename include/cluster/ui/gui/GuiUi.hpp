/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file GuiUi.hpp

File Description:
##  The window front-end (Qt), private to src/cluster/ui/gui: its widgets, its helpers and the class
##  Window, defined in the .cpp of this folder (one by part of the interface)
\**************************************************************/

#ifndef GUIUI_H
    #define GUIUI_H
    #define _Exception
    #define _Attribute
    #include <utils/utils.hpp>                       // _cold, _nodiscard, utils::exception::*
    #include "cluster/orchestrator/RunProfile.hpp"   // RunProfile.hpp
    #include "cluster/session/Attachments.hpp"       // cluster::Attachment, cluster::json, cluster::attach_store, cluster::AttachScope, ...
    #include "cluster/manager/Services.hpp"          // cluster::services, cluster::ServiceLine, cluster::service_act, cluster::service_summary, ...
    #include "cluster/config/Settings.hpp"           // cluster::Setting, cluster::SettingKind, cluster::SettingsPage, cluster::settings_pages, ...
    #include "cluster/session/Display.hpp"           // cluster::took, cluster::resumable, cluster::Cell, cluster::display_bytes, ...
    #include "cluster/session/Context.hpp"           // cluster::context_cap
    #include "cluster/session/Session.hpp"           // cluster::Queued, cluster::Session, cluster::Kind, KEEP_WARM_PROMPT
    #include "cluster/desktop/Machine.hpp"           // cluster::projects, cluster::MachineProgress, cluster::machine_days_old, cluster::ProfileQuestion, ...
    #include "cluster/session/Origin.hpp"            // cluster::origin_colors, cluster::prompt_origin, cluster::origin_color
    #include "cluster/session/Reveal.hpp"            // cluster::State, cluster::Reveal, cluster::Frame
    #include "cluster/app/Supervisor.hpp"            // cluster::supervisor_web_state, cluster::SupPerf, cluster::SupAgent, cluster::SupInstance, ...
    #include "cluster/app/StartMenu.hpp"             // cluster::Kind
    #include "cluster/desktop/Icons.hpp"             // cluster::AppFace, cluster::face_svg, cluster::dock_badge
    #include "cluster/app/Showcase.hpp"              // cluster::showcase
    #include "cluster/usage/Stats.hpp"               // cluster::stats_note
    #include "cluster/base/Worker.hpp"               // cluster::Worker
    #include "cluster/usage/Usage.hpp"               // cluster::File, cluster::live_total, cluster::running_cost, cluster::percent_label
    #include "cluster/ui/Actions.hpp"                // cluster::Action, cluster::actions, cluster::SessionCard, cluster::ActionResult, ...
    #include "cluster/web/WebTty.hpp"                // cluster::Session, cluster::Pty, cluster::pty_spawn, cluster::pty_resize, ...
    #include "cluster/base/Tools.hpp"                // cluster::one_line, cluster::trim, cluster::split, cluster::short_path, ...
    #include "cluster/base/Paths.hpp"                // cluster::PathLink, cluster::path_links, cluster::path_folders, cluster::path_desktop
    #include "cluster/ui/Simple.hpp"                 // cluster::simple_word, cluster::simple_fill, cluster::simple_lang, cluster::simple_on, ...
    #include "cluster/ui/Editor.hpp"                 // cluster::VimMode, cluster::CompletionKind, cluster::Candidate, ATTACH_IMAGE, ...
    #include "cluster/base/Cron.hpp"                 // cluster::schedule_rule, cluster::task_traits, cluster::planned_schedules
    #include "cluster/app/Name.hpp"                  // cluster::display_name, cluster::display_named, cluster::display_version
    #include "cluster/app/Docs.hpp"                  // cluster::url_encode, cluster::DocOpened, cluster::docs_open
    #include "cluster/app/Core.hpp"                  // cluster::start, cluster::stop, cluster::Command, cluster::App, ...
    #include "cluster/base/Git.hpp"                  // cluster::Git, cluster::GitInfo
    #include "cluster/term/Vt.hpp"                   // cluster::VtCell, cluster::Vt
    #include <QAbstractTextDocumentLayout>           // QAbstractTextDocumentLayout
    #include <QGraphicsSimpleTextItem>               // QGraphicsSimpleTextItem
    #include <QTreeWidgetItemIterator>               // QTreeWidgetItemIterator
    #include <QGraphicsEllipseItem>                  // QGraphicsEllipseItem
    #include <QSyntaxHighlighter>                    // QSyntaxHighlighter
    #include <QRegularExpression>                    // QRegularExpression
    #include <QStandardItemModel>                    // QStandardItemModel
    #include <QGraphicsLineItem>                     // QGraphicsLineItem
    #include <QContextMenuEvent>                     // QContextMenuEvent
    #include <QGraphicsPathItem>                     // QGraphicsPathItem
    #include <QGraphicsRectItem>                     // QGraphicsRectItem
    #include <QDialogButtonBox>                      // QDialogButtonBox
    #include <QDesktopServices>                      // QDesktopServices
    #include <QStringListModel>                      // QStringListModel
    #include <QDoubleSpinBox>                        // QDoubleSpinBox
    #include <QPlainTextEdit>                        // QPlainTextEdit
    #include <QGraphicsScene>                        // QGraphicsScene
    #include <QFontDatabase>                         // QFontDatabase
    #include <QTextDocument>                         // QTextDocument
    #include <QGestureEvent>                         // QGestureEvent
    #include <QFontMetricsF>                         // QFontMetricsF
    #include <QGraphicsView>                         // QGraphicsView
    #include <QPainterPath>                          // QPainterPath
    #include <QApplication>                          // QApplication
    #include <QTextBrowser>                          // QTextBrowser
    #include <QKeySequence>                          // QKeySequence
    #include <QInputDialog>                          // QInputDialog
    #include <QProgressBar>                          // QProgressBar
    #include <QRadioButton>                          // QRadioButton
    #include <QButtonGroup>                          // QButtonGroup
    #include <QTableWidget>                          // QTableWidget
    #include <QImageReader>                          // QImageReader
    #include <QMainWindow>                           // QMainWindow
    #include <QListWidget>                           // QListWidget
    #include <QPushButton>                           // QPushButton
    #include <QHBoxLayout>                           // QHBoxLayout
    #include <QVBoxLayout>                           // QVBoxLayout
    #include <QGridLayout>                           // QGridLayout
    #include <QMessageBox>                           // QMessageBox
    #include <QCloseEvent>                           // QCloseEvent
    #include <QFormLayout>                           // QFormLayout
    #include <QTextCursor>                           // QTextCursor
    #include <QScrollArea>                           // QScrollArea
    #include <QFileDialog>                           // QFileDialog
    #include <QWheelEvent>                           // QWheelEvent
    #include <string_view>                           // std::string_view
    #include <QToolButton>                           // QToolButton
    #include <QTreeWidget>                           // QTreeWidget
    #include <QHeaderView>                           // QHeaderView
    #include <QPdfWriter>                            // QPdfWriter
    #include <QEventLoop>                            // QEventLoop
    #include <QScrollBar>                            // QScrollBar
    #include <QTextBlock>                            // QTextBlock
    #include <functional>                            // std::function, std::hash
    #include <QTabWidget>                            // QTabWidget
    #include <QClipboard>                            // QClipboard
    #include <QCompleter>                            // QCompleter
    #include <QPageSize>                             // QPageSize
    #include <QFileInfo>                             // QFileInfo
    #include <QLineEdit>                             // QLineEdit
    #include <QSplitter>                             // QSplitter
    #include <QShortcut>                             // QShortcut
    #include <QCheckBox>                             // QCheckBox
    #include <QComboBox>                             // QComboBox
    #include <QKeyEvent>                             // QKeyEvent
    #include <QMimeData>                             // QMimeData
    #include <QPainter>                              // QPainter
    #include <QPalette>                              // QPalette
    #include <QToolTip>                              // QToolTip
    #include <QSpinBox>                              // QSpinBox
    #include <iterator>                              // std::istreambuf_iterator
    #include <numeric>                               // std::iota
    #include <QBuffer>                               // QBuffer
    #include <QCursor>                               // QCursor
    #include <fstream>                               // std::ifstream, std::ofstream
    #include <QWidget>                               // QWidget
    #include <QTabBar>                               // QTabBar
    #include <QDialog>                               // QDialog
    #include <QScreen>                               // QScreen
    #include <cstdlib>                               // getenv, setenv, std::atoi
    #include <QImage>                                // QImage
    #include <chrono>                                // std::chrono
    #include <thread>                                // std::thread, std::this_thread
    #include <QFrame>                                // QFrame
    #include <QLabel>                                // QLabel
    #include <QTimer>                                // QTimer
    #include <QMenu>                                 // QMenu
    #include <QFile>                                 // QFile
    #include <regex>                                 // std::regex, std::regex_search, std::regex_replace, std::smatch
    #include <cmath>                                 // std::floor, std::ceil, std::round, std::lround, ...
    #include <QDir>                                  // QDir
    #include <QUrl>                                  // QUrl
    #include <set>                                   // std::set
    #include <map>                                   // std::map

namespace cluster::gui_ui { // namespace start
_cold QString pill_(const std::string& text, const std::string& fg, const std::string& bg, const bool mono = true, const bool bold = false,
    const double points = 8.6, const bool outline = false);

_cold std::string chip_color_(const std::string& label);

_cold std::string mix_(const std::string& a, const std::string& b, const double weight);

//----------------------------------------------------------------//
/* TOOLS */

inline const QSize GRID_CELL(320, 190);    // a cell of the grid: its smallest size (the rows that do not fit scroll, the window never made larger)

_cold inline QString q_(const std::string& text)
{
    return QString::fromStdString(text);
}

_cold QString bars_html_(const std::string& text, const cluster::Style& st);

_cold QString table_html_(const std::vector<std::vector<std::string>>& grid, const bool header, const cluster::Style& st, const bool keys = false,
    const std::size_t foot = std::string::npos, const std::vector<char>& align = {});

_cold QString info_html_(const std::string& text, const cluster::Style& st);

// a text with its file paths as links (defined below, used by the preview too)
_cold QString paths_html_(const std::string& text, const std::string& cwd, const std::vector<std::string>& folders = {});

_cold QString preview_html_(const std::string& source, const cluster::Style& st, const std::string& cwd);

_cold inline QString esc_(const std::string& text)
{
    return QString::fromStdString(text).toHtmlEscaped().replace("\n", "<br>");
}

_cold QString paths_html_(const std::string& text, const std::string& cwd, const std::vector<std::string>& folders);

_cold std::string path_target_(const QUrl& url);

_cold QString breakable_(const QString& text);

_cold QString engine_html_(const std::string& help);

_cold inline QString span_(const std::string& color, const QString& text, const bool bold = false)
{
    return "<span style=\"color:" + q_(color) + (bold ? ";font-weight:600" : "") + "\">" + text + "</span>";
}

//----------------------------------------------------------------//
/* CLASS */

// a session whose turn is over but whose shells / tasks / agents still run in the background: purple (~_~), idle only once they all ended
inline std::string busy_color_(const cluster::Style& st)
{
    return st.dark ? "#bb8cf2" : "#8a3fb5";
}

class Window;

// Prompt of the window: QLineEdit (undo / redo / selection / clipboard of Qt) + the completion list and the images
class PromptEdit: public QPlainTextEdit {
    protected:
        void keyPressEvent(QKeyEvent* event) override;
        void inputMethodEvent(QInputMethodEvent* event) override;   // a text composed (dead keys, an IME): settled as typed
        void insertFromMimeData(const QMimeData* source) override;  // a long text pasted: one [Pasted text #N]; files / images dropped or pasted: attached
        bool canInsertFromMimeData(const QMimeData* source) const override {return source->hasUrls() || source->hasImage() || QPlainTextEdit::canInsertFromMimeData(source);};
        bool focusNextPrevChild(bool) override                             {return false;}; // Tab completes, never leaves the prompt
        void paintEvent(QPaintEvent* event) override;               // the arguments of a /command, dimmed after it

    public:
        QString text(void) const {return this->toPlainText();};
        void setText(const QString& text);  // put here (history, stash...): no completion opened by it
        int cursorPosition(void) const   {return this->textCursor().position();};
        bool hasSelectedText(void) const {return this->textCursor().hasSelection();};
        void insert(const QString& text) {this->textCursor().insertText(text);};
        void setSelection(const int start, const int length);
        void fit(void);                     // 1 to 8 lines high
        void vimSync(void);                 // [ui] vim / vim, the cursor and the label of the mode
        bool vimKey(QKeyEvent* event);      // a key of vim (Normal / Visual, Esc of Insert); true: used
        QLabel* vimLabel = nullptr;
        Window* window = nullptr;
        cluster::Editor completion;         // completion, vim, and the atoms ([Image #N], [Pasted text #N]: one block)
        QListWidget* popup = nullptr;
        QWidget* chipsBar = nullptr;
        void refreshChips(void);            // one chip per atom of the prompt (images, pasted texts)
        _nodiscard const std::set<std::string>& knownSlash(void);   // the /words and #labels of its session (read again when the sessions changed)
        _nodiscard cluster::PromptMode modeOf(const std::string& text);    // its mode (cluster::prompt_mode); a field of a question: none
        cluster::PromptCommands commands;                           // the /commands read only at the start (modeOf)
        std::pair<std::string, std::uint64_t> commandsKey;
        std::string asker;                  // a field of a question: the session asking (its files, skills completed); empty: the one shown
        bool textOnly = false;              // the chat about a question: its small model reads no file (nothing attached)
        std::set<std::string> known;
        std::pair<std::string, std::uint64_t> knownKey;
        std::int64_t commandsAt = 0;        // when commands / known were read (ms): read again every 2 s at most, never at each keystroke
        std::int64_t knownAtMs = 0;
        QString syncedText;                 // the text and cursor the completion was last made for (both signals of Qt: once)
        int syncedCursor = -1;
        QString chipsShown;                 // what the chips show: made again only when it changes

        PromptEdit(Window* owner, QWidget* parent);
        void refreshCompletion(void);
        void apply(const bool final);
        bool addImage(const std::string& path, const bool insert = true); // false: this image was already in the prompt
        void attachFiles(const QStringList& paths, const int mode = 0);   // files of this computer: mode 0 asks link / copy, 1 copy, 2 link
        void attachBytes(const std::string& name, std::string bytes);          // a picture of the clipboard / a drop: copied
        void attachJob(const std::string& name, std::function<cluster::Attachment(const std::string&)> make); // in the worker: its popup, its result back in the prompt
        _nodiscard bool attachPicture(const QMimeData* mime, const std::string& name);                        // the picture of a clipboard / a drop; false: none
        _nodiscard std::string pasteRefusal(const QMimeData* mime) const;   // nothing Ctrl+V could put here: why (empty: it can)
        void say(const std::string& why);                                       // why a paste gave nothing: the status line, and by the field in a dialog
        void attachOne(const cluster::Attachment& item);                       // in the prompt: [Image #N] or @path
        void reset(void);
        _nodiscard std::string raw(void) const      {return this->completion.atomize(this->text().toStdString());}; // labels -> atoms
        _nodiscard std::string plain(void) const    {return this->completion.expand(this->raw());};               // to send / stash
        _nodiscard cluster::Draft draft(void) const {return this->completion.draftOf(this->raw());};          // + its images and pastes
        void loadDraft(const cluster::Draft& draft);                                                         // a prompt back, blocks again
        void settle(const std::string& before);     // after an edit: what was typed never told as pasted (cluster::paste_settle), one undo step
        _nodiscard std::optional<std::pair<int, int>> atomNear(const int pos, const int where) const;           // -1 before, 1 after, 0 inside
};

// The labels of the atoms marked like chips
class AtomHighlighter: public QSyntaxHighlighter {
    private:
        PromptEdit* _edit = nullptr;

    protected:
        void highlightBlock(const QString& text) override;

    public:
        AtomHighlighter(PromptEdit* owner): QSyntaxHighlighter(owner->document()), _edit(owner) { /* Nothing */ };
};

// A text field of a question popup (Other, a note, its chat, a message to its session): the editor of the prompt (colours, completion of @files,
// /skills, ::sessions, #labels, blocks, vim) on the session asking; Enter runs onEnter, Tab goes to the next field once nothing is completed
class FieldEdit: public PromptEdit {
    private:
        bool _putting = false;

    protected:
        void keyPressEvent(QKeyEvent* event) override;

    public:
        std::function<void(void)> onEnter;  // Enter (Shift / Alt+Enter: a new line); none: to its popup (its default button)
        std::function<void(void)> onEdit;   // a change typed (never one put by setPlain)
        std::function<void(void)> onStop;   // the copy key without a selection: the request under way of its popup cancelled
        bool helping = false;               // the field of the helper chat: its own commands
        bool telling = false;               // the line told to the session asking (Alt+R): its /clear before the skills

        FieldEdit(Window* owner, QWidget* parent, const std::string& asking, const bool chat, const QString& placeholder);
        _nodiscard std::string plain(void) const;  // what it sends: its pictures by their path (an answer, a note carry no picture of their own)
        void setPlain(const QString& text); // put here: no completion, no onEdit
};

// The outline of a card, painted over its content (the clicks go through it)
class Outline: public QWidget {
    protected:
        void paintEvent(QPaintEvent*) override;

    public:
        QColor color;
        explicit Outline(QWidget* parent);
};

class SessionView: public QFrame {
    protected:
        void resizeEvent(QResizeEvent* event) override;

    public:
        Outline* outline = nullptr;
        std::string id;
        std::string branch;                     // where it runs: its git branch (read every 5 s)
        std::int64_t branchAt = 0;
        std::set<std::string> known;            // its /skills and /commands (its prompts: drawn a little apart), read again when the cluster changed
        std::uint64_t knownAt = 0;
        QLabel* header = nullptr;
        QTextBrowser* log = nullptr;
        QPushButton* newCue = nullptr;          // under the transcript: new output came while it is scrolled up (a click: the end)
        QFrame* pinBox = nullptr;               // the pinned item above the prompt: its title (folds it), Unpin, the item
        QPushButton* pinFold = nullptr;
        QTextBrowser* pinLog = nullptr;
        std::string pinKey;
        bool pinFolded = false;                 // the view of its kind (the session's pin_folded): every session of it folds with it
        QLabel* panels = nullptr;
        bool plain = false;                     // the simple mode: no header line, no panels (its name above it)
        QWidget* permBar = nullptr;
        QLabel* permLabel = nullptr;
        std::string lastKey;                    // what the entries that stay show: the transcript built again when it changes
        std::string tailKey;                    // what its tail shows (the text typed, the live block): drawn alone when only it moved
        int tailAt = 0;                         // where that tail starts in the transcript
        QString typedHtml;                      // the tail above the live block: the entry being typed, the text streamed
        QString stableHtml;                     // the pictures still drawn are the ones these name
        QString pinHtml;
        std::int64_t liveSince = 0;             // the last prompt (the length of a turn not told)
        bool typing = false;                    // a text being typed: its tail drawn at every tick
        bool working = false;                   // a turn running: its live block drawn again for its spinner and times
        bool stale = false;                     // more entries wanted (its top reached): drawn again at once
        std::size_t shownEntries = 400;         // the newest entries drawn (400 more each time its top is reached)
        std::size_t olderSeen = 0;              // its entries left in the log at the last drawing (the kept line follows a load / a trim)
        std::int64_t olderAsked = 0;            // when its older entries were last asked to the core (ms)
        std::map<QString, QImage> pictures;     // the pictures of the displays (display:<entry>), given to the transcript
        std::map<QString, std::pair<std::string, std::string>> pastes; // the long pastes of its prompts (cluster-paste:<hash>): their label, their text
        std::map<std::string, std::pair<std::optional<cluster::SessionCard>, std::int64_t>> refCards; // its ::name links (lower name): their card, read again after 2 s
        cluster::SessionNames names;    // the ids and names of the sessions (s4 written: its current name shown), read again after 2 s
        std::int64_t namesAt = -10000;

        SessionView(Window* window, const std::string& sessionId, const bool compact);
        std::optional<cluster::SessionCard> sessionCard(cluster::Manager& manager, const std::string& name); // a ::name: its card (cached), none when unknown
        QString sessionLinks(cluster::Manager& manager, const std::string& text, const std::string& color, const std::string& cwd = "",
            const std::vector<std::string>& folders = {});   // a text escaped, its known ::names links (a folder given: its paths too)
        QString displayHtml(const cluster::Json& display, const std::string& key, const cluster::Style& style, const bool expanded);
        cluster::Manager* drawnBy = nullptr;  // the manager of the last update (displayHtml: the translated reports)
        void displayForm(Window* window, const std::string& displayId);    // a form of a display filled, its values sent
        void entryMenu(Window* window, QTextBrowser* from, const QPoint& at);   // right click on a message / block: Pin / Unpin
        void update(const cluster::Snapshot& s, const cluster::Style& style, cluster::Manager& manager, const bool compact, cluster::Reveal& reveal, const bool expanded);
        void transcript(const cluster::Snapshot& s, const cluster::Style& style, cluster::Manager& manager, const bool compact, cluster::Reveal& reveal, const bool expanded);
        void beat(const cluster::Snapshot& s, const cluster::Style& style, cluster::Manager& manager, const bool compact, const bool expanded); // light: no entries
        _nodiscard QString liveBlock(const cluster::Snapshot& s, const cluster::Style& style, cluster::Manager& manager, const bool compact, const bool expanded);
        void drawTail(const QString& html);     // what is after tailAt replaced
        void pinLive(void);                     // a short transcript: its live block at the bottom
};

// The terminal interface inside the window: xcluster --tty in a pty, its screen drawn (the emulator), every key
// and the mouse of a terminal given to it, resized with the window
class TermView: public QWidget {
    private:
        cluster::Vt _vt{120, 36};
        cluster::Pty _pty;
        std::thread _reader;
        std::mutex _mutex;
        std::string _pending;           // what the pty wrote, not fed yet
        std::int64_t _held = 0;         // since when (ms) the end of the pending bytes is a frame not finished, 0: none
        std::atomic<bool> _alive{true};
        QFont _font;
        int _cellW = 8;
        int _cellH = 18;
        int _pressed = -1;

        void send(const std::string& bytes);

        void fit(void);

        _nodiscard std::string mouseReport(const QMouseEvent* event, const int button, const bool release) const;

    protected:
        void paintEvent(QPaintEvent*) override;

        void keyPressEvent(QKeyEvent* event) override;

        void mousePressEvent(QMouseEvent* event) override;

        void mouseReleaseEvent(QMouseEvent* event) override;

        void mouseMoveEvent(QMouseEvent* event) override;

        void wheelEvent(QWheelEvent* event) override;

        void resizeEvent(QResizeEvent*) override
        {
            this->fit();
        }

        bool focusNextPrevChild(bool) override
        {
            return false; // Tab / Shift+Tab: keys of the terminal, never the focus chain
        }

        void focusInEvent(QFocusEvent*) override;

        void focusOutEvent(QFocusEvent*) override;

    public:
        explicit TermView(QWidget* parent);

        ~TermView() override;

        _nodiscard bool alive(void) const {return this->_alive;};
};

// The hub: the global session in the middle, the sessions around it, a graph moved (a drag, the arrows, a finger) and
// zoomed (the wheel, a / e, two fingers, + -; double click: whole); a click on a node opens its session
class HubView: public QGraphicsView {
    private:
        QGraphicsScene _scene;
        QPoint _pressed;
        std::string _pressedId;
        std::string _selected;                  // the node chosen with the keys (Tab / Shift+Tab): outlined, Enter opens it
        QGraphicsRectItem* _mark = nullptr;
        QColor _markColor;

        struct LabelSpot {
            double x = 0;
            double y = 0;
            double r = 0;
            QString title;
            QString sub;
            bool pinned = false;        // the one shown: its label first, always drawn
            QString id;                 // carried by its text (a click on it is a click on the node)
        };

        std::vector<std::pair<std::string, QRectF>> nodes_(void) const;

        void markSelected_(void);

        void step_(const int delta);

        bool pressed_(const std::string& action, const QKeyEvent* event) const;

        void zoomBy(const double factor);

    protected:
        void wheelEvent(QWheelEvent* event) override;

        void keyPressEvent(QKeyEvent* event) override;

        void mousePressEvent(QMouseEvent* event) override;

        void mouseReleaseEvent(QMouseEvent* event) override;

        void mouseDoubleClickEvent(QMouseEvent* event) override;

        void contextMenuEvent(QContextMenuEvent* event) override;

        bool event(QEvent* event) override;

    public:
        std::function<void(const std::string&)> onOpen;
        std::function<void(const std::string&)> onNode;                     // a node of the taxonomy clicked: the list filtered to it (again: cleared)
        std::function<void(const std::string&, const QPoint&)> onMenu;      // a right click: the node under it (empty: the graph)
        std::function<void(void)> onRedraw;                                 // a node folded / unfolded: drawn again
        std::function<void(void)> onClose;                                  // Escape: back to the list
        std::map<std::string, std::string> keys;                            // the keys of the settings (graph_*)
        bool ring = false;                      // the sessions around global, not the tree of the taxonomy
        bool archived = false;                  // the archived sessions greyed in the tree
        bool byTags = false;                    // a session under each of its labels, not under its primary one only
        std::string focus;                      // the tree rooted at this node (empty: global)
        std::string filter;                     // the node chosen (outlined): the list shows what is below it
        std::set<std::string> collapsed;        // the folded nodes

        explicit HubView(QWidget* parent);

        void whole(void);

        void populateRing_(const std::vector<cluster::Snapshot>& sessions, const cluster::Style& st, const std::string& active);

        void placeLabels_(const std::vector<LabelSpot>& spots, const std::vector<QRectF>& obstacles, const cluster::Style& st);

        void populateTree_(const std::vector<cluster::Snapshot>& sessions, const cluster::Style& st, const cluster::Taxonomy& taxonomy,
            const std::vector<cluster::SessionSpec>& archivedSpecs);

        std::string activeId;       // the session shown (its ring thicker), set before populate

        void populate(const std::vector<cluster::Snapshot>& sessions, const cluster::Style& st, const std::string& active, const cluster::Taxonomy& taxonomy,
            const std::vector<cluster::SessionSpec>& archivedSpecs);

        bool fitPending = true;
};

// A card of the simple mode: clicked anywhere (its buttons apart), its action
class SimpleTile: public QFrame {
    protected:
        void mouseReleaseEvent(QMouseEvent* event) override;

    public:
        std::function<void()> onClick;

        explicit SimpleTile(QWidget* parent);
};

class Window: public QMainWindow {
    public:
        cluster::App& app;
        cluster::Manager& manager;
        std::string active = GLOBAL_ID;
        std::string signature;                  // layout + session ids: the central widget is rebuilt when it changes
        std::map<std::string, SessionView*> views;
        QListWidget* list = nullptr;
        QDialog* autonomeCover = nullptr;   // the autonomous mode: its dashboard, modal over the whole application (nothing behind it reached)
        QDialog* helperDialog = nullptr;    // the helper chat (?): hidden by Esc / Close, its conversation kept
        FieldEdit* helperField = nullptr;
        QDialog* improveDialog = nullptr;   // improve the prompt: before / after, nothing sent
        QString improveSent;                // the text given to the helper model, its labels as atoms
        std::string improveId;              // its job ("": not started yet)
        std::string improveError;
        std::string improveOriginal;        // what revert gives back, of the session improveSession
        std::string improveSession;
        bool improveTranslate = false;
        bool improveWaiting = false;        // stepped aside: its doubt asked in a question popup
        QLabel* autonomeText = nullptr;
        QPushButton* autonomeQuit = nullptr;
        QPushButton* autonomeStay = nullptr;
        int autonomeStep = 0;               // 1: its second confirmation shown
        QTabBar* tabs = nullptr;
        PromptEdit* input = nullptr;
        int attaching = 0;                  // attachments being imported (attachJob): a prompt sent meanwhile waits for them
        bool sendWaiting = false;           // Enter pressed while one was imported: sent once they are in (Esc: cancelled)
        QWidget* findBar = nullptr;
        QLineEdit* findInput = nullptr;
        std::int64_t lastEscape = 0;
        QLabel* status = nullptr;
        QLabel* voiceLabel = nullptr;
        QLabel* target = nullptr;
        std::uint64_t lastVersion = 0;
        std::int64_t statusTime = 0;
        std::vector<QShortcut*> shortcuts;
        cluster::Reveal reveal;                 // the answers typed as they come
        bool working = false;                   // a turn running: drawn again twice a second (its times, its counts)
        bool progressing = false;               // a long operation: its box redrawn at every tick
        std::int64_t drawnAt = 0;               // the last full drawing (ms)
        std::int64_t beatAt = 0;                // the last drawing of the live blocks (ms)
        std::int64_t unseenAt = 0;              // the last tick of a window not seen (minimized, hidden)
        std::string drawnShown;                 // what the window showed then (session, filter, folding): changed, drawn at once
        bool expanded = false;                  // Ctrl+O: thinking and tool results in full
        bool quitDecided = false;               // the sessions running asked about once (keep them in background / stop)
        int historyAt = -1;                     // Up / Down: -1 the prompt being written, else an index of the history
        std::vector<cluster::Draft> historyList;
        std::string historySession;             // the session of that list
        std::string labelFilter;                // a node of the taxonomy chosen in the hub: the list shows what is below it (empty: all)
        // the simple mode (--simple / --ipad-kid, [ui] mode = simple): its home, the session opened on its right
        QScrollArea* simpleHome = nullptr;
        QWidget* simpleSide = nullptr;
        QLabel* simpleSideName = nullptr;
        std::string simpleKey;                  // what the home shows: drawn again only when it changes
        std::string simpleFilter;               // a chip clicked: the cards of that state only
        std::string simplePage = "general";     // the page of its settings (reopened there)
        bool simplePanel = false;               // a session opened on the right
        std::map<int, cluster::Draft> historyEdits; // the prompts left while browsing, their images and pastes (forgotten when a prompt is sent)

        bool historyStep(const int delta);

        void historyReset(void);

        void switchInstance(const std::string& name);

        void closeEvent(QCloseEvent* event) override;

        Window(cluster::App& application);

        void webAsk(void);

        void webDevices(void);

        QMessageBox* failureBox = nullptr;      // what failed of what the user did: its dialog (OK / Retry)
        std::string failureShown;

        void showFailure(void);

        QFrame* progressBox = nullptr;          // a long operation: its box over the window
        QLabel* progressLabel = nullptr;

        void showProgress(void);

        QTextBrowser* tasksView = nullptr;      // the Tasks session (list / tabs)
        HubView* hub = nullptr;                 // the graph / hub layouts
        QTreeWidget* folders = nullptr;         // the tree layout: the sessions by project folder
        QScrollArea* gridArea = nullptr;        // the grid layout: its cells (scrolled when they do not fit)
        int gridColumns = 1;
        std::string listShown;                  // the session shown (and the height) the list last scrolled to
        std::string gridShown;                  // the one the grid last scrolled to
        int listWidth = 0;                      // the width the rows of the list were elided to
        int settingsTab = 0;                    // the tab the settings were left on (reopened there)
        QLabel* hubNote = nullptr;              // its notes at the bottom (no sub-session, the keys)
        std::string tasksShownHtml;

        QTextBrowser* makeTasksView(QWidget* parent);

        void pluginsDialog(const std::string& open = "");

        void jobDialog(const std::string& id);

        bool eventFilter(QObject* watched, QEvent* event) override;

        void showTasks(void);

        void fillTasks(QTextBrowser* browser);

        QLabel* brand = nullptr;                // the top bar: its face and the name
        QLabel* webLabel = nullptr;             // the web access under it

        void webLink(const QString& link);
        bool webAsking = false;
        std::set<std::string> webAsked;

        void showFace(void);

        std::string faceShown;

        _nodiscard const cluster::Style& theme(void) const;

        void applyStyle(void);

        void bindKeys(void);

        void openProgram(const std::string& command);

        void vision(const cluster::ActionResult& result);

        void openHelper(const std::string& question);

        void askHelper(const std::string& text);

        // the prompt replaced, one step of undo (Ctrl+Z: the former back); its blocks and pictures kept (their atoms)
        void improveSet(const std::string& raw);

        // the button, Alt+I, the palette, /improve: of the text given, else of the field
        void improveStart(const std::string& given);

        void improveRevert(void);

        // /improve [en] [text] | revert | show typed in the field: handled here, never sent
        _nodiscard bool improveTyped(void);

        void improveAsk(const std::string& text, const bool translate);

        void improveShow(void);

        void info(const std::string& text, const std::function<void(const QUrl&, QDialog&)>& onLink = {});

        void pasted(const std::string& label, const std::string& text);

        void message(const std::string& given, const bool error);

        void run(const cluster::Action& action, const std::string& value);

        void confirmDelete(const std::string& id);

        void runAction(const std::string& id, const std::string& value);

        void hubMenu(const std::string& node, const QPoint& at);

        void sessionMenu(const std::string& id, const QPoint& where);

        void choose(const cluster::Action& action);

        bool askAction(const cluster::ActionPopup& popup, const std::string& input, const bool password, std::string& value);

        void newSession(void);

        void openRestore(void);

        void moveDir(const int dx, const int dy);

        bool gridKey(const QKeyEvent* event);

        bool gridOpen(void);

        void palette(const QString& initial = QString());

        _nodiscard bool confirmDangers(const std::map<std::pair<std::string, std::string>, std::pair<cluster::Setting, std::string>>& changes, QWidget* parent);

        void openDocs(const std::string& screen);

        void settings(const std::string& focus = "", const bool search = false);

        void move(const int delta);

        void shortcut(const std::string& action);

        void escape(void);

        bool takeBackUp(void);

        void find(const bool older);

        void rewind(const bool sent = false);

        void modeTarget(void);

        void attached(const bool ok);

        void send(void);

        /* the simple mode */
        void simpleOpen(const std::string& id);

        void simpleClose(void);

        void simpleHint(void);

        void refreshSimple(void);

        // a row of choices (one checked), its value given to change
        QWidget* simpleSeg(QWidget* parent, const std::vector<std::pair<std::string, std::string>>& options, const std::string& value,
            const std::function<void(const std::string&)>& change);

        void simpleSettings(void);

        void simpleStats(void);

        void simpleNewTask(void);

        void rebuild(void);

        void autonomeShow(const std::vector<cluster::Snapshot>& sessions);

        void refresh(const bool force);

        void animate(void);                     // between two drawings: only what moves

        std::uint64_t focusSeen = 0;            // last ui_focus applied
        std::string notedActive;                // the session shown last told to the core
        std::uint64_t raiseSeen = 0;            // last notification clicked
        cluster::Worker worker;                 // the sends / commands, in their order, out of the window thread
        QDialog* scanDialog = nullptr;          // the progress of the map of this computer
        QProgressBar* scanBar = nullptr;
        QLabel* scanText = nullptr;

        void scanProgress(void);

        void askMachine(const int startup);

        void settingAction(const std::string& key);
        std::string styleSeen;
        std::set<std::string> asked;        // the questions of the agents opened once (declined: not again)
        bool asking = false;                // a question dialog is open
        QDialog* askDialog = nullptr;       // that dialog (not modal: the window behind stays usable)
        std::string askLater;               // the question put aside (Later, the question key): shown again once its session is left and shown again
        std::string askLaterOn;             // the session shown when it was put aside
        std::map<std::string, std::string> askTyped;   // written in its chat / to its session, not sent: back with its popup (by request and field)

        _nodiscard bool askShownHere(const cluster::Ask& ask) const;

        _nodiscard std::string questionKey(void) const;

        void askBack(void);

        static int askRun(QDialog& dialog, bool& quitting);
        std::uint64_t machineSeen = 0;      // the map of this computer asked by the global session (its question shown)

        void askCheck(void);

        std::string askCwd = "~";               // the folder of the session asking: where the relative paths of its questions start

        QString askHtml(const std::string& text);

        void askLink(const QString& link);

        std::optional<QString> fieldDialog(QWidget* parent, const QString& title, const QString& label, const QString& text, const std::string& who);

        void askQuestions(const cluster::Ask& ask);
        cluster::InterruptMemory interruptMemory;    // Ctrl+C / Esc: the voice prompt just dropped, "again to quit" asked

        QMessageBox* linkBox = nullptr;   // the core lost: Reconnecting (Retry now / Quit), closed once it is back
        std::string upgradeAsked;         // the newer version already offered in this window

        void showUpgrade(void);

        void showLink(void);

        void tick(void);
};

_cold QImage chart_(const cluster::Json& d, const cluster::Style& st);

constexpr int PICTURE_MAX = 2000;               // a heatmap drawn here, its pixels each way
constexpr std::size_t TIMELINE_TASKS = 300;     // a timeline drawn here, its tasks

_cold QImage timeline_(const cluster::Json& d, const cluster::Style& st);

_cold QImage heatmap_(const cluster::Json& d, const cluster::Style& st);

// The colour of a tone of the shared views (vision, background work)
_cold _nodiscard const std::string& tone_colour_(const cluster::Style& st, const std::string& tone);

/* the agents and shells of a session: the ones it runs itself (its Agent tool, its commands in the background) */
_cold std::string agent_time_(const cluster::SubAgent& a);

_cold inline std::string agent_state_(const cluster::SubAgent& a)
{
    return a.stopping ? "stopping…" : a.status == "running" ? "● running" : a.status == "done" ? "✓ done" : a.status == "failed" ? "✗ failed" : "■ stopped";
}

_cold void agent_stop_(Window* window, QWidget* parent, const std::string& session, const cluster::SubAgent& a);

_cold void agent_window_(Window* window, const std::string& session, const std::string& task);

_cold void agents_dialog_(Window* window, const std::string& session);

} // namespace end
#endif /* GUIUI_H */
