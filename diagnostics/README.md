# RetroArch Diagnostic v2

Incremental update to Diagnostic v1 (original base `493eec70e85c48d06cea7825edbb5b02dc0dbf5a`). Apply to the branch already containing `retroarch-diagnostic.patch`, not to pristine upstream. The previous captures used build `f0fcafc`. This patch deliberately does not touch the release CI, persistent signing, Gradle package ID, 85% CPU threshold, audio recovery or timer algorithm. The Vulkan presentation extension initialization fix below changes which timestamp feedback can be requested while tracing; it is not a new presentation scheduling algorithm.

## Build and first capture

Use `git apply --check retroarch-diagnostic-v2.patch`, then `git apply --index retroarch-diagnostic-v2.patch`, commit and push on `diagnostic-v1`. Run the existing **CI Android** release workflow manually. Install the resulting `phoenix-aarch64-release.apk` over the previous diagnostic release using the same persistent signing key. Do not uninstall if an update fails. No new settings or permissions are required.

Retain the same Vulkan/AAudio configuration used in the VSync-on traces: 120 Hz, exact content rate ON, VSync ON, audio sync OFF, threaded video pipeline OFF, frame delay 0, automatic frame delay OFF. Keep run-ahead, preemptive frames, BFI and shader subframes disabled. Turn on **Display Statistics**. With advanced settings visible, **Settings > Frame Throttle > Frame Time Counter > Sample Frame Time Only In Stable State** ON, **Diagnostic Trace Recording** ON. **Sample Frame Time From The Display** belongs to **Settings > Video > Output** (hidden if threaded video is enabled); leave it OFF. The independent trace will query Vulkan feedback if supported. Resume gameplay for 60–90 seconds initially, then switch the recording toggle OFF, wait for the export toast and upload the new ZIP from `Download/RetroArch-Diagnostics/`. Do not save while recording is ON. A forced kill may lose the RAM-only capture; explicitly stop the recorder. Repeat the same settings for one low-deviation and one high-deviation run if both occur naturally. Do not intentionally open menus or change settings during the gameplay portion.

The HUD retains v1 measurements and adds a separate **Core start dev** line. `Callback dev` is the existing loop-source estimator (or `Display dev` if the display estimator is selected). The new core-start ring holds 2048 consecutive eligible intervals, rejects no positive durations, invalidates the baseline at state boundaries, and computes mean/sample SD at most twice a second. It is independent of the callback ring, so sample counts can differ. The current trace status displays `P:count/agems` for the newest presentation feedback, `P:waiting` before feedback or `P:n/a` if the extension is not usable. Frame counts and trace records are not necessarily unique displayed content frames.

## Diagnostic changes

- Wrap every runloop iteration (including early returns). Mark UI companion iteration and `task_queue_check()` in the outer loop, Android pending work, state check, autosave lock, Android input/looper, core CPU, pacing start, sleep and spin. The timer-end to next-core-start gap is now partitioned into measurable sections. Some sections still contain multiple operations; this is not a kernel scheduler trace.
- Record requested absolute timer deadline and pre-sleep adaptive margin, sleep return overshoot in the existing pacing clock, wall time and thread CPU time around sleep and spin. CPU index snapshots detect observed migration, not migrations that happen between samples. Time not charged to the thread includes blocking, intentional sleep, descheduling and other waits; it is not proof of scheduler preemption. `CLOCK_THREAD_CPUTIME_ID` includes CPU time charged to the thread, not GPU or audio-worker activity.
- Correct the actual Android submission path: `HAVE_RECORD_MEDIACODEC` is defined for Android Vulkan in `pkg/android/phoenix-common/jni/Android.mk`; `vulkan_record_submit()` is used even when not recording video. Add normal upload-batch and queue lock timing too. The trace measures CPU-side calls, not GPU execution.
- Resolve `vkGetPastPresentationTimingGOOGLE` for Android rather than only Win32. The original source already requests the extension if available, but its entrypoint initialization was incorrectly inside `VK_USE_PLATFORM_WIN32_KHR`. For Android, add existing `VkPresentTimesInfoGOOGLE` (desired time = 0/ASAP) only while a diagnostic trace or display sampling is active; keep the ordinary V1 present path when both are off. Query feedback every fourth present as in v1. This can add driver overhead or change the presentation API path; compare recordings accordingly. No guarantee that the active GPU driver supports or returns the extension's timestamps. Emit separate enabled/entrypoint flags and swapchain present mode, dimensions, image count, creation-time surface transform, and selected pre-transform. Actual feedback still depends on the driver.
- Increase preallocated trace capacity to 1,048,576 records (40 MiB on the target ABI), because v2 emits more events per iteration. No disk I/O, formatting or allocation during recording. Stop near capacity and export using the unchanged Android MediaStore ZIP exporter. CPU-clock calls and trace writes do have overhead; check it empirically. Schema 2 adds absolute device-monotonic start, an approximate BOOTTIME anchor, and ephemeral process PID and runloop TID (for matching external traces), but no personal IDs, paths, ROM names or other application activity.

## Trace schema (v2, with v1 IDs preserved)

