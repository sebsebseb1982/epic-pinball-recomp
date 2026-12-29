---
name: step-back-debugging
description: Step back before any bug fix to establish observed facts, extent, root cause, ruled-out explanations and other affected code. Use for crashes, failing tests, regressions, wrong output or behavior, even when the culprit seems obvious.
---

# Step back before fixing

A report locates a symptom; it does not establish its extent or cause. Do not
write the fix until the checkpoint below is supported by evidence. Reading,
reproducing, logging and writing a failing test are allowed first. Scale the
effort, not the rule. An emergency workaround must be labeled as such.

## 1. Establish the facts and extent

Separate observations from conclusions. Reproduce if possible; otherwise say
so. Change one variable at a time: inputs and boundaries, similar tables or
commands, action order, fresh state, second run, platform and configuration.
Find a nearby working case as well as the failing one.

## 2. Find the first wrong point

Trace the bad result backwards. Consider the caller and its data, shared
functions, conversions, caches, global state, timing, build/dependency/stale
files, and a wrong expectation. For fidelity questions, check original
 evidence before calling unusual behavior a bug.

Make an observation that distinguishes the remaining explanations. The cause
must explain both failing and working cases. If a check contradicts it, return
here rather than stacking another fix.

## 3. Search for the cause elsewhere

Check other callers, copies and variants, read/write counterparts, parallel
platform implementations, shared PortMaster/update code and relevant reference
ports when available. Similar code can be correct with different inputs.
Write "not checked" where appropriate. Do not modify another repository
without being asked.

## Checkpoint

Show this concise checkpoint before fixing; it is not a permission request:

```text
Observed:  <facts and reproduction>
Extent:    <what fails, what works, and the boundary>
Cause:     <first wrong point and supporting evidence>
Ruled out: <alternative explanations and why>
Elsewhere: <affected / unaffected / not checked>
Fix:       <change and why it belongs at that level>
```

## Fix and verify

Fix the cause, not only the visible symptom. Avoid special cases, retries or
delays that merely hide it. Keep unrelated redesigns out of the fix and report
them separately.

Verify the reported case, another affected case if any, and a previously
working case. Add a regression test aimed at the cause and confirm it fails
without the fix. Verify as widely as the investigation ranged.

The final message states the cause, actual extent, what changed, and what is
still unfixed or unchecked.
