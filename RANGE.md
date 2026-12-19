# Baseline audit and in-game checklist

403dd3e (1.0.8, successful Actions run 47679439358) extends main 1.0.7 with Windows font discovery, manual family selection, refresh, saved fallback and revised sleep gating. Older Dev6 and temporary centered placement branches are superseded. Keep this commit and the previous installed files for rollback. No GitHub releases were listed.

* Client level ticks and joined-world render fallback use absolute ticks / 24000. No network protocol or offset. Remote clocks depend on server data.
* Shared cached GDI masks, outline, shadow and texture use measured text, 2x or lightweight 1x density, proportional sizing, bottom-left percentage offsets and viewport clamping.
* ModMenuBE provides enable, scale, opacity, twelve font presets including four local files, installed families, custom hex and preset normal/milestone colours, interval, day zero, outline thickness, shadow opacity/distance/direction and X/Y. JSON retains HUD and sleeping fields, legacy migration and live reload. The portable adjust/reset helper has no standalone native settings screen or key listener.
* Frame gate, HUD callback, world and bed hooks, optional Cinematic Sleep ABI 1, epoch cleanup and fallback rendering remain in place. Cinematic Sleep f87b4f6 exports both presentation functions. No changes to that project.

## Manual checks pending
- Load a previous config. Check exact days by default. Open Day Counter via ModMenuBE (F8 or configured P), toggle both ways and save. Restart and check persistence and unrelated preferences.
- Check 0→1, 9→10→11→12 and 99→100→101, custom intervals and colours, time commands, altered speed, dimensions, reopen and switch worlds.
- Move to all edges, resize, change local and Windows fonts, opacity, outline, shadow and lightweight mode. Check long ranges at multiple resolutions and GUI scales.
- Check first/third person, F1, inventory and chat. Pause, main menu and unloaded worlds should hide the label. Resume without duplicates.
- Sleep with and without Cinematic Sleep. Watch activation, full extended orbit, hidden HUD, sunrise and return across milestones.
- Repeat on host, peer guest and server, rejoin with different local modes and compare actual days.
