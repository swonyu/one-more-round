# One More Round on Windows

This native Windows companion runs the shared C++ game in a Direct3D 11 player. It uses the Unreal project's career, lessons, combat, venues, character meshes, menus, motion capture and procedural stereo mixer. The companion has its own lighting and post-processing, with three raster rendering presets. It contains no Unreal runtime.

## Start playing

Extract the whole folder. Keep **One More Round.exe**, **SDL3.dll** and **SDL3-LICENSE.txt** together. Run **One More Round.exe** on 64-bit Windows 10 or 11 with a Direct3D 11 graphics driver. The player requires no installer, account or network connection. The executable and SDL library are unsigned.

Choose **New Career** to open Tideway Gym. Help two students a day, choose what to spend on the gym and fight for the rent. You can carry on after a loss. The rent and the last fight both matter.

**Exhibition** lets you choose the venue and opponent. In **Rules**, use left and right to select a normal three-round bout, free practice, or a specific attack to defend. Change drills from Pause to keep your counters. Drive needs 50 focus and 25 stamina.

In the gym, press **Triangle**, **Y** or **Tab** to walk outside. Press it again to open the harbor map. Follow a route on your own or select assisted walking. Move the stick or press a movement key to take control again. On day one, visit Mr. Oki at Night Noodles to settle an old tab. Roadwork starts at Bay Lookout and takes you through four gates.

If a match or scene pauses when you switch apps or disconnect a controller, release the buttons you were holding. Choose **Resume** with a fresh press.

### Sunday

Choose **Walk the Harbor** after the last scene. The shops and people you met during the week have something new to say. Visit Bay Lookout to run the course with Ren or take the long way home through the market. Your best Sunday time lasts until you return to the ending. Nothing you do here changes the result of the fight, the rent or your saved career.

## DualSense

Connect a DualSense or DualSense Edge to Windows with a USB data cable or Bluetooth. The game checks for it on startup and while you play. A directly connected DualSense takes priority over XInput. No controller emulator is required.

Press **Cross** to select, **Circle** to go back, **Create** for the guide and **Options** to pause. Use the left stick to walk or navigate. Use the D-pad or left stick to change settings.

* In the gym, hold **L1** to run, turn with the right stick and press **Cross** to speak or use a station. D-pad up, left and right take you to Ren, Aya and Sota. Down takes you to the desk. **R1** takes you to the fight.
* In a lesson, tap the prompted action as it reaches the center line. Use the D-pad or flick the left stick for direction cues. Let the stick return to center between repeated cues.
* In the ring, move right to approach, left to back away, or up and down to circle. Press **Square** to jab, **Triangle** for a cross, **R1** for a hook, **Circle** to kick and **Cross** to slip. Hold **L2** to guard. **R2** uses Drive when you have enough focus and stamina.

**Settings → Adaptive Triggers** controls light resistance on supported physical devices. L2 firms up as you guard and R2 signals Drive readiness. Controls work through the full range with the setting on or off. The game requests release on pause, focus loss and clean exit. If a controller disconnects abruptly, a release command may no longer reach it.

