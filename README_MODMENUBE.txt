Minecraft Day Counter — ModMenuBE source patch

Upload src/ and modmenu.json into the existing GitHub repository root. Keep existing day_core.h, xmake.lua and build workflow. After successful compilation, replace the installed mod DLL/folder while Minecraft is closed. Copy modmenu.json into mods/MinecraftDayCounter/ beside manifest.json and the DLL (or into mods/ModMenuBE/adapters/ renamed MinecraftDayCounter.json). ModMenuBE is optional; no DLL linkage. Press its configured key (F8 by default), choose MinecraftDayCounter, select Config, adjust sliders and save. Return to gameplay; settings reload on a changed file timestamp, checked at most once per second while the gameplay HUD renders. P menu removed. Existing config remains; no reset of day. Remote client day rendering remains disabled pending validation.

For future automated packaging, insert `Copy-Item modmenu.json dist/stage/MinecraftDayCounter/ -Force` before the Compress-Archive command in build.yml. Not required for manual installation.

Portable core tests passed; adapter keys/ranges checked against existing defaults and documented schema; original day raster unchanged; native compilation and Minecraft runtime/performance not tested for this patch.
