/**************************************************************\
Edition:
##  @date 05/12/2026 by @author Tsukini

File Name:
##  @file Manager-Review.cpp

File Description:
##  The cross review of the sessions ([policy] cross_review): the changes of a session read by an agent of another provider, in a
##  session of its own (a one-shot task), its answer told to the session reviewed; on demand (review_request) or after each turn
##  that changed its git repository (auto)
\**************************************************************/

/* utils */
#define _Exception
#define _Attribute
#include <utils/utils.hpp>                      // _cold, utils::exception::*

/* project */
#include "cluster/manager/Manager.hpp"          // cluster::Manager
#include "cluster/manager/Policy.hpp"           // cluster::policy_role
#include "cluster/base/Tools.hpp"               // cluster::capture, cluster::guarded

/* type */
#include <functional>                           // std::hash
#include <optional>                             // std::optional
#include <string>                               // std::string

/* tools */
_cold static std::string fingerprint_(const std::string& cwd)
{
    // what the repository of a folder is now: its commit, its changed files and their content ("" not a repository)
    const cluster::Captured head = cluster::capture({"git", "-C", cwd, "rev-parse", "HEAD"}, "", 10);
    if (head.code != 0) return "";
    const cluster::Captured status = cluster::capture({"git", "-C", cwd, "status", "--porcelain=v1", "-uall"}, "", 10);
    const cluster::Captured diff = cluster::capture({"git", "-C", cwd, "diff", "HEAD"}, "", 20);
    return head.out + "|" + std::to_string(std::hash<std::string>{}(status.out)) + "|" + std::to_string(std::hash<std::string>{}(diff.out));
}

/* review */
_cold std::string cluster::Manager::reviewRequest(const std::string& id, const std::string& focus, const std::string& backend)
{
    // the reviewer: asked, else [policy] review_with, else the review role, else an agent of another provider than the session's
    if (this->config().policy.crossReview == "off")
        throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "the cross review is off ([policy] cross_review in the settings): tell the user");
    const std::optional<cluster::Snapshot> snap = this->snapshot(id);
    if (!snap || snap->spec.global) throw utils::exception::ErrorException(utils::exception::InternalCode::UnknownId, "no sub-session '" + id + "' to review");
    if (snap->spec.role == "review") throw utils::exception::ErrorException(utils::exception::InternalCode::InvalidAction, "a review is never reviewed");
    std::string reviewer = backend.empty() ? this->config().policy.reviewWith : backend;
    if (reviewer.empty()) reviewer = cluster::policy_role(this->config(), "review");
    if (reviewer.empty()) reviewer = this->vendorOf(snap->spec.backend) == "anthropic" && cluster::has_command(this->config().command("codex")) ? "codex" : "anthropic";
    std::string asked; // its last prompt (what its changes are for)
    for (auto it = snap->entries.rbegin(); it != snap->entries.rend() && asked.empty(); ++it)
        if (it->kind == cluster::EntryKind::User) asked = cluster::one_line(it->text, 400);
    const std::string prompt = "[cross review] Review the changes another agent (" + snap->spec.backend + ", session " + snap->spec.name + ") made in this repository"
        + (asked.empty() ? std::string() : " - it was asked: \"" + asked + "\"") + ". Look at `git status`, `git diff HEAD` and its last commits (`git log -3 --stat`); read "
        "what you need around them. Do NOT edit, create or delete any file, run no build that writes outside a temporary folder. "
        + (focus.empty() ? std::string() : "Look first at: " + focus + ". ") + "Answer compactly: the real problems only (bugs, regressions, missing cases, security, "
        "a test that does not test), each with file:line and the fix, the worst first; \"no problem found\" when there is none.";
    return this->addTaskJson({{"prompt", prompt}, {"review", reviewer}, {"spawn", {{"cwd", snap->spec.cwd}, {"name", "review-" + snap->spec.name}, {"backend", reviewer},
        {"one_shot", true}}}}, id);
}

_cold void cluster::Manager::reviewBaseline_(const cluster::SessionSpec& spec)
{
    if (spec.global || spec.role == "review" || !spec.lead.empty()) return;
    const std::string start = fingerprint_(spec.cwd);
    std::lock_guard<std::mutex> lock(this->_mutex);
    this->_fingerprints[spec.id] = start;
}

_cold void cluster::Manager::reviewAuto_(const std::string& id)
{
    // after a turn: its repository compared with the one of its last turn (in the background: git), a change reviewed
    const std::optional<cluster::Snapshot> snap = this->snapshot(id);
    if (!snap || snap->spec.global || snap->spec.role == "review" || !snap->spec.lead.empty()) return; // a reviewer, a sub-global: never
    const std::string cwd = snap->spec.cwd;
    cluster::guarded([this, id, cwd]() {
        const std::string now = fingerprint_(cwd);
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(this->_mutex);
            const auto it = this->_fingerprints.find(id);
            changed = it != this->_fingerprints.end() && !now.empty() && it->second != now && !this->_reviewSkip.contains(id);
            this->_reviewSkip.erase(id);
            this->_fingerprints[id] = now;
        }
        if (!changed) return; // its first turn seen here (the state kept to compare), nothing changed, or its fixes after a review
        try {
            const std::string task = this->reviewRequest(id, "", "");
            this->notice_(id, "cross review: its changes read by another agent (task " + task + ")");
        } catch (const utils::exception::IException& e) {
            this->notice_(id, std::string("cross review not started: ") + e.info(), true);
        }
    }).detach();
}
