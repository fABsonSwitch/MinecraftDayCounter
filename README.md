# Minecraft Day Counter — outline and shadow appearance update

**Source update, not a compiled mod.** The earlier v1.0.0 artifact compiled on the user’s Windows GitHub runner. This revision has passed portable core tests but requires another Windows build and in-game testing. Keep existing workflow and dependencies unchanged.

## Build without installing developer tools locally
1. Create a private GitHub repository at https://github.com/new, e.g. `MinecraftDayCounter` (initialize with a README if needed).
2. Extract this ZIP, then upload the *contents* to the repository root (including `.github/workflows/build.yml`; if the browser omits hidden folders, create the workflow file manually using Add file > Create new file and paste its contents). Ensure `src/`, `xmake.lua`, `manifest.json` and `.github/workflows/build.yml` are all in the root. Commit to main.
3. Open Actions > Build Day Counter Windows client > Run workflow (main), or open the run automatically triggered by the push. GitHub Actions must be enabled and within your account's runner allowance.
4. If a step fails, download/copy the failed step log; no mod will be packaged on failure. The source and workflow have NOT been verified on a Windows runner.
5. If successful, download the artifact `Minecraft_Day_Counter_v1.0.0_TEST`, extract its outer ZIP, then extract the inner `Minecraft_Day_Counter_v1.0.0_TEST.zip`. It contains a `MinecraftDayCounter` folder with the native DLL and manifest. With Minecraft closed, place this folder in the relevant LeviLauncher instance's `mods` directory. Do not copy the source folder. Check the loader log. This is a test build only.

## Settings prototype
- Default P key registered with LeviLamina's remappable KeyRegistry; intended to appear in Minecraft Keyboard & Mouse controls. Verify remapping and persistence in game; exact location/label and initialization timing are unverified. Choose a key not used by other mods and avoid arrows/Enter/Escape (reserved for the panel).
- Press P in gameplay to open/close the keyboard panel. Up/Down select, Left/Right change. Enter or P saves; Escape cancels and passes through to vanilla pause. Leaving gameplay cancels unsaved changes. No mouse capture, no global key polling. This is a keyboard-driven overlay, not a modal screen; the world may keep running and ordinary gameplay keys remain active.
- Live preview of size, opacity, horizontal and vertical offsets and enabled state. Reset appearance resets visual values only, never time. Settings are stored in the existing config.json on save, with a temp-file replacement. Outline thickness (1–12 raster pixels, scaled with text size) and shadow opacity (0–100%, in 5-point increments) are now adjustable from the panel, with 0% disabling the shadow. Both are saved to the existing JSON config. The font remains JSON-configurable. Reset and cancel include both new settings.
- In-game key routing, menu transitions, save behavior, native API and render-state safety still require testing. Raw arrow/Enter events are consumed only while panel is active and a recent gameplay HUD frame exists; focus transition races or conflicts must be tested.

## Performance
No background polling loop, world mutations, scoreboard, commands or per-frame disk reads. Day number read from native world state on gameplay rendering; glyph runs cached by day and raster style, individual panel rows rerasterized only when their labels change. Disabled/transparent display skips day rendering. Panel rendering only while open. The current renderer uses multiple native rectangle calls for cached glyph runs and may still be expensive at high FPS; no measured FPS claim. A batched native texture/mesh renderer remains the recommended upgrade if profiling shows overhead; do not call this final until measured. Compare frame time/1% lows with mod off/on at same scene and settings; target less than 0.2 ms median additional frame time as a provisional goal, not a result. Test transition spikes and settings panel separately.

## World time and compatibility
Portable day arithmetic passes forward/backwards and multiples-of-ten tests, but native `Level::getTime()` must be compared to `/time query day` on the exact target build. Remote multiplayer display intentionally disabled until absolute time is verified. F1 override and automatic HUD collision avoidance are not implemented; manual positioning is available. This build has no independent day count or offset. Ordinary days use white with black outline, milestones red with black outline.

## Test in a disposable world
1. Verify load and no crash; check log. Press P, adjust settings, save, restart, verify values. Remap P, verify no activation in chat, menu, inventory or container. Verify controls aren't stuck after closing panel and no other key is captured.
2. Run `/gamerule dodaylightcycle false`, `/time set 0`, `/time set 24000`, `/time set 48000`, `/time set 24000`, `/time set 240000`, `/time set 264000`, `/time set 240000`, `/time set 2400000`, `/time set 0`. Use `/time query day` after every change and verify correct label/color, then restore daylight cycle. Test sleep, dimension changes and rejoin.
3. Check pause hides counter and panel, camera modes, resolutions, shaders, recording, other overlays. Compare FPS and frame times, report any crash and full loader log. Do not test first in an important recording world.

Official references: https://levimc.org/faq/develop/levilamina/build/ ; https://github.com/LiteLDev/levilamina-mod-template ; https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src-client/ll/api/input/KeyRegistry.h ; https://github.com/LiteLDev/LeviLamina/blob/v26.60.10/src-client/ll/api/event/input/KeyInputEvent.h
