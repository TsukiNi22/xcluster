/**************************************************************\
Edition:
##  @date 09/10/2026 by @author Tsukini

File Name:
##  @file Forms.cpp

File Description:
##  Terminal front-end: the forms (of a display, of a new session)
\**************************************************************/

#define _Exception
#define _Attribute
#define _Encapsulation
#define _SManip
#include <utils/utils.hpp>
#include "cluster/ui/tty/TtyUi.hpp"
#include "cluster/base/Field.hpp"

void cluster::tty_ui::TtyUi::openForm_(const std::string& session, const std::string& display, const std::string& title, const cluster::Json& fields, const cluster::Json& values,
    const std::size_t focus)
{
    // the popup of a form: a slot per field, the values given or sent before, the field clicked focused
    this->_form.clear();
    for (const cluster::Json& field: fields) {
        FormField f{field.value("name", std::string()), field.value("label", field.value("name", std::string())),
            field.value("type", std::string(field.contains("options") ? "choice" : "text")), {}, "", {}, {}};
        for (const cluster::Json& o: cluster::json_field(field, "options", cluster::Json::array()))
            f.options.push_back(o.is_string() ? o.get<std::string>() : o.dump(-1, ' ', false, cluster::JSON_LENIENT));
        const cluster::Json value = values.contains(f.name) ? values[f.name] : field.value("value", cluster::Json(""));
        f.value = value.is_string() ? value.get<std::string>() : value.is_boolean() ? (value.get<bool>() ? "yes" : "no") : value.dump(-1, ' ', false, cluster::JSON_LENIENT);
        if (f.type == "bool" && f.value != "yes" && f.value != "true") f.value = "no";
        if (f.type == "bool" && f.value == "true") f.value = "yes";
        for (const cluster::Json& o: cluster::json_field(field, "off", cluster::Json::array()))
            if (o.is_string()) f.off.insert(o.get<std::string>());
        const cluster::Json about = cluster::json_field(field, "about", cluster::Json::object()); // kept: items() of a temporary would dangle
        for (const auto& [option, line]: about.items())
            if (line.is_string()) f.about[option] = line.get<std::string>();
        if (f.type == "choice" && f.value.empty() && !f.options.empty()) f.value = f.options.front();
        this->_form.push_back(f);
    }
    this->_formSession = session;
    this->_formDisplay = display;
    this->_formTitle = title;
    this->_formFocus = std::min(focus, this->_form.size());
    this->_mode = Mode::Form;
}

void cluster::tty_ui::TtyUi::newSessionForm_(void)
{
    // Ctrl+T: its folder (empty: a scratch folder of its own), its kind, its parent (a sub-global / sub-session: a global or a sub-global; the
    // session shown when it is one, else its parent), its name and backend
    const std::vector<std::string> parents = cluster::new_session_parents(this->_manager);
    const cluster::Forest forest = this->_manager.forest();
    std::string parent = this->_active;
    if (const auto at = forest.find(parent); at != forest.end() && !cluster::kind_has_children(at->second.kind)) parent = at->second.parent;
    const auto chosen = std::find_if(parents.begin(), parents.end(), [&parent](const std::string& p) {return !parent.empty() && p.starts_with(parent + " ");});
    const cluster::Json fields = cluster::Json::array({
        {{"name", "cwd"}, {"label", "Folder (empty: a scratch folder of its own; a sub-session: its parent's)"}, {"type", "text"}},
        {{"name", "kind"}, {"label", "Kind"}, {"options", {"annex", "sub-session", "sub-global", "global"}},
            {"off", parents.empty() ? cluster::Json::array({"sub-session", "sub-global"}) : cluster::Json::array()}, {"about", cluster::new_session_kinds(!parents.empty())}},
        {{"name", "parent"}, {"label", "Parent"}, {"options", parents}, {"value", chosen == parents.end() ? (parents.empty() ? std::string() : parents.front()) : *chosen}},
        {{"name", "name"}, {"label", "Name (empty: the folder's)"}, {"type", "text"}},
        {{"name", "backend"}, {"label", "Backend: provider[/model] (empty: the default)"}, {"type", "text"}}});
    this->openForm_("", NEW_FORM, "New session", fields, cluster::Json::object(), 0);
}