One ZIP contains `metadata.json` and `trace.csv`. The unified event stream is intentionally used rather than multiple files so each event shares one monotonic clock and iteration ID. It contains only numeric measurements plus allowlisted configuration fields, no content filenames, paths, account/device IDs or unrelated system logs. Schema 2 adds boot-relative clocks and ephemeral process/thread IDs. Configuration metadata is captured at recording start (keep settings fixed during a capture). `base_commit` identifies the input revision, not the new commit that GitHub will assign after applying the patch. `build_git_version` is the actual build revision.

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



### New event IDs (schema 2)

For **checkpoint** events, `id` = CPU number + 1 (`0` means unknown); `value` = cumulative thread CPU time in ns (`-1` means unavailable). Subtract values at matching begin/end to get CPU execution time; subtract `time_ns` for wall elapsed time. Wall and CPU clocks are sampled sequentially, not atomically. Use event ordering (not necessarily identical `iteration`) to associate outer-loop task/companion markers with the next iteration. All marker pairs run on the trace-owning thread; asynchronous worker scheduling remains outside this scope.

| Event | Meaning | ID/value |
|---:|---|---|
| 30,31 | Runloop iteration entry/exit | checkpoint |
| 32,33 | Outer-loop task_queue_check entry/exit | checkpoint |
| 34,35 | UI companion iteration entry/exit | checkpoint |
| 36,37 | Android pending state/haptics work begin/end | checkpoint |
| 38,39 | runloop_check_state begin/end | checkpoint |
| 40,41 | Autosave lock acquisition begin/end | checkpoint |
| 42,43 | Android input poll entry/exit | checkpoint |
| 44,45 | Android looper and command dispatch begin/end | checkpoint |
| 46 | Timer plan | ID: adaptive margin us; value: target deadline relative ns; subtract margin * 1000 for requested kernel wake-up deadline |
| 47,48 | Sleep helper begin/end | checkpoint |
| 49 | Sleep result | ID: pre-update margin us; value: measured overshoot vs requested wake-up us |
| 50,51 | Spin begin/end | checkpoint (end after v1 timer-end marker) |
| 52,53 | Core execution begin/end CPU snapshots | checkpoint |
| 54 | Pacing section entry | checkpoint |
| 55 | Swapchain info | ID: VkPresentModeKHR; value: width in high 32 bits, height in low 32 bits |
| 56 | Swapchain transforms | ID: current surface transform at creation in high 32 bits, selected pre-transform in low 32 bits; value: image count |
| 57,58 | Upload batch vkQueueSubmit begin/end | End value: VkResult |
| 59,60 | Primary renderer queue lock begin/end | checkpoint |
| 61 | Display timing details | value: bit 0 extension enabled/known, bit 1 entrypoint resolved |

For Vulkan feedback, `time_ns` is when RetroArch read feedback, `value` is the actual/desired/earliest presentation timestamp relative to capture start. Match by packed ID (high 32 bits: swapchain generation, low 32 bits: presentID). Ignore earlier-than-capture feedback and deduplicate presentation IDs if necessary. Unmatched records near start/stop/rebuilds are expected. When ordinary display sampling is off, the query is made every fourth present; when on, the existing query is instrumented instead. A `VK_SUBOPTIMAL_KHR` result is not proof of lost frames. No physical panel scan-out or optical measurement is claimed.

## Optional external presentation fallback

If `P:n/a` persists or no timestamps arrive, `collect_sf_latency.py` can read Android's legacy **one-layer** SurfaceFlinger latency ring periodically using ADB. This is not a replacement for Vulkan present IDs and might return no data on the S25's current Android implementation. It records only the three numeric timestamp columns (desired, actual, ready), refresh period and coverage metadata; no other-app layer names/logs are saved. It can miss frames if the ring overwrites entries between polls and marks snapshots with no overlap. Polling may perturb the system, so do not run it during the first v2 baseline. Use it for a separate experiment.

From the repo root, on Windows (Python 3 and ADB required):

```cmd
py -3 diagnostics\collect_sf_latency.py --seconds 90
```

If ADB is not on PATH, pass `--adb "C:\Install\platform-tools_r30.0.4-windows\platform-tools\adb.exe"`. Launch RetroArch and load content first, run the script, then start the app trace and resume gameplay. Stop the in-app recording before the script finishes, or Ctrl+C to save early. Upload both ZIPs. If multiple test-package layers are found, select the appropriate VRI layer using `--layer` as printed. Review the archives before sharing. Match absolute device `actual_ns` to `start_monotonic_ns` in the in-app metadata; this permits time-domain correlation but does not establish exact frame identity. Empty output means the legacy path is unavailable; use existing `--timestats` for histograms or Perfetto for deeper investigation. Reference: https://android.googlesource.com/platform/frameworks/native/+/refs/heads/main/services/surfaceflinger/FrameTracker.cpp (dumpStats column order).

## Validation and limitations

Native regression tests and ASan/UBSan tests cover the original metrics and trace buffer plus the new core-start ring (including 1 ms/100 ms intervals, pause boundary and wraparound). The optional collector has a parser self-test. Host C syntax checks use the repository's Android header stand-ins for runloop, retroarch, video driver, Vulkan common and renderer (including `HAVE_RECORD_MEDIACODEC`), and Android Vulkan context. The input driver wrapper has been reviewed but cannot be fully compiled locally because the complete NDK input/keycode headers are unavailable. These checks do not replace the full NDK/Gradle CI build. Device runtime, extension support, HUD layout, observer effect and Downloads export must be tested on-device. No APK is included. Persistent signing and CI workflow are unchanged. No AAudio recovery modification is included.
