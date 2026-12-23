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
##  @file TtyVision.hpp

File Description:
##  The vision view in the terminal: the page of the projects drawn with the theme, its choice, its details, its keys and mouse
\**************************************************************/

#ifndef TTYVISION_H
    #define TTYVISION_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                  // _cold, _nodiscard

    /* cluster */
    #include "cluster/ui/tty/TtyGraph.hpp"      // cluster::GraphColors
    #include "../Vision.hpp"                    // cluster::VisionPage, cluster::VisionCard, cluster::Json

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

class VisionView {
    public: // xstyle: ignore CPP-ACCESS-ORDER (the private declarations use these types)
        enum class Result {Ignored, Handled, Close};
        enum class Shown {Cards, Details, Timeline};

    private:
        cluster::Json _data = cluster::Json::object();
        std::vector<cluster::VisionCard> _cards;   // of the last drawing: what arrows and clicks reach
        ftxui::Box _box{0, 0, 0, 0};              // the body on the screen
        cluster::VisionView::Shown _shown = cluster::VisionView::Shown::Cards;
        std::size_t _project = 0;
        std::size_t _session = 0;                 // of the details
        int _scroll = 0;
        int _body = 20;                           // lines of the body
        bool _follow = true;                      // the next drawing brings the choice in view

        // ---------- Pre-Function -------- //
        void choose_(const std::size_t index);
        void vertical_(const int way);            // the card above (-1) or under (1) the chosen one
        _nodiscard cluster::VisionView::Result enter_(void);
        _nodiscard cluster::VisionView::Result back_(void);

        // ------------ Function ---------- //
        _nodiscard inline std::size_t projects_(void) const {return this->_data.contains("projects") ? this->_data["projects"].size() : 0;};
        _nodiscard inline std::size_t sessions_(void) const {return this->_project < this->projects_() ? this->_data["projects"][this->_project].value("sessions", cluster::Json::array()).size() : 0;}; // of the project shown

    public:
        std::function<void(const std::string&)> onOpen; // a session gone to (from the details)

        // ---------- Pre-Function -------- //
        // The projects shown (cluster::vision_data), the choice kept on its project
        void setData(cluster::Json data);

        // Back to the first card
        void open(void);

        _nodiscard ftxui::Element render(const int width, const int height, const cluster::GraphColors& colors);

        // ←↑↓→ the cards (the sessions in the details), Enter the details then the session, Esc back / close, PgUp PgDn Home End, t the time axis
        _nodiscard cluster::VisionView::Result key(const ftxui::Event& event);

        // A click chooses, a second one opens; the wheel scrolls; the right button goes back
        _nodiscard cluster::VisionView::Result mouse(const ftxui::Mouse& mouse);

        // ---------- Function ---------- //
        _nodiscard inline std::size_t selected(void) const             {return this->_project;};
        _nodiscard inline cluster::VisionView::Shown shown(void) const {return this->_shown;};
};
} // namespace end

#endif /* TTYVISION_H */
