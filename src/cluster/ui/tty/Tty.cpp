/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Tty.cpp

File Description:
##  ftxui::Terminal front-end (FTXUI): its entry
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/app/TtyUi.hpp"

/* entry */
_cold int cluster::run_tty(cluster::App& app)
{
    // a crash or an abort never leaves the terminal of the user reporting the mouse (its shell full of escape codes)
    cluster::tty_ui::terminal_fatal_install_();
    std::set_terminate([]() {
        cluster::tty_ui::terminal_reset_();
        std::abort();
    });
    cluster::tty_ui::TtyUi ui(app);
    return ui.run();
}
