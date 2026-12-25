/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file json_field.cpp

File Description:
##  Data with nulls: the safe reading and cleaning of a JSON, then every field of what is drawn set to null, one at a time
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyBackground.hpp"
#include "cluster/ui/tty/TtyVision.hpp"
#include "cluster/ui/Background.hpp"
#include "cluster/base/Field.hpp"
#include "cluster/ui/Vision.hpp"
#include <ftxui/screen/screen.hpp>
#include <ftxui/dom/node.hpp>
#include <functional>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

//----------------------------------------------------------------//
/* FUNCTION */

static int failed = 0;

static void expect(const bool ok, const std::string& what)
{
    if (ok) return;
    std::cerr << "field: " << what << std::endl;
    ++failed;
}

static void reading_(void)
{
    const cluster::Json array = cluster::Json::array(), object = cluster::Json::object();
    expect(cluster::json_field(cluster::Json(), "k", array) == array, "from null: the fallback");
    expect(cluster::json_field(cluster::Json("text"), "k", object) == object, "from a string: the fallback");
    expect(cluster::json_field(object, "k", array) == array, "key missing");
    expect(cluster::json_field({{"k", nullptr}}, "k", array) == array, "null list");
    expect(cluster::json_field({{"k", nullptr}}, "k", object) == object, "null object");
    expect(cluster::json_field({{"k", nullptr}}, "k", cluster::Json()).is_null(), "null, null fallback");
    expect(cluster::json_field({{"k", 4}}, "k", array) == array, "not a list");
    expect(cluster::json_field({{"k", array}}, "k", object) == object, "not an object");
    expect(cluster::json_field({{"k", {nullptr, {{"a", 1}}}}}, "k", array) == cluster::Json::array({object, {{"a", 1}}}), "a null among objects");
    expect(cluster::json_field({{"k", {1, nullptr, 2}}}, "k", array) == cluster::Json::array({1, nullptr, 2}), "a hole among numbers");
}

static void cleaning_(void)
{
    expect(cluster::json_clean(cluster::Json()).is_null(), "null stays null");
    expect(cluster::json_clean({{"a", nullptr}, {"b", {{"c", nullptr}}}}) == cluster::Json({{"b", cluster::Json::object()}}), "null members left out");
    expect(cluster::json_clean(cluster::Json::array({nullptr, {{"a", nullptr}}})) == cluster::Json::array({cluster::Json::object(), cluster::Json::object()}), "list of objects");
    expect(cluster::json_clean(cluster::Json::array({"a", nullptr})) == cluster::Json::array({"a"}), "list of strings");
    expect(cluster::json_clean(cluster::Json::array({1, nullptr})) == cluster::Json::array({1, nullptr}), "list of numbers");
}

static void pointers_(const cluster::Json& data, const cluster::Json::json_pointer& at, std::vector<cluster::Json::json_pointer>& out)
{
    if (data.is_object()) {
        for (const auto& [key, value]: data.items()) {
            out.push_back(at / key);
            pointers_(value, at / key, out);
        }
    } else if (data.is_array()) {
        for (std::size_t i = 0; i < data.size(); ++i) {
            out.push_back(at / i);
            pointers_(data[i], at / i, out);
        }
    }
}

// every field of data set to null in turn, given to the drawing: never an exception
template<typename Draw>
static void each_null_(const char* what, const cluster::Json& data, const Draw& draw)
{
    std::vector<cluster::Json::json_pointer> all;
    pointers_(data, cluster::Json::json_pointer(), all);
    all.push_back(cluster::Json::json_pointer()); // the whole of it
    for (const cluster::Json::json_pointer& at: all) {
        cluster::Json broken = data;
        broken[at] = nullptr;
        try {
            draw(broken);
        } catch (const std::exception& failure) {
            expect(false, std::string(what) + " null at " + at.to_string() + ": " + failure.what());
        }
    }
}

template<typename View>
static void drawn_(View& view)
{
    ftxui::Screen screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(100), ftxui::Dimension::Fixed(30));
    ftxui::Render(screen, view.render(100, 30, cluster::GraphColors{}));
}

static cluster::Snapshot session_(void)
{
    cluster::Snapshot s;
    s.spec.id = "s1";
    s.spec.name = "worker";
    s.spec.cwd = "/nonexistent/field/project";
    cluster::SubAgent agent;
    agent.taskId = "a1";
    agent.description = "work";
    agent.status = "running";
    agent.started = 1000;
    s.agents = {agent};
    cluster::Todo todo;
    todo.content = "a step";
    todo.status = "in_progress";
    s.todos.push_back(todo);
    return s;
}

static void views_(void)
{
    const cluster::Snapshot s = session_();
    const cluster::Json jobs = {{"jobs", cluster::Json::array({{{"id", "j1"}, {"session", "s1"}, {"state", "failed"}, {"name", "build"}, {"command", "make"},
        {"started", 1}, {"ended", 2}, {"code", 1}, {"reason", "exit"}, {"message", "line"}, {"class", "heavy"}, {"position", 1}}})}};
    const std::function<cluster::Json(const cluster::Json&)> collect = [&s](const cluster::Json& j) {return cluster::background_collect(s, j, {}, 10'000, [](const std::string&) {return std::string();});};
    each_null_("jobs", jobs, [&collect, &s](const cluster::Json& broken) {
        static_cast<void>(collect(broken));
        static_cast<void>(cluster::background_badge(s, broken, true));
    });

    each_null_("background", collect(jobs), [](const cluster::Json& broken) {
        cluster::BackgroundView view;
        view.setData(broken);
        drawn_(view);
    });
    each_null_("vision", cluster::vision_collect({s}, {}, 3000, false), [](const cluster::Json& broken) {
        cluster::VisionView view;
        view.setData(broken);
        drawn_(view);
    });
}

int field_checks(void)
{
    reading_();
    cleaning_();
    views_();
    return failed;
}
