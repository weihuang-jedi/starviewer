---
description: Run the StarViewer harness (plan → generate → evaluate → document) for a goal
argument-hint: <goal, e.g. "add MPAS unstructured mesh support" | "review" | "upgrade QGLWidget to QOpenGLWidget">
---

Run the StarViewer harness for this goal: **$ARGUMENTS**

Read `harness/README.md`, then orchestrate these subagents in order. Pass file paths between them, not long summaries.

1. **sv-planner**: give it the goal and the newest `harness/reports/*-eval.md` (if any). It returns a plan path.
   Show the user the plan summary and task list, and **ask them to approve it before generating** unless the goal says "auto".
2. **sv-generator**: give it the plan path. Make sure the work happens on a `harness/<slug>` branch.
3. **sv-evaluator**: give it the plan path. It returns PASS / FAIL / BLOCKED.
   - FAIL: go back to step 1 with the report (the Planner turns failures into fix tasks), then run steps 2–3 again. **Max 3 loops**, then stop and report.
   - BLOCKED (for example, no container runtime): stop and tell the user what is missing (see `doc/container.md`).
4. **sv-documenter**: run it only after PASS, or when the goal is docs-only.

Finish with a short report: verdict, tasks done, plan, eval report and docs paths, and any open issues. Don't commit or push unless the user asks.