bool cluster::tty_ui::TtyUi::formHidden_(const std::size_t i) const
{
    // the form of a new session: its parent asked for a sub-global / sub-session only
    if (this->_formDisplay != NEW_FORM || i >= this->_form.size() || this->_form[i].name != "parent") return false;
    const auto kind = std::find_if(this->_form.begin(), this->_form.end(), [](const FormField& f) {return f.name == "kind";});
    return kind == this->_form.end() || !kind->value.starts_with("sub-");
}

void cluster::tty_ui::TtyUi::formSubmit_(void)
{
    // its values typed (a number, yes / no) to the display: sent to the global session
    if (this->_formDisplay == NEW_FORM) { // Ctrl+T: the session made like the action (its core when this is an interface of another process)
        cluster::Json form = cluster::Json::object();
        for (const FormField& f: this->_form)
            form[f.name] = f.value;
        this->_mode = Mode::Normal;
        this->run_({"new_session", "New session", "", "", false}, form.dump());
        return;
    }
    cluster::Json values = cluster::Json::object();
    for (const FormField& f: this->_form) {
        if (f.type == "bool") {
            values[f.name] = f.value == "yes";
            continue;
        }
        if (f.type == "number") {
            try {
                std::size_t used = 0;
                const double number = std::stod(f.value, &used);
                if (used == f.value.size()) {
                    values[f.name] = number == std::floor(number) && std::abs(number) < 1e15 ? cluster::Json(static_cast<long long>(number)) : cluster::Json(number);
                    continue;
                }
            } catch (const std::exception&) {
            }
        }
        values[f.name] = f.value;
    }
    this->_mode = Mode::Normal;
    try {
        this->status_(this->_manager.displayAct(this->_formSession, this->_formDisplay, {{"values", values}}));
    } catch (const utils::exception::IException& e) {
        this->status_(e.info(), true);
    }
}

bool cluster::tty_ui::TtyUi::formEvent_(const ftxui::Event& event)
{
    const std::size_t count = this->_form.size();
    FormField* f = this->_formFocus < count ? &this->_form[this->_formFocus] : nullptr;
    const bool typed = f && (f->type == "text" || f->type == "number" || f->type == "date");
    if (event == ftxui::Event::Escape) {
        this->_mode = Mode::Normal;
    } else if (event.input() == std::string(1, '\x13')) { // Ctrl+S
        this->formSubmit_();
    } else if (event == ftxui::Event::ArrowDown || event == ftxui::Event::Tab) {
        do
            this->_formFocus = (this->_formFocus + 1) % (count + 2);
        while (this->formHidden_(this->_formFocus));
    } else if (event == ftxui::Event::ArrowUp || event == ftxui::Event::TabReverse) {
        do
            this->_formFocus = (this->_formFocus + count + 1) % (count + 2);
        while (this->formHidden_(this->_formFocus));
    } else if (event == ftxui::Event::Return) {
        if (this->_formFocus == count + 1) this->_mode = Mode::Normal;
        else if (this->_formFocus + 1 >= count) this->formSubmit_();     // the last field or Submit
        else do
            ++this->_formFocus;
        while (this->formHidden_(this->_formFocus));
    } else if (!f) {
        if (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight) this->_formFocus = this->_formFocus == count ? count + 1 : count;
    } else if (f->type == "choice" && (event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight) && !f->options.empty()) {
        const auto at = std::find(f->options.begin(), f->options.end(), f->value);
        const std::size_t index = at == f->options.end() ? 0 : static_cast<std::size_t>(at - f->options.begin());
        const std::size_t size = f->options.size();
        std::size_t next = index;
        do // the options not available here skipped
            next = (next + (event == ftxui::Event::ArrowRight ? 1 : size - 1)) % size;
        while (next != index && f->off.contains(f->options[next]));
        f->value = f->options[next];
    } else if (f->type == "bool" && (event == ftxui::Event::Character(' ') || event == ftxui::Event::ArrowLeft || event == ftxui::Event::ArrowRight)) {
        f->value = f->value == "yes" ? "no" : "yes";
    } else if (typed) {
        // a number field takes digits only (the editing keys work as in a text field)
        if (f->type != "number" || !event.is_character() || event.character().find_first_not_of("0123456789.-+eE") == std::string::npos)
            (void)this->fieldKey_(f->value, event);
    }
    return true;
}
