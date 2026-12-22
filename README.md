# 6Reels

Watch and scroll Instagram Reels on your 6 phone. This experimental Windows x64 mod uses ViceHook and a dedicated Microsoft Edge WebView2 profile. It targets story mode with VODKA.

## Getting started

1. Build the project below. The installer and mod files appear in `dist`.
2. Close the game. Follow the [installation and rollback instructions](packaging/README.txt) to install the mod and enable ViceHook.
3. Open `6Reels\6ReelsHost.exe` in your mods folder. Sign in on Instagram, open a Reel and select **Enable viewing**. Let setup close itself.
4. Open the in-game phone and select the gray tile labeled **Instagram**. Use the wheel, arrow keys or D-pad to scroll. Playback starts unmuted. Press **M** to toggle sound, **R** to go back and **L** to Like.

Version 0.4.0 removes a recurring mission check that could cause stutters even with your 6 phone closed. In two 50-second samples on one PC before opening Instagram, the launcher recorded seven frame gaps over 200 ms before the fix and none afterward. Video quality stays at 360 x 640.

If your 6 phone returns to the app list unexpectedly, check the last `6Reels: viewer closed` line in `ViceHook.log` for the reason and elapsed time.

WASD stays available while the viewer is open. Like is experimental and can affect your real account. Avoid recording private content. Use desktop setup to sign out or clear the local browser profile.

WebView2 keeps sign-in data in `%LOCALAPPDATA%\6Reels\WebView2`. Keep that folder private. The player token in the source is a random number used to match a button press to the displayed Reel. It carries no Instagram credentials.

6Reels is an unofficial project under the [MIT license](LICENSE). It is unaffiliated with Rockstar Games, Take-Two and Meta. Third-party components retain their own licenses.

## Measure playback performance

Update both `6Reels.asi` and `6Reels/6ReelsHost.exe`. Press **P** during playback to turn measurements on or off. The setting lasts until plugin unload. The panel updates every five seconds on the next upload. The viewer logs numeric samples in `ViceHook.log` as `6Reels: perf1`. No screenshots, page text or account details are recorded by these measurements.

### Compare builds

1. Keep the same location, camera, graphics settings, power mode and FPS cap. Turn frame generation off for the baseline and keep 6 in focus. Warm up the scene first.
2. Open Instagram on your 6 phone. Enable **P** once. Play a looping Reel for **75 seconds** without scrolling. Press **R** and stay on the phone home screen for **75 seconds**. Repeat three times. Test scrolling separately.
3. Exit 6 and run this in PowerShell 7 from the repository before the next game launch. Substitute your mods folder. Choose a new CSV name for each build.

~~~powershell
$runs = .\Measure-6Reels.ps1 -HookLog 'C:\path\to\mods\ViceHook.log'
$runs | Format-Table Round,OpenFPS,ClosedFPS,DeltaFPS,OpenMs,ClosedMs,PerfWindows
$runs | Export-Csv .\build\baseline.csv -NoTypeInformation -NoClobber
~~~

The script uses the launcher's frame intervals in `%APPDATA%\app.skuza.vodka\logs\launcher.log` (override with `-LauncherLog`). It pairs each manual viewer close with up to 60 seconds before and after, skipping the first five seconds of each state. It excludes intervals spanning a boundary and stops the closed sample at the next viewer or probe, logged focus loss or end of the hook log. Keep the original hook log modification date for time matching. Missing frame data leaves blank fields.

`DeltaFPS` is open minus closed. A negative value means playback was slower. Both sides need at least 45 seconds of complete intervals. FPS uses total frames divided by total time. `MeanWindowP95Ms` averages the launcher's interval percentiles. Compare repeated rounds and check worst frames for stalls. Closing the viewer leaves the plugin loaded. This comparison measures playback overhead only. It cannot isolate GPU usage or account for scene changes.

### Read the counters

