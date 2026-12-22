6Reels v0.4.0 | Windows x64 | Story mode prototype

Install
-------
VODKA detects mods\6Reels.asi. A nested subfolder alone is invisible.
Keep the entire package together until installation is finished.

Close the game and 6Reels setup. In VODKA open Mods > Folders and copy
the full path to your mods folder. If you already have ViceHook 0.28.1,
copy the contents of the included mods folder directly into that folder.
Avoid mods\mods. When updating from v0.3.0, replace both 6Reels.asi and
6Reels\6ReelsHost.exe. Keep your existing sign-in setup.
Keep any disabled filename suffix when updating manually.

The with-ViceHook package includes an installer for ViceHook 0.28.1 and
6Reels. Run "Install with ViceHook.cmd", paste the path and confirm it.
This uses PowerShell 7 and backs up a different ViceHook.dll inside
mods\6Reels first. It preserves disabled filenames. ViceHook 0.3.5 cannot
add a phone tile. The new hook affects all plugins, including Kerosene.
The launcher proxy, existing saves and settings are left alone.

Alternatively, run this in PowerShell 7 from the with-ViceHook package folder
  .\Install.ps1 -Mods '<full path to your mods folder>' -UpdateViceHook
Omit -UpdateViceHook to keep that runner's existing hook.

Expected enabled layout
  mods\ViceHook.dll
  mods\6Reels.asi
  mods\6Reels\6ReelsHost.exe
  mods\6Reels\Microsoft.Web.WebView2.Core.dll
  mods\6Reels\WebView2Loader.dll

First run
---------
1. Return to VODKA's Mods page. Check that native mods, ViceHook and exactly
   one 6Reels.asi are enabled. The companion should have no separate entry.
2. For a test without signing in, launch story mode, open the in-game phone
   and press End. Look for a moving bar and a changing number. End again or R
   restores the phone. The upload count in ViceHook.log is not display FPS.
3. On the desktop open mods\6Reels\6ReelsHost.exe. Sign in manually on
   www.instagram.com, complete any challenges and select Open Reels. When
   one video is visible, choose Enable viewing. Setup closes. Opening setup
   again suspends viewing until it is explicitly enabled again.
4. Open the in-game phone. Focus the new gray placeholder tile to see the
   Instagram label. Select it. If the phone was open, close and reopen it.

Controls
--------
  D-pad down / up, arrow keys or wheel    Next / previous
  L                                       Like when "L Like" is visible
  M                                       Toggle sound (starts on)
  P                                       Toggle performance panel and logging
  R, Esc, Backspace or End                 Exit

Keyboard A stays available for steering. WASD, Shift, Space, controller
sticks and triggers pass through to the game. Use the wheel or D-pad while
moving. ViceHook groups mouse buttons with the wheel, so clicks stay blocked.
Only press L on a Reel you want to like. A press can change your account.
"Heart on page" means the page shows an English Unlike label. Check your
Instagram activity to verify the Like. "Unconfirmed" means the viewer could
not verify the heart. It never retries automatically. After a press, the
browser can stay open silently for up to three seconds after you go back.
The player does not expose a general browser or arbitrary clicks.

Unexpected exits
----------------
Background autosaves leave the viewer open. Death, opening the mod menu
or switching away from the game still closes it. To avoid periodic stutters,
6Reels no longer requests mission scans. Playback closes if ViceHook reports
a mission start, the phone disappears or another plugin takes input.
If you return to the app list unexpectedly, check ViceHook.log for the last
"6Reels: viewer closed" line. It gives the elapsed time and reason. Share
only that line when reporting the issue.

Limits
------
The viewer scales 360 x 640 video to the phone. ViceHook.log records uploads
per second and game-thread upload time every ten seconds during playback.
These numbers do not measure displayed FPS or total GPU overhead.
Press P during playback for five-second samples in the panel and ViceHook.log.
Ticks, Sent and Up show plugin ticks, host frames and phone uploads per second.
Age measures preview start to phone submission. Viewer CPU includes browser
helpers. Peak shows their combined peak committed memory with the host.
An earlier test saw a long stall on first open. Incoming calls, messages
and mission transitions still need in-game verification.
This is an experimental integration. Verify controls, Like and performance
in game. The site may reject embedded sign-in, pause playback or change its
controls. If sign-in or playback is blocked, stop. Do not copy cookies.
Only the Instagram Reels route is eligible. A detected prompt stops viewing.
The visual crop may still show in-page overlays. Press End to stop sharing.
Avoid recording private content. A dedicated profile lives in
%LOCALAPPDATA%\6Reels\WebView2. In setup, Sign out clears local cookies.
Clear profile clears WebView2 browsing data. Disabling the mod keeps both
the profile and your other mods.

Rollback
--------
Close the game and use VODKA to disable just 6Reels. If you also want to
undo the hook upgrade, copy your original ViceHook-<SHA256>.bak from
mods\6Reels back over mods\ViceHook.dll using the original filename
ViceHook.dll. Keep only one hook and respect any disabled suffix.
For full removal delete only 6Reels.asi (or its disabled file) and the
6Reels folder after saving any backup you still need.
