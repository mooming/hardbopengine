# PLAN: Task Record Lifetime vs In-Flight Work Items

## Problem

TSan's remaining family (~66 of 102 warnings): a task record can be released and recycled
(`Release` → free list → `Create` → `LoadIntoRecord`) while a work item that references it is
between `FindTask` and its record reads. The read side is `WorkItem::Run`'s
`task.GetRunnable()` / `task.GetUserData()` / `Task::ReportFinishedSubTask`'s plain
`numSubTasks` compare; the write side is `LoadIntoRecord`. Early release is a *designed*
feature — "Work dropped because its task was released notifies the requestor" releases a task
while its item is still queued — so deferring the recycle is wrong; the item must not need the
record at all. `DispatchSuccessor` has the same window (Find → `GetResult` copy,
`NumSubTasks` read, result write, `GenerateSubTask` on the successor).

## Design: a work item is a snapshot of its task

1. `WorkItem` gains `TRunnable func`, `void* userData`, `StaticString name`, copied in its
   constructor from the (live) task at generation time. `Run()` loses its `Task&` parameter
   and touches no record; it returns `HasFinished()`.
2. `TaskStream::Update` keeps `FindTask` only as the live check (drop detection). After
   `Run()` returns true it reports completion through the registry by ID:
   `TaskSystem::ReportFinishedSubTask(id)` → `TaskRegistry::ReportFinishedSubTask(id)`
   (under `registryLock`: live check + generation check + `fetch_add` + `numSubTasks`
   compare, all atomic with `LoadIntoRecord`). Only a true report dispatches the successor.
3. `TaskRegistry::PrepareSuccessor(finishedTask, out)` performs the whole successor dispatch
   decision under `registryLock` (finished record read, successor read, result-packet write,
   item generation); `TaskSystem::DispatchSuccessor` logs by the returned state and enqueues
   outside the lock. Lock order `registryLock → stream queue lock` only.
4. `Task::NumFinishedSubTasks` loads with acquire so an owner that observes `HasDone` also
   observes the result-packet writes that happened before the last report.

## Verification

- `hb-standards` lint clean; three-configuration build.
- Dev suite 74 collections / 476 testlets pass.
- TSan suite re-run: the LoadIntoRecord/Create family must drop to zero; re-classify what
  remains (MemoryManager::DeregisterAllocator vptr cluster next).
- Docs: WorkItem (Run, new members), TaskRegistry (two new methods), Task (report contract,
  acquire), TaskStream (Update) pages; coverage, signatures, htmlcheck, search index.
