/**************************************************************\
Edition:
##  @date 15/10/2026 by @author Tsukini

File Name:
##  @file Wire.hpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#ifndef CLUSTER_WIRE_H
    #define CLUSTER_WIRE_H

    #include "../desktop/Machine.hpp"          // cluster::MachineProgress
    #include "../manager/Manager.hpp"          // cluster::Notice
    #include "../session/Session.hpp"          // cluster::Queued
    #include "../desktop/Icons.hpp"            // cluster::AppFace
    #include "Types.hpp"                       // cluster::Snapshot, cluster::Json

// The state of xcluster sent to its interfaces in another process (several terminals / windows on one core): every
// field of the structures, in JSON both ways (a missing field: its default)
namespace cluster { // namespace start

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Usage, input, output, cacheRead, cacheCreation, cacheCreation1h, thinking)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Metrics, last, current, total, contextUsed, estimated, contextWindow, cost, lastCost, costKnown, limit5h, limit7d,
    reset5h, reset7d, turns, limitAt, unsplit, earlier, agents)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Entry, kind, text, tool, time, origin)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Permission, requestId, tool, description, input, suggestions, time, reason, safety, agent, later, hidden)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ToolRun, id, name, summary, done, error, time, image)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SessionSpec, id, name, cwd, backend, claudeId, leaf, resumeAt, fork, halted, model, modelSeen, mode, effort, profile, extraArgs,
    panels, pinFolded, global, created, deleted, cost, tokens, summary, summaryAuto, summaryTurns, category, tags, turns, pin, keepWarm, context, cachedAt, usedAt, held, lead, kind,
    parent, connectors, oneShot)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Todo, id, content, status, activeForm)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Progress, id, title, session, now, percent, log, done, ok, started, ended)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Failure, id, action, source, error, retry, at, other)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScheduleRun, at, note)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CommandMatch, out, contains, regex, code, codeAsked, every, failAfter, failures, last)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScheduleIf, sessionIdle, command, match, fileChanged, fileBase, usage)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Schedule, id, at, every, action, session, text, by, status, reason, archived, runs, last, cron, days, window, quiet, tz,
    until, maxRuns, reset, cond, options, ack, nag, skipped, note, history, pending, asks, polling)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SubAgent, kind, taskId, toolUseId, description, type, prompt, model, effort, status, summary, lastTool, error, label,
    outputFile, script, background, stopping, started, ended, tokens, toolUses, entries, group, parent)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ContextPart, id, name, tokens, kind)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ContextUsage, parts, total, window, threshold, messages, at)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Snapshot, spec, state, stopped, failure, metrics, entries, permissions, tools, skillsLoaded, skillsAvailable,
    slashCommands, commandHelp, files, partial, thinking, step, stepSince, stepDetail, turnSince, heard, streamed, thinkingTokens, steps, modelUsed, pid,
    lastError, remoteUrl, bridgeState, queued, queue, queueGiven, queueFrom, version, warning, warningAt, todos, agents, older, context, turnOrigin, turnTools, turnCompacted, mcpServers, todoCalls, asleep)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(TaskEvent, type, arg, arg2, base, checked, met, match)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(TaskSpawn, cwd, name, backend, mode, effort, profile, oneShot)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Task, id, prompt, target, after, status, session, created, group, label, answer, retries, started, ended,
    by, reason, archived, forced, afterSessions, on, spawn, spawned, priority, timeout, retry, retryDelay, notBefore, maxConcurrency, lane, maxCost, maxTokens,
    costBase, tokensBase, result, expect, notify, quiet, schedule)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Notice, time, session, text, error)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(MachineProgress, id, steps, log, finished, now, next, fraction, done, repos)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(AppFace, face, badge, urgent)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Queued, text, images, origin)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Draft, text, images, pastes)

} // namespace end

#endif /* CLUSTER_WIRE_H */