| Counter | Meaning |
|---|---|
| Ticks, Sent, Up | Viewer ticks, host frames published and phone uploads per second. Uploads can repeat the same picture. Game FPS is measured separately. |
| Age, Upload | Time from starting a preview to phone submission, and time for copying and submitting it, in ms. Both exclude subsequent rendering. |
| Viewer CPU, Peak | Host and its job's helpers combined, as a percentage of total logical CPU time, and their peak committed memory since launch. `host_cpu` is included in `viewer_cpu`. The plugin runs inside 6. |
| `checks_s`, `captures_s`, `check_ms`, `capture_ms`, `wait_ms` | Player checks and completed previews per second, average check and preview durations and remaining wait after processing the previous frame. Timings overlap. |
| `fit_ms`, `publish_ms`, `copy_ms`, `layer_ms` | JPEG decode and resize, bitmap lock through shared-memory write, plugin pixel copy and remaining phone submission. |
| `skipped`, `read_busy`, `write_busy` | Published frames superseded before upload, busy plugin reads and busy host writes. |
| `tick_ms`, `tick_max_ms`, `age_max_ms`, `gap_max_ms` | Average and peak viewer tick work, oldest submitted preview and longest gap between uploads. Gaps include scrolling and loading. |

The CSV averages complete five-second samples, sums skipped and busy counts and keeps maxima for peaks. `PerfWindows` counts those samples. Negative raw timing or resource values indicate unavailable measurements. Partial windows are logged on close or toggle off and excluded from the CSV.

## Build and verify

Use Windows x64, PowerShell 7, Visual Studio 2022 Build Tools with x64 C++, Windows SDK, Roslyn and .NET Framework 4.8. The simulation also needs the Edge WebView2 Runtime and stable Rust with Cargo.

~~~powershell
.\build.ps1
.\build.ps1 -Test
~~~

Both builds fetch pinned, SHA-256 checked archives for [ViceHook 0.28.1](https://github.com/0x000NULL/vicehook/releases/tag/v0.28.1) and [WebView2 1.0.4402.50](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.4402.50). The installer is only exercised under build\launcher-test during tests. Neither build installs in the live mods folder.

The test suite loads the release ASI with a mock ViceHook, exercises an offline browser fixture with two moving videos and checks setup, input, texture alternation, changed frames, Like, mute, a login prompt, focus loss, mission interruption and unload. The fixture intercepts requests in a separate test build and uses its own profile. The release executable contains no fixture or test URL. The Rust harness downloads [VODKA 0.8.1's mods.rs](https://github.com/skuza-oss/vodka/blob/v0.8.1/launcher/src-tauri/src/mods.rs) and calls its actual scanner and toggle code with an isolated mods directory. The launcher UI and the game are outside this harness.

## Implementation notes

- The ASI filters ViceHook events by name without requesting mission scans. If another plugin requests those scans, 6Reels still responds to mission starts. Otherwise, playback closes when the phone disappears, the selected tile changes or another plugin takes input.
- The ASI binds ViceHook exports at runtime. It uses the SDK's phone_select event and the selection value and placeholder icon documented by the [upstream phone app example](https://github.com/0x000NULL/vicehook/blob/7771d6816ee343da9bd761a43f41f1c7d72cb7bc/examples/phone-app/src/plugin.cpp). A single 512 x 1024 phone layer alternates texture IDs for its 512 x 910 video area. End tests that path without a browser.
- The interactive prototype goes directly to WebView2 composition. It uses CapturePreviewAsync on the dedicated viewer, with one JPEG in progress and the previous one being fitted to opaque BGRA. No desktop capture API is involved. The route and active player must match across each preview.
- The companion receives only an inherited anonymous mapping. It carries a fixed-size frame, numeric status, a heartbeat and one pending command. A job object ties browser lifetime to the plugin. The game never waits for a new frame. No ports, named pipes, credentials or script strings cross the mapping.
- The in-page check in src/player.js only attempts a Like on a fresh command carrying the displayed video's token. It requires one eligible visible player and a stable, matching English accessibility label. A filled heart on the page cannot confirm account activity. The viewer never retries a press automatically. The site can still change markup and behavior.
- WebView2 renders at 360 x 640 with a scaled viewport. The ASI accepts both compact frames and legacy 512 x 910 frames. Only the diagnostic keeps the original full resolution in the current package. Upload and layer timing in ViceHook.log excludes asynchronous rendering.
- The viewer reserves the navigation pad, mouse buttons and wheel, and individual phone keys. WASD, Shift, Space, sticks and triggers pass through. Only keyboard L requests a Like. WebView2 delivers one mouse press to the verified button. The offline fixture rejects scripted DOM clicks. Tests cover a delayed rejection, closing during a Like and ignored controller face buttons.
- In-game testing confirmed audio, controls, Likes appearing in Instagram activity and the performance panel on one setup. The viewer stayed open through three autosaves in a 132-second session. One earlier run showed a long stall on first open. Its cause is unresolved. Incoming calls, messages, mission transitions and extended sessions remain unverified in game.
