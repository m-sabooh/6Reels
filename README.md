# 6Reels

Watch and scroll Instagram Reels on your 6 phone. This experimental Windows x64 mod uses ViceHook and a dedicated Microsoft Edge WebView2 profile. It targets story mode with VODKA.

## Getting started

1. Build the project below. The installer and mod files appear in `dist`.
2. Close the game. Follow the [installation and rollback instructions](packaging/README.txt) to install the mod and enable ViceHook.
3. Open `6Reels\6ReelsHost.exe` in your mods folder. Sign in on Instagram, open a Reel and select **Enable viewing**. Let setup close itself.
4. Open the in-game phone and select the gray tile labeled **Instagram**. Use the wheel, arrow keys or D-pad to scroll. Playback starts unmuted. Press **M** to toggle sound, **R** to go back and **L** to Like.

Version 0.3.0 keeps the viewer open during background autosaves. If your 6 phone returns to the app list unexpectedly, check the last `6Reels: viewer closed` line in `ViceHook.log` for the reason and elapsed time.

WASD stays available while the viewer is open. Like is experimental and can affect your real account. Avoid recording private content. Use desktop setup to sign out or clear the local browser profile.

WebView2 keeps sign-in data in `%LOCALAPPDATA%\6Reels\WebView2`. Keep that folder private. The player token in the source is a random number used to match a button press to the displayed Reel. It carries no Instagram credentials.

6Reels is an unofficial project under the [MIT license](LICENSE). It is unaffiliated with Rockstar Games, Take-Two and Meta. Third-party components retain their own licenses.

## Build and verify

Use Windows x64, PowerShell 7, Visual Studio 2022 Build Tools with x64 C++, Windows SDK, Roslyn and .NET Framework 4.8. The simulation also needs the Edge WebView2 Runtime and stable Rust with Cargo.

~~~powershell
.\build.ps1
.\build.ps1 -Test
~~~

Both builds fetch pinned, SHA-256 checked archives for [ViceHook 0.28.1](https://github.com/0x000NULL/vicehook/releases/tag/v0.28.1) and [WebView2 1.0.4402.50](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.4402.50). The installer is only exercised under build\launcher-test during tests. Neither build installs in the live mods folder.

The test suite loads the release ASI with a mock ViceHook, exercises an offline browser fixture with two moving videos and checks setup, input, texture alternation, changed frames, Like, mute, a login prompt, focus loss, mission interruption and unload. The fixture intercepts requests in a separate test build and uses its own profile. The release executable contains no fixture or test URL. The Rust harness downloads [VODKA 0.8.1's mods.rs](https://github.com/skuza-oss/vodka/blob/v0.8.1/launcher/src-tauri/src/mods.rs) and calls its actual scanner and toggle code with an isolated mods directory. The launcher UI and the game are outside this harness.

## Implementation notes

- The ASI binds ViceHook exports at runtime. It uses the SDK's phone_select event and the selection value and placeholder icon documented by the [upstream phone app example](https://github.com/0x000NULL/vicehook/blob/7771d6816ee343da9bd761a43f41f1c7d72cb7bc/examples/phone-app/src/plugin.cpp). A single 512 x 1024 phone layer alternates texture IDs for its 512 x 910 video area. End tests that path without a browser.
- The interactive prototype goes directly to WebView2 composition. It uses CapturePreviewAsync on the dedicated viewer, with one JPEG in progress and the previous one being fitted to opaque BGRA. No desktop capture API is involved. The route and active player must match across each preview.
- The companion receives only an inherited anonymous mapping. It carries a fixed-size frame, numeric status, a heartbeat and one pending command. A job object ties browser lifetime to the plugin. The game never waits for a new frame. No ports, named pipes, credentials or script strings cross the mapping.
- The in-page check in src/player.js only attempts a Like on a fresh command carrying the displayed video's token. It requires one eligible visible player and a stable, matching English accessibility label. A filled heart on the page cannot confirm account activity. The viewer never retries a press automatically. The site can still change markup and behavior.
- WebView2 renders at 360 x 640 with a scaled viewport. The ASI accepts both compact frames and legacy 512 x 910 frames. Only the diagnostic keeps the original full resolution in the current package. Upload and layer timing in ViceHook.log excludes asynchronous rendering.
- The viewer reserves the navigation pad, mouse buttons and wheel, and individual phone keys. WASD, Shift, Space, sticks and triggers pass through. Only keyboard L requests a Like. WebView2 delivers one mouse press to the verified button. The offline fixture rejects scripted DOM clicks. Tests cover a delayed rejection, closing during a Like and ignored controller face buttons.
- In-game testing confirmed audio, controls and Likes appearing in Instagram activity on one setup. Offline tests cover autosaves at launch, during playback and while scrolling. The autosave fix, displayed FPS, simultaneous driving and viewing, incoming calls and long sessions still need in-game testing.
