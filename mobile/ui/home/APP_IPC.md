# SMN Task Manager / Async IPC v2

## Processes and lifecycle

`smn-core` remains PID 1. `smn-home` remains the only owner of
DRM/KMS (or fbdev), input, launcher and lock. The built-in Files and
Settings apps have separate executables and address spaces, just as in
IPC v1. The task manager in Home now retains both processes, including
their page/navigation state, without keeping the foreground blocked.

Launch -> Opening -> Ready -> Background -> Resume -> Closing.
Only a close request, unexpected exit, IPC failure, reply timeout or
shell shutdown terminates a task. HOME replies and the Home/lock
navigation no longer terminate processes. A background app is a live
process, normally sleeping in recv when it has no work. On resume,
the same PID and application state are reused.

User controls: F3 toggles Recent apps. Home key or a short tap on the
central bottom navigation strip goes to Home. Swipe up from this strip
to open Recent apps. Tap a card to resume; tap its X to close the task.
F2 locks, Enter/swipe unlocks, and locked input cannot enter Recents.
Recent cards are sorted most-recently-used first and show the latest
real committed app image, not a simulated screenshot.

## Async protocol

Private Unix SOCK_SEQPACKET connections and sealed-size memfds are
unchanged. The protocol version is 2, and a full rebuild of both
app binaries is required. Requests have magic, version, app ID and
sequence, and replies must match exactly. INIT, TAP, BACK, SCROLL,
REFRESH and QUIT have the same wire formats. HOME is a navigation
result, not a request to exit the worker.

The shell queues at most one request per app with MSG_DONTWAIT.
Independent workers render and respond on their own schedule. Input
and every active IPC descriptor share the same poll. Reply handling
uses MSG_DONTWAIT, waitpid uses WNOHANG, and no worker reply is waited
on in the UI loop. A 3500 ms monotonic deadline applies to a pending
request; a stalled task is disconnected and closed asynchronously.
A close closes the channel and reaps asynchronously, with SIGKILL
after a short grace period. Only shell shutdown can wait briefly.

The shell maps a worker surface read-only and copies a FRAME reply into
a private stable snapshot. All screen rendering, animation targets,
and task previews use the snapshot, never a surface being modified.
Recent thumbnails fit the original aspect ratio with averaging for
downsampling. If a task fails in the foreground, Home recovers;
a failed background task is removed without navigating the foreground.
Preference changes from Settings are merged field-by-field, preserving
unrelated/newer shell changes, then saved by Home. A foreground snapshot
with stale preferences is refreshed on the IPC channel.

## Scope

Two registered trusted apps (Files, Settings). No arbitrary executable
launch, third-party package manager, UID isolation, app permissions,
background job scheduler, or unrestricted multi-window compositor.
Both apps remain alive in memory, but idle apps do not actively
consume CPU for rendering. Busy apps ignore additional taps until a
reply, while Home/Recent apps/Lock still operate. The IPC deadline no
longer freezes Home; a CPU-saturated system, filesystem I/O, and
graphics-driver stalls can still affect responsiveness. The task
manager is currently part of Home, so a shell crash loses retained
tasks (parent-death signal cleans them up). Real ARM64/QEMU validation
is required after installing; host and simulated KMS tests do not
prove device FPS.

## Tests

`make -C mobile/ui/home host test` builds both workers and runs
protocol validation, real fork/exec, independent simultaneous tasks,
same-PID resume and state retention, async timeout/reaping, crash
recovery, stable snapshots, stale preference merging, F3 and IPC
poll wakeups, task-view routing and simulated KMS transitions.