If you prefer ordinary triggers, turn the setting off before the first lesson or fight. The Bluetooth driver can switch to enhanced reports when an effect is used. If an older DirectInput game stops seeing the controller afterwards, power the controller off and reconnect it. See [SDL's Bluetooth notes](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_ENHANCED_REPORTS).

Steam Input and other remappers can present a virtual Xbox device. **Settings → Button Icons** can show PlayStation prompts in that case. Changing icons alone cannot enable adaptive triggers. If the player cannot verify a compatible physical USB or Bluetooth device, it leaves resistance off. Try a direct USB data connection if a remapper hides the physical controller.

### Keyboard and mouse

* Use **W A S D** or the arrow keys to walk and navigate. **Enter** selects, **Esc** goes back or pauses, and **H** opens the guide. **P** also pauses. You can click menu entries or scroll the mouse wheel.
* In the gym, hold either **Shift** key to run. **Q** and **R** turn the view. You can also drag with the right mouse button. Press **E** or click to interact. Press **1** through **5** to walk to Ren, Aya, Sota, the desk or the fight. The labels at the bottom are clickable.
* In the ring, use **J** or left click to jab, **K** for a cross, **I** for a hook, **L** to kick and **U** for Drive. Hold **Shift** or the right mouse button to guard. Press **Space** to slip.

### Xbox and other XInput controllers

Use **A** to select, **B** to go back, **View** for help and **Menu** to pause. In the gym, hold **LB** to run, use the right stick to look, press **A** to interact and use the D-pad and **RB** for stations. In the ring, **X** jabs, **Y** throws a cross, **RB** hooks, **B** kicks, **RT** uses Drive, **LT** guards and **A** slips. XInput is input only.

## Display and sound

Use **F11** or **Alt+Enter** to switch between windowed and borderless fullscreen. **Settings** includes large text, high contrast, camera shake, stereo headphone positioning and separate music and effects levels. Performance reduces scene resolution and shadow detail. High adds finer shadows, more ambient occlusion samples and higher scene resolution. Menus stay at the window's native pixel resolution.

## Save and recovery

The local slot lives in `%LOCALAPPDATA%\OneMoreRound\Native`. It is separate from the Unreal save. The player writes checkpoints after career events and settings changes. **Continue** returns to the gym after the last checkpoint or to the ending after completion. A match in progress restarts from the saved career state.

The player verifies a staged save with the game's decoder before replacing `career.sav`. A previous valid checkpoint lives in `career.bak`. If the primary file is damaged, the player loads the backup and attempts a repair. If a save warning appears, keep the game open and check free space and write access to the local folder. Only one instance can write the slot.

When a damaged file is replaced it is kept beside the save with a unique name containing `.damaged.`. Starting another career deliberately resets both active checkpoints. Back up the entire folder before starting over if you want to keep the old week. The player refuses to replace an unreadable or newer save.

## Rebuild from the project

Use Python 3.9 or later and a recent x86-64 MinGW-w64 toolchain with GCC, windres and the Direct3D 11, WIC and Win32 import libraries. Run this command from the folder containing the Unreal project.

```text
python Platforms/Windows/build.py
```

The default destination is `Platforms/Windows/Release`. Pass a directory as the first argument to change it. The script uses `CXX` and `WINDRES` if set. It also recognizes the cross tools and matching native MinGW commands. Keep `Source/Siraj/Shared`, `Build/Windows/Application.ico`, `Content/Runtime`, `Tools/Art` and `Platforms/Windows` together. SDL 3.4.22 is supplied with its zlib license. The build verifies the local SDL files and requires no downloads.

## Local checks

From the source tree, run `python Platforms/Windows/Tests/season.py` with x64 MinGW installed. This plays six nights per ending through the Windows input code and the save journal. It checks all four endings on keyboard, then all four on simulated PlayStation controls. Each campaign has a temporary folder. The check reads each new save back from disk, confirms the final record and checks the trigger requests in memory.

Run this PowerShell command in the extracted game folder for an offline input, SDL deployment and save check.

```powershell
Start-Process -FilePath '.\One More Round.exe' -ArgumentList '-check-input' -Wait -PassThru
```

Use `-check` instead of `-check-input` to include offscreen Direct3D readback, stereo sample generation and a playable route through two lessons, a purchase, a bout, pause and exhibition.

Each run creates a fresh `OneMoreRoundCheck-*` directory in `%TEMP%`. Check `check.txt` and the generated images. Exit code 0 indicates a pass. Both diagnostics use disposable save slots and simulated controller data. Neither opens a controller or audio endpoint. Physical USB and Bluetooth behavior, trigger feel, live sound, fullscreen presentation and monitor changes still need checking on the target PC.
