/**************************************************************\
Edition:
##  @date 13/10/2026 by @author Tsukini

File Name:
##  @file AskingShared.hpp

File Description:
##  A question asked: what its .cpp files share (private)
\**************************************************************/

#ifndef ASKINGSHARED_H
    #define ASKINGSHARED_H
    #define _Exception
    #define _Attribute
    #include <utils/utils.hpp>
    #include "cluster/voice/Vocabulary.hpp"
    #include "cluster/manager/Manager.hpp"
    #include "cluster/session/Display.hpp"
    #include "cluster/ask/Asking.hpp"
    #include "cluster/base/Tools.hpp"
    #include "cluster/base/Paths.hpp"
    #include <functional>
    #include <algorithm>
    #include <chrono>
    #include <thread>
    #include <regex>
    #include <map>

namespace cluster::asking_detail { // namespace start

/* tools */
// the question shown (its index past the last one: the review page, or a malformed ask): an empty object, never a null read
_cold const cluster::Json& question_at_(const cluster::Json& questions, const int index);

_cold std::string shown_text_(const cluster::Json& value);

_cold cluster::Json question_shaped_(const cluster::Json& given);

_cold int number_(const std::string& key);

_cold bool is_(const std::string& key, const std::vector<std::string>& words);

_cold void restore_(cluster::Ask& a);

_cold void enter_(cluster::Ask& a, const cluster::AskCategory& category);

_cold void menu_(cluster::Ask& a, const int row);

_cold bool next_category_(cluster::Ask& a, const std::vector<cluster::AskCategory>& categories);

_cold std::string answer_of_(const cluster::Json& q, const int cursor, const std::set<int>& picked, const std::string& other);

_cold cluster::Json notes_json_(const cluster::Ask& a);

_cold void notes_read_(cluster::Ask& a, const cluster::Json& notes);

_cold std::string fill_(cluster::Ask& a, const cluster::Json& fill, const bool apply);

_cold void keep_typed_(cluster::Ask& a);

_cold void record_(cluster::Ask& a);

} // namespace end
#endif /* ASKINGSHARED_H */
