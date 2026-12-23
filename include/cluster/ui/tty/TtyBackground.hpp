/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file TtyBackground.hpp

File Description:
##  The background work of a session in the terminal: its page by kind, the choice, the folded ones, the stop asked
\**************************************************************/

#ifndef TTYBACKGROUND_H
    #define TTYBACKGROUND_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                  // _cold, _nodiscard

    /* cluster */
    #include "cluster/ui/tty/TtyGraph.hpp"      // cluster::GraphColors
    #include "../Background.hpp"                // cluster::background_layout, cluster::VisionCard, cluster::Json

    /* type */
    #include <ftxui/component/event.hpp>        // ftxui::Event
    #include <ftxui/component/mouse.hpp>        // ftxui::Mouse
    #include <ftxui/dom/elements.hpp>           // ftxui::Element
    #include <ftxui/screen/box.hpp>             // ftxui::Box
    #include <functional>                       // std::function
    #include <cstddef>                          // std::size_t
    #include <string>                           // std::string
    #include <vector>                           // std::vector

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* CLASS */

class BackgroundView {
    private:
        cluster::Json _data = cluster::Json::object();
        cluster::Json _rows = cluster::Json::array();   // what can be chosen (cluster::background_rows)
        std::vector<std::string> _open;                 // the sections whose done ones are shown
        std::vector<cluster::VisionCard> _cards;        // of the last drawing: what clicks reach
        ftxui::Box _box{0, 0, 0, 0};                    // the body on the screen
        std::string _chosen;                            // key of the row chosen, kept across the updates
        std::size_t _selected = 0;
        std::string _detail;                            // key of the wake-up whose page is shown
        std::string _stop;                              // key of the one whose stop is asked
        int _scroll = 0;
        int _body = 20;                                 // lines of the body
        bool _follow = true;                            // the next drawing brings the choice in view

        // ---------- Pre-Function -------- //
        _nodiscard const cluster::Json* row_(const std::string& key) const;
        void rows_(void);                               // read again, the choice kept on its row
        void choose_(const int way);                    // that many rows further
        void enter_(void);
        void askStop_(void);

    public:
        enum class Result {Ignored, Handled, Close};

        std::function<void(const cluster::Json&)> onOpen;   // Enter on an agent, a shell, a monitor, a heavy job
        std::function<void(const cluster::Json&)> onStop;   // its stop confirmed
        std::function<void(const std::string&)> onSay;      // a word to the user

        // ---------- Pre-Function -------- //
        // The work shown (cluster::background_collect)
        void setData(cluster::Json data);

        // Back to the first row, the done ones folded
        void open(void);

        _nodiscard ftxui::Element render(const int width, const int height, const cluster::GraphColors& colors);

        // ↑↓ PgUp PgDn Home End choose, Enter details (a done line: shows them), s stop (y / n), Esc back / close
        _nodiscard cluster::BackgroundView::Result key(const ftxui::Event& event);

        // A click chooses, a second one opens; the wheel scrolls; the right button goes back
        _nodiscard cluster::BackgroundView::Result mouse(const ftxui::Mouse& mouse);

        // ---------- Function ---------- //
        _nodiscard inline const std::string& chosen(void) const {return this->_chosen;};
        _nodiscard inline bool asking(void) const               {return !this->_stop.empty();};
};
} // namespace end

#endif /* TTYBACKGROUND_H */
