/**************************************************************\
Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file Manager-Stall.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/Manager.hpp"
#include "cluster/session/Display.hpp"
#include "cluster/base/Tools.hpp"
#include <cstdlib>

namespace {

// XCLUSTER_TEST_STALL_MS: the limit of the tests, in ms
std::int64_t stall_limit(const int minutes)
{
    const char* test = std::getenv("XCLUSTER_TEST_STALL_MS");

    if (minutes <= 0) return 0;
    return test != nullptr ? std::atoll(test) : static_cast<std::int64_t>(minutes) * 60000;
}

}

_cold void cluster::Manager::stallTick_(void)
{
    // prompts waiting behind a turn without a sign of life: why it holds, one recovery, never a loop, nothing running cut
    static std::int64_t checked = 0;
    const std::int64_t limit = stall_limit(this->config().stallMinutes);
    if (limit <= 0 || cluster::now_ms() - checked < 500) return;
    checked = cluster::now_ms();

    for (const cluster::Snapshot& snap: this->listLight(true)) {
        if (snap.queued <= 0 || (snap.state != cluster::State::Working && snap.state != cluster::State::Waiting)) continue;
        const std::string id = snap.spec.id;
        try {
            const std::shared_ptr<cluster::Session> session = this->get_(id);
            const std::optional<cluster::Stall> stall = session->stalled(limit);
            if (!stall) continue;

            std::string reason;
            std::string done;
            bool recovered = false;
            switch (stall->kind) {
                case cluster::Stall::Kind::Question:
                    reason = "it waits for your answer";
                    if (!stall->again && !stall->requests.empty()) {
                        for (const std::string& request: stall->requests) (void)this->askLater(id, request);
                        done = "put on later, in the pending list: answer when you want, the messages go on";
                        recovered = true;
                    } else done = "answer it, or put it on later";
                    break;
                case cluster::Stall::Kind::Compacting:
                    reason = "its context is being compacted";
                    done = "never cut: the messages go once it is over";
                    break;
                case cluster::Stall::Kind::Tool:
                    reason = "a tool is running" + (stall->tool.empty() ? std::string() : " (" + stall->tool + ")");
                    done = "never cut: Esc interrupts it, the messages go next";
                    break;
                case cluster::Stall::Kind::Silent:
                    reason = "the provider is silent";
                    if (!stall->again) {
                        session->unstall("<xcluster-interrupt>xcluster interrupted your last turn: nothing was heard from you for " + cluster::took(stall->forMs)
                            + " while messages waited; not a refusal. Read this message and go on (continue the work unless it changes it).</xcluster-interrupt>");
                        done = "interrupted once, the next message sent";
                        recovered = true;
                    } else done = "already interrupted once: /kill-session stops its agent by force";
                    break;
            }

            const std::string text = "no progress for " + cluster::took(stall->forMs) + ", " + std::to_string(snap.queued) + " waiting - " + reason + ": " + done;
            session->stallSaid(text, recovered);
            this->notice_(id, snap.spec.name + ": " + text, true);
            bool away = false; // the autonomous mode: only its own notifications reach the user
            {
                std::lock_guard<std::mutex> lock(this->_mutex);
                away = this->_autonome.is_object() && this->_autonome.value("on", false);
            }
            (void)this->notify({id, snap.spec.name + " is blocked", text, cluster::Face::Attentive, true, "message-new-instant"}, away ? "autonome" : "question");
        } catch (const utils::exception::IException& e) {
            cluster::debug("stall", id + ": " + e.what());
        }
    }
}
