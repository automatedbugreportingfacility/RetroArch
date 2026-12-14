# RetroArch diagnostic build v1

Base: `493eec70e85c48d06cea7825edbb5b02dc0dbf5a` (the supplied fork archive).

The 85% CPU capacity threshold and `com.retroarch.aarch64.test` application ID are unchanged. No audio recovery changes, no intentional change to rendering or timer scheduling. The existing estimator ring is also used by optional adaptive timing features; leave Automatic Frame Delay disabled for controlled captures. This is an experimental diagnostic branch, not an upstream-ready general-purpose patch.

## Build and use

Apply `retroarch-diagnostic.patch` at the root of a clean clone of the supplied fork. It is an ordinary Git unified patch with new files included. Verify the base revision, then `git apply --check` and `git apply`. Commit to a new branch. The existing `CI Android` workflow supports manual dispatch on that branch. Download `phoenix-aarch64-debug.apk` from the `retroarch-android-<SHA>` artifact. If updating an existing APK, Android requires the same signing key; do not uninstall the existing test app without backing up its data. The separate official app is not modified.

On the phone, enable **Show Advanced Settings** and **Display Statistics**. Set **Settings > Video > Threading > Threaded Video Pipeline** to OFF. Use the same Vulkan/AAudio configuration as previous tests. Disable Automatic Frame Delay, BFI, shader subframes, run-ahead, preemptive frames, and recording/streaming for the initial test. In **Settings > Frame Throttle > Frame Time Counter**, set **Sample Frame Time Only In Stable State** ON and **Diagnostic Trace Recording** ON. Keep **Sample Frame Time From The Display** OFF (if present in the UI); the trace independently queries display feedback. Resume the same PAL scene. Play for 3–5 minutes, then open the same submenu and switch Diagnostic Trace Recording OFF. Wait for the Android toast confirming the ZIP was saved, before quitting or starting another recording. Upload the ZIP from `Download/RetroArch-Diagnostics/` through the browser file picker. Record a separate capture for each configuration. Do not save while the trace toggle is ON; a persisted ON is cleared at runloop startup anyway.

The capture automatically stops and exports near capacity (524,288 event records, 20 MiB on the target ABI). A recording lasts a variable amount of time, depending on number of events. A normal app quit attempts best-effort export, but Android may terminate the process before the Java worker finishes; explicitly stop the recorder instead. A forced kill can lose a RAM-only trace. If native staging fails, the trace is retained in RAM and switching ON retries export rather than overwriting it. If the Java export fails, files remain in private cache; use ADB/run-as only if recovery is needed. A success toast means the MediaStore entry was published. API 29+ is required for public Downloads export.

The current HUD replaces CORE AV_INFO with core nominal FPS/sample rate, measured mean/SD, min/max, P50/P95/P99, sample count and age, lifetime accepted/excluded counts, and recording status. Percentiles use nearest rank; SD uses sample variance. The cache refreshes at most twice per second. Counts are lifetime since process initialization while the ring count is since its last reset (at most 2048). `P:<count>/<age>ms` in TRACE is presentation feedback records received and time since the newest actual presentation, not panel optical measurements or unique emulated-frame count. If unsupported, `P:n/a`; if no feedback yet, `P:waiting`. The separate original audio and core latency HUD fields are retained. Screen layout has not been verified on the phone.

## Trace schema (v1)

One ZIP contains `metadata.json` and `trace.csv`. The unified event stream is intentionally used rather than multiple files so each event shares one monotonic clock and iteration ID. It contains only numeric measurements plus allowlisted configuration fields, no content filenames, paths, account/device IDs or unrelated system logs. Configuration metadata is captured at recording start (keep settings fixed during a capture). `base_commit` identifies the input revision, not the new commit that GitHub will assign after applying the patch.

CSV columns: `time_ns,iteration,event,state,id,value`. `time_ns` is elapsed nanoseconds since the capture began, measured with CLOCK_MONOTONIC. `iteration` identifies a runloop iteration (not always a unique content frame). `state` is a bit mask: 1 menu, 2 paused, 4 fast-forward, 8 idle/background, 16 no content/loading, 32 slow motion, 64 other non-iterate state. Zero means normal gameplay. `id` and `value` meanings depend on the event below. A begin/end pair measures **CPU-side elapsed time**, not GPU execution time. All timing feedback is software-reported. Do not infer dropped unique core frames from missing presentation feedback.

