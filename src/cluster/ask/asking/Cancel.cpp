/**************************************************************\
Edition:
##  @date 23/12/2026 by @author Tsukini

File Name:
##  @file Cancel.cpp

File Description:
##  A question asked: the request under way from its popup
##  cancelled (chat, told, free text read, given to the global)
\**************************************************************/

#define _Exception
#define _Attribute
#include <utils/utils.hpp>
#include "cluster/manager/Manager.hpp"
#include "cluster/ask/Asking.hpp"
#include "cluster/base/Tools.hpp"
#include <iterator>
#include <utility>

// its last message of that role taken out of the chat: what the user typed, given back to the input line
_cold static std::string taken_back_(cluster::Ask& ask, const std::string& role)
{
    for (auto it = ask.chat.rbegin(); it != ask.chat.rend(); ++it) {
        if (it->first != role) continue;
        const std::string text = it->second;
        ask.chat.erase(std::next(it).base());
        return text;
    }
    return "";
}

_cold cluster::Json cluster::Asking::cancel(const std::string& what)
{
    const cluster::Json nothing = {{"done", ""}, {"what", ""}, {"text", ""}};
    if (this->_manager.replica()) {
        this->flush_();
        try {
            const cluster::Json r = this->_manager.call({{"cmd", "ask"}, {"action", "cancel"}, {"what", what}});
            return r.is_object() ? r : nothing;
        } catch (const utils::exception::IException& e) {
            return {{"done", e.info()}, {"what", ""}, {"text", ""}};
        }
    }

    // the popup back as before the request at once: the questions, the answers given, what was typed; a model call made for it stopped, a
    // message not read yet taken out of the queue, one read already told as cancelled between two steps - the turn of no session stopped
    std::string which;
    std::string typed;
    std::string session; // the session the request went to
    std::string requestId;
    std::string name;
    {
        std::lock_guard<std::mutex> lock(this->_mutex);
        if (!this->_ask) return nothing;
        cluster::Ask& a = *this->_ask;
        which = what.empty() ? cluster::ask_cancellable(a) : what;
        requestId = a.requestId;
        name = a.name;
        if (which == "chat" && a.chatting) {
            if (a.chatAbort) a.chatAbort->stop();
            ++a.chatTurn; // its answer, if it still comes: dropped
            a.chatting = false;
            a.chatTokens = 0;
            typed = taken_back_(a, "user");
        } else if (which == "tell" && a.telling) {
            a.telling = false;
            session = a.session;
            typed = taken_back_(a, "told");
        } else if (which == "read" && !a.reading.empty()) {
            session = std::exchange(a.reading, {});
            this->_toRead = {}; // not sent yet: never
            typed = a.readText;
        } else if (which == "global" && a.global) {
            a.global = false;
            session = GLOBAL_ID;
            this->_cancelled.insert(requestId);
        } else {
            return nothing;
        }
        a.chat.emplace_back("xcluster", "request cancelled: the questions as they were");
        ++this->_version;
    }
    if (!session.empty()) {
        const std::string note = which == "global"
            ? "[xcluster: the user cancelled what they asked you about the questions of " + name + " (request_id \"" + requestId + "\"): do not answer them; go on with the rest of your work]"
            : "[xcluster: the user cancelled what they last asked you about their question popup (id " + requestId + "): drop it, the questions stand, wait for the answers"
                + (which == "tell" ? " (call ask again with update: \"" + requestId + "\" and the same questions)" : std::string()) + "]";
        this->_manager.askWithdraw(session, requestId, note);
    }
    return {{"done", "request cancelled"}, {"what", which}, {"text", typed}};
}

_cold bool cluster::Asking::cancelledGlobal(const std::string& requestId) const
{
    std::lock_guard<std::mutex> lock(this->_mutex);
    return this->_cancelled.contains(requestId);
}
