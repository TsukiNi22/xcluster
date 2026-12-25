/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Field.hpp

File Description:
##  Reading a list or an object of a JSON that may not hold it
\**************************************************************/

#ifndef FIELD_H
    #define FIELD_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* json */
    #include "cluster/base/Types.hpp"   // cluster::Json, _nodiscard

    /* used */
    #include <algorithm>                // std::all_of

namespace cluster { // namespace start
//----------------------------------------------------------------//
/* FUNCTION */

// data received, without its nulls: a member that is null is left out (its default then applies), a null entry of a list
// of objects is an empty object, of a list of strings is left out, of a list of numbers is kept (a hole of a graph)
_nodiscard inline cluster::Json json_clean(cluster::Json data)
{
    if (data.is_object()) {
        for (cluster::Json::iterator it = data.begin(); it != data.end();) {
            if (it->is_null()) {
                it = data.erase(it);
                continue;
            }
            if (it->is_structured()) *it = cluster::json_clean(std::move(*it));
            ++it;
        }
    } else if (data.is_array()) {
        const bool objects = std::all_of(data.begin(), data.end(), [](const cluster::Json& v) {return v.is_null() || v.is_object();});
        const bool strings = std::all_of(data.begin(), data.end(), [](const cluster::Json& v) {return v.is_null() || v.is_string();});
        cluster::Json list = cluster::Json::array();
        for (cluster::Json& v: data) {
            if (v.is_null() && !objects && strings) continue;
            if (v.is_null() && objects) list.push_back(cluster::Json::object());
            else list.push_back(v.is_structured() ? cluster::json_clean(std::move(v)) : std::move(v));
        }
        return list;
    }
    return data;
}

// The only reading of a list / an object of a JSON that is drawn: never an exception on what is not there. from not an object, the key missing,
// null or not of the kind of the fallback: the fallback. A null among the objects of a list: an empty object (the others keep their place).
// A null fallback: the value taken whatever its kind
_nodiscard inline cluster::Json json_field(const cluster::Json& from, const char* key, const cluster::Json& fallback)
{
    if (!from.is_object()) return fallback;
    const cluster::Json::const_iterator it = from.find(key);
    if (it == from.end() || it->is_null() || (fallback.is_object() && !it->is_object()) || (fallback.is_array() && !it->is_array())) return fallback;
    cluster::Json value = *it;
    if (value.is_array() && std::all_of(value.begin(), value.end(), [](const cluster::Json& v) {return v.is_null() || v.is_object();}))
        for (cluster::Json& v: value)
            if (v.is_null()) v = cluster::Json::object();
    return value;
}
} // namespace end

#endif /* FIELD_H */
