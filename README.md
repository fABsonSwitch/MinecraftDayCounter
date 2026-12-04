# Minecraft Day Counter v1.0.1 — texture renderer test candidate

This is source, not a compiled mod. Target unchanged: Minecraft Bedrock 1.26.60.05, LeviLamina client 26.60.10, Windows x64. Preserve a copy of the working 1.0.0 DLL and config before installing.

## Update GitHub (existing repository)
1. Extract the archive. Open the existing MinecraftDayCounter repository, not a new repo.
2. At repository root, upload the files `xmake.lua`, `manifest.json`, `modmenu.json`, `default-config.json`, `README.md`, `TEST_RESULTS.txt` and `CHANGELOG.txt`. Commit to main. Cancel that interim build if needed.
3. Open the existing `src` directory on GitHub, click Add file -> Upload files, and upload **all four files from this archive's src directory** (`mod.cpp`, `day_core.h`, `raster_core.h`, `MemoryOperators.cpp`). Commit. Cancel interim builds as needed.
4. Open `tests` and upload `test_core.cpp`. Commit.
5. Open `.github/workflows/build.yml` in the existing GitHub repo, click the pencil (Edit), replace the entire file with the included `.github/workflows/build.yml`, then commit. If Windows hides the folder, use View > Show > Hidden items. This workflow is the old known-successful build with packaging changes only. Cancel older runs, use newest run after all files have been committed. No need to install Visual Studio locally.
6. The newest successful run should produce artifact `Minecraft_Day_Counter_v1.0.1` containing an inner ZIP `Minecraft_Day_Counter_v1.0.1.zip`. Extract both layers; replace installed DLL, manifest and modmenu.json while Minecraft is closed. Keep your existing config folder; it is not part of the package. ModMenuBE is optional and the P menu remains removed.

## Defaults and migration
New installs use size 1.00 (100%), left 4%, bottom 7.5%, opacity 1.0, outline 6, shadow opacity .5, Arial Black (installed Windows font, no font files bundled). Old scale 0.70 corresponds to the new 1.00; migration divides previous scale by .7 and clamps to .1–2.0. Old positions and visual settings are preserved. The original config is backed up as `config.json.v100.bak` before migration. If rolling back to v1.0.0 restore this backup (or your own backup). To try fresh screenshot defaults, rename config.json with Minecraft closed so the mod creates a new default file. Screenshot match is approximate until Windows GDI raster and actual UI coordinates are tested.

## Renderer
The native render callback now draws a single RGBA image quad and flushes it once, rather than calling fillRectangle per span. GDI rasterization uses the original face and logical dimensions at 2x density. The outline and shadow are baked into the same bitmap; overall opacity is a flush parameter; X/Y and scale change the destination only. CPU image is cached and one private texture key is reused in the native TextureGroup. Texture validity is checked at a limited interval; GPU ownership and device reset behaviour need in-game validation. No custom P menu or extra input hooks. World-time and menu guards retained from working 1.0.0. The cheap direct world-time getter remains per HUD callback, intentionally avoiding a new tick hook/thread; no drift or invented values. Configuration checks remain at most once per second in gameplay. Remote multiplayer remains disabled. No claim that F1 override or ModMenuBE modal detection works independently of the existing screen guards; test these in game. The current adapter exposes existing six appearance/position controls plus enable, no new visibility/anchor settings.

## Native API reference (exact target tag)
https://github.com/LiteLDev/LeviLamina/tree/v26.60.10
- src-client/mc/client/renderer/TextureGroup.h: uploadTexture, unloadTexture, isLoaded
- src-client/mc/client/renderer/screen/MinecraftUIRenderContext.h: drawImage, flushImages
- src/mc/deps/core/image/Image.h and src/mc/deps/core_graphics/ImageBuffer.h: exported ImageBuffer(Image&&), Image and Blob storage
- src-client/mc/deps/minecraft_renderer/renderer/BedrockTexture.h and BedrockTextureData.h: typed texture storage
- src/ll/api/base/Alias.h: TypedStorage conversions
Declarations verified; exported symbol resolution, runtime upload, material blending, and safe release timing have not been tested.

## Test
- First test in a disposable local world. Check latest.log for load/enable errors and Day Counter texture upload errors.
- Compare /time query day after /time set 48000, 24000, 240000, 216000, 2400000, 0. Ensure white/red and black border remain correct.
- F8 -> ModMenuBE -> MinecraftDayCounter -> Config. Test size .5, 1, 1.5, 2; horizontal/vertical sliders; outline 1/6/12; shadow 0/.5/1; opacity. Verify whole image scales together. P should not open the old menu.
- Test pause, inventory, chat, death, ModMenuBE, HUD hiding, dimension changes, rejoin, fullscreen, shader reload and OBS capture. Test GPU resource recovery and normal shutdown.
- Benchmark at identical scene, resolution, shader and time (disable daylight cycle), with counter off/on and with old build under identical conditions; repeat 3 runs of 60 seconds. Record median frame time and 1% lows. No FPS claims until measured.
- If the new build crashes or displays wrong/missing text, restore the old DLL and old config backup; send the new latest.log and Actions build log. No need to alter other mods.
