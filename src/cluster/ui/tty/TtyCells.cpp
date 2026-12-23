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
##  @file TtyCells.cpp

File Description:
##  A page placed in cells drawn in the terminal with the theme
\**************************************************************/

#include "cluster/ui/tty/TtyCells.hpp"

//----------------------------------------------------------------//
/* FUNCTION */

_cold ftxui::Color cluster::tone_color(const cluster::VisionTone tone, const cluster::GraphColors& colors)
{
    switch (tone) {
        case cluster::VisionTone::Muted: return colors.muted;
        case cluster::VisionTone::Accent: return colors.accent;
        case cluster::VisionTone::Ok: return colors.ok;
        case cluster::VisionTone::Warn: return colors.warn;
        case cluster::VisionTone::Error: return colors.error;
        case cluster::VisionTone::Busy: return colors.busy;
        case cluster::VisionTone::Text: break;
    }
    return colors.text;
}

_cold ftxui::Element cluster::cells_row(const cluster::VisionLine& line, const cluster::GraphColors& colors)
{
    ftxui::Elements spans = {ftxui::text(" ")};
    for (const cluster::VisionSpan& span: line) {
        ftxui::Element shown = ftxui::text(span.text) | ftxui::color(cluster::tone_color(span.tone, colors));
        spans.push_back(span.bold ? shown | ftxui::bold : shown);
    }
    return ftxui::hbox(std::move(spans));
}
