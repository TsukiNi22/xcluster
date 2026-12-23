/**************************************************************\
Edition:
##  @date 05/12/2026 by @author Tsukini

File Name:
##  @file Skills.hpp

File Description:
##  The skills of the sessions: the ones xcluster keeps ([plugins] skills_dir, linked for every agent of [plugins] skill_links:
##  Claude Code, Codex, opencode...), the user's and the project's; listed, read, created, written, installed, removed (the
##  user asked first with the diff or the audit), checked (the Agent Skills format) and audited (permissions, actions, integrity)
\**************************************************************/

#ifndef SKILLS_H
    #define SKILLS_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* utils */
    #define _Attribute
    #include <utils/utils.hpp>                   // _cold, _nodiscard

    /* project */
    #include "../config/Config.hpp"              // cluster::Config
    #include "../base/Types.hpp"                 // cluster::Json
    #include "../base/Tools.hpp"                 // cluster::data_dir, cluster::expand_home

    /* type */
    #include <filesystem>                        // std::filesystem::path
    #include <optional>                          // std::optional
    #include <string>                            // std::string
    #include <vector>                            // std::vector
    #include <map>                               // std::map

namespace cluster { // namespace start

//----------------------------------------------------------------//
/* STRUCT */

// A skill seen by the sessions: a folder with a SKILL.md
struct SkillInfo {
    std::string name;
    std::string description;
    std::string where;                      // xcluster (its folder) | user (~/.claude/skills) | project (.claude/skills) | plugin <source> | <agent>
    std::filesystem::path path;             // its folder
    std::vector<std::string> linked;        // xcluster's: the agents it is linked for
    bool managed = false;                   // in [plugins] skills_dir
};

// An install waiting for the user: the source copied apart, checked and audited
struct SkillStaged {
    std::string name;
    std::filesystem::path dir;              // the skill in the staging folder
    std::string source;                     // as given
    cluster::Json check;
    cluster::Json audit;
};

//----------------------------------------------------------------//
/* FUNCTION */

/* where */
_cold _nodiscard inline std::filesystem::path skills_home(const cluster::Config& config) {return config.pluginSkillsDir.empty() ? cluster::data_dir() / "skills"
    : cluster::expand_home(config.pluginSkillsDir);};                                    // [plugins] skills_dir, else <data>/skills
_cold _nodiscard std::map<std::string, std::filesystem::path> skill_targets(const cluster::Config& config); // agent -> its skills folder (its agent there)
_cold _nodiscard bool skill_name_ok(const std::string& name);                         // a-z 0-9 -, 64 at most, no -- nor - at an end

/* read */
_cold _nodiscard std::vector<cluster::SkillInfo> skills_list(const cluster::Config& config, const std::string& cwd);
_cold _nodiscard std::optional<cluster::SkillInfo> skill_find(const cluster::Config& config, const std::string& name, const std::string& cwd);
_cold _nodiscard cluster::Json skill_read(const cluster::SkillInfo& skill, const std::string& file); // its files and the text of one (SKILL.md)
_cold _nodiscard cluster::Json skill_check(const std::filesystem::path& dir);       // {ok, errors, warnings}: the Agent Skills format
_cold _nodiscard cluster::Json skill_audit(const std::filesystem::path& dir, const std::string& name); // {verdict, findings, integrity}
_cold _nodiscard std::string skill_diff(const std::string& before, const std::string& after, const std::string& file); // a unified diff

/* write */
_cold std::filesystem::path skill_create(const cluster::Config& config, const std::string& name, const std::string& description, const std::string& body,
    const cluster::Json& files);                                                        // in skills_home, linked, its integrity kept
_cold _nodiscard std::filesystem::path skill_file(const cluster::SkillInfo& skill, const std::string& file); // a file of it (inside its folder only)
_cold void skill_write_apply(const cluster::SkillInfo& skill, const std::string& file, const std::string& text);
_cold _nodiscard std::filesystem::path skill_remove_apply(const cluster::Config& config, const cluster::SkillInfo& skill); // moved to <data>/skills-trash
_cold _nodiscard cluster::SkillStaged skill_stage(const cluster::Config& config, const std::string& source, const std::string& pick);
_cold std::filesystem::path skill_install_apply(const cluster::Config& config, const cluster::SkillStaged& staged);
_cold void skill_unstage(const cluster::SkillStaged& staged);
_cold std::string skills_link(const cluster::Config& config);                      // every skill of xcluster linked for its agents, the stale links taken away

} // namespace end
#endif /* SKILLS_H */