| Event | Name | ID | Value |
|---:|---|---|---|
| 1 | State change | 0 | New state bitmask |
| 2 | Core begin | 0 | 0 |
| 3 | Core end | 0 | Whether core advanced |
| 4 | Video callback | Video frame count | Existing core latency in us (0 if unavailable) |
| 5 | Ring sample decision | bit 0 accepted, bit 1 display source | Interval in us, -1 if unavailable |
| 6,7 | Driver render begin/end | Video frame count | End: driver active |
| 8,9 | Timer begin/end | 0 | Begin: requested wait us; end: actual lateness vs deadline us |
| 10,11 | Android Vulkan acquire pipeline begin/end | 0 | End: acquired image flag |
| 12,13 | Primary normal Vulkan submit begin/end | Swapchain image index | End: VkResult |
| 14,15 | vkQueuePresentKHR begin/end | Packed generation/presentID, 0 if unavailable | Begin: image index; end: VkResult |
| 16 | Actual presentation feedback | Packed generation/presentID | Actual present time relative to trace start ns |
| 17 | Earliest presentation feedback | Packed generation/presentID | Earliest present time relative to trace start ns |
| 18 | Desired presentation feedback | Packed generation/presentID | Desired time relative to start ns, -1 for ASAP |
| 19 | Presentation margin | Packed generation/presentID | Vulkan presentMargin ns |
| 20 | Swapchain invalidated | Old generation | 0 |
| 21 | Display timing support | 0 | 1 supported, 0 unavailable |
| 22,23 | Feedback query begin/end | End: VkResult if nonnegative | Begin: capacity; end: returned count or negative VkResult |
| 24,25 | Fence/await-frame begin/end | Image index | 0 |
| 26 | Baseline invalidated | 0 | 0 |
| 27 | Trace stop | 0 | 0 |
| 28,29 | HUD calculation begin/end | 0 | 0 |

For Vulkan feedback, `time_ns` is when RetroArch read the feedback; `value` is the actual/desired/earliest presentation timestamp, where applicable. Use the latter for presentation cadence. Match by packed ID (high 32 bits: swapchain generation, low 32 bits: VK_GOOGLE_display_timing presentID), not feedback retrieval iteration. Ignore earlier-than-capture feedback when calculating capture stats. There can be unmatched records near capture start/stop and swapchain rebuilds. Actual presentation timing uses the existing Vulkan extension; unavailable feedback is explicitly indicated, not replaced with callback timestamps. When loop sampling is selected, the query runs every fourth present after the acquisition stage. If display sampling is selected instead, the existing query is instrumented rather than double-consumed. Do not combine independent time series with the HUD's optional display estimator (which only takes the latest returned timestamp).

Core begin/end includes everything executed during `core_run`/run-ahead, including synchronous video/audio callbacks. Callback latency is the existing RetroArch metric. Vulkan submit and present markers time host calls, not GPU work, and Android acquire markers include the surrounding acquisition/wait logic. Only the normal single-window unthreaded Vulkan path is intended for this experiment; other renderer/recording/XR/multiwindow paths are not comprehensively instrumented. Worker-thread audio/GPU timing and CPU-frequency traces are not included. Ordered actual presentation timestamps require extension support; otherwise repeat the SurfaceFlinger timestats capture if needed. No claim is made that every async save/load operation has an explicit boundary; menu/pause/lifecycle transitions and explicit state commands do.

## Local checks

```sh
cc -std=c99 -O2 -Wall -Wextra -Werror -Ilibretro-common/include diagnostics/test_diag.c -lm -o /tmp/test_diag
/tmp/test_diag
clang -std=c99 -g -O1 -fsanitize=address,undefined -Wall -Wextra -Werror -Ilibretro-common/include diagnostics/test_diag.c -lm -o /tmp/test_diag_san
/tmp/test_diag_san
python3 tools/settings_check.py unity
```

Host syntax checks of the edited C files (including Vulkan desktop branches) and a JNI bridge syntax check using real RetroArch types and a mocked Android activity handle were performed. These do not replace an NDK/Gradle build. No Android APK or device test is claimed. Verify CI compiles, then verify the menu, HUD, trace export, and actual timing support on the device. For the observer effect, compare a short HUD-on trace against a HUD-off trace using identical settings.
