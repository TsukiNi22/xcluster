"""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  30/12/2026 by Tsukini

File Name:
##  patch_ftxui.py

File Description:
##  Patch the fetched FTXUI (v6.1.9): its animation thread posts a task
##  every 15 ms even when nothing moves, which wakes the main loop 66 times
##  a second while idle. It now sleeps until a frame is asked for.
##  Run by FetchContent in the source directory of FTXUI.
"""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""""

##### Import #####
from pathlib import Path
from sys import exit, stderr

##### Constant #####
SOURCE = Path("src/ftxui/component/screen_interactive.cpp")
MARKER = "g_animation_wanted"

# (text of FTXUI, its replacement), each found exactly once
CHANGES: list[tuple[str, str]] = [
    ("#include <chrono>",
     "#include <condition_variable>  // xcluster: patch_ftxui.py\n#include <mutex>\n#include <chrono>"),
    ("""void AnimationListener(std::atomic<bool>* quit, Sender<Task> out) {
  // Animation at around 60fps.
  const auto time_delta = std::chrono::milliseconds(15);
  while (!*quit) {
    out->Send(AnimationTask());
""",
     """// xcluster: a frame asked for wakes the animation thread
std::atomic<bool> g_animation_wanted = false;  // NOLINT
std::mutex g_animation_mutex;                  // NOLINT
std::condition_variable g_animation_cv;        // NOLINT

// One task at its start (the first frame), then one per frame asked for, or for a signal waiting for the main loop (looked at
// every 50 ms at least): nothing wakes the main loop of an idle screen.
void AnimationListener(std::atomic<bool>* quit, Sender<Task> out) {
  // Animation at around 60fps.
  const auto time_delta = std::chrono::milliseconds(15);
  bool first = true;
  while (!*quit) {
    bool signal = g_signal_exit_count != 0;
#if !defined(_WIN32)
    signal = signal || g_signal_stop_count != 0 || g_signal_resize_count != 0;
#endif
    if (!first && !signal) {
      std::unique_lock<std::mutex> lock(g_animation_mutex);
      if (!g_animation_cv.wait_for(lock, std::chrono::milliseconds(50), [] { return g_animation_wanted.load(); })) {
        continue;
      }
    }
    first = false;
    g_animation_wanted = false;
    out->Send(AnimationTask());
"""),
    ("""  animation_requested_ = true;
  auto now = animation::Clock::now();
""",
     """  animation_requested_ = true;
  {
    const std::lock_guard<std::mutex> lock(g_animation_mutex);
    g_animation_wanted = true;
  }
  g_animation_cv.notify_one();
  auto now = animation::Clock::now();
"""),
]

##### Main #####
def main() -> int:
    text = SOURCE.read_text(encoding="utf-8")
    if MARKER in text:
        return 0
    for old, new in CHANGES:
        if text.count(old) != 1:
            stderr.write(f"patch_ftxui.py: not found once in {SOURCE} (another FTXUI version?): {old.splitlines()[0]}\n")
            return 84
        text = text.replace(old, new)
    SOURCE.write_text(text, encoding="utf-8")
    return 0

if __name__ == "__main__":
    exit(main())
