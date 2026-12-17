# One More Round

Daigo Mori used to fight for the Port Crown. Now he opens Tideway Gym at five in the morning. The landlord wants ¥340,000 by Sunday. Between classes and six nights on the fight card, Daigo has one week to find the money. Ren Kanda, the first student he ever coached, has entered the same tournament.

A single-player martial arts story set in Yokohama. Daytime lessons affect your conditioning and the combinations Ren brings into the final. Spend money on the gym or hold on to it. Losing a bout can advance the story. The last result and the rent decide how the story ends. Each of the four endings has its own playable sequence after the last fight. Continue a finished week to revisit the scene. You can hold a line, skip the scene or go straight to the credits from the results screen.

## The harbor

Walk from Tideway to the market, railway and waterfront. The map offers ten destinations. Every day a neighbor has a different offer. Take the small job for ¥6,000 or help them out to start the next fight with fifteen extra focus. The choice saves immediately. The four-gate run starts at Bay Lookout and ends outside Tideway. Completing it once a day adds eight stamina for that night. You can try again for a faster time. Neither activity costs a class.

Press the map button in the gym to walk outside. Press it again to mark a route or choose assisted walking. A movement input returns control to you. During roadwork, follow the turns yourself. The map can stop the run. Turning hints off hides ordinary street prompts.

## Sunday

Choose **Walk the Harbor** after the last scene. The shops and people you met during the week have something new to say. Visit Bay Lookout to run the course with Ren or take the long way home through the market. Your best Sunday time lasts until you return to the ending. Nothing you do here changes the result of the fight, the rent or your saved career.

## In the ring

Exhibition opens on a three-round match. Each round lasts 75 seconds. Change **Rules** with left or right to pick a still partner or to have your opponent repeat a jab, cross, hook, kick or one-two. Practice has no time limit. Pause during a drill to review landed strikes, guards and slips. Change the pattern on the same screen to keep your counts. Restart the bout to reset them. Practice leaves your career alone.

In a regular fight, guard to absorb a strike or time a slip to create an opening. Watch the amber focus meter. Drive needs at least 50 focus and 25 stamina. Training a student in the afternoon can change what Ren does on the final night.

### Coming back to a match

Switching apps during play or a cutscene puts you in Pause. If you were already in Settings, the guide or Pause, the same screen stays open. A native DualSense disconnect during play also pauses. Release any buttons you were holding, then press Cross or Enter on Resume. The trigger test uses simulated input. Motor strength still needs a physical controller check.

## Development build

This source tree targets Unreal Engine 5.9 on Apple silicon and Windows x64. Production art, performance, input and packaging are still in development. No Steam login is required to play locally.

Install Unreal with its platform tools and a compatible C++ toolchain on the target system. Use Python 3 from the directory containing OneMoreRound.uproject. Set UE_ROOT if Unreal is outside its default Epic Games folder.

```sh
python3 Tools/Build/unreal.py setup
python3 Tools/Build/unreal.py play
```

On Windows, use the Python launcher in place of python3 if needed. Setup builds the native project module and runs the Unreal material import. Allow time for shader compilation on first launch. The material inputs live in Tools/Art/Baked. Rebuilding the editor alone uses the editor command.

Local MetaHuman assemblies, third-party engine files, shader caches, packaged builds and saves are excluded from version control. Characters use the shared mesh path when their separately assembled face assets are absent. A fresh checkout will therefore look different from a workstation with local MetaHuman assets installed.

For a workstation with compatible local assemblies, setup also prepares Daigo's portrait and training materials. The additional forearm meshes and his loose hair strands come from the project commandlets `RoundArmBake` and `RoundHairBake`. Use `-Preview` on an assembled copy before a bake and `-Verify` to reopen the generated assets afterward. The arm command takes the names of installed actors, for example `-Actors=Daigo+Ren`. The commandlets require matching meshes, UVs and groom bindings. They do not download or rig people. Run them only against the matching local assets.

For a local Shipping build, run the package command on each target OS after setup. On Apple silicon this requests an arm64 build for local testing without automatic provisioning. Supply a new empty directory with the output option if a prior build already exists. Signing, hardware testing, distribution and Steam submission are separate steps. For the Direct3D 11 Windows companion, [build the player from source](Platforms/Windows/README.md#rebuild-from-the-project) or read the [input guide](Platforms/Windows/README.md#dualsense).

## Offline checks

On macOS, run all twelve checks with Python 3.9 or newer, clang++ with C++20 support, ffmpeg with libx264 and ffprobe.

```sh
python3 Tools/Build/check.py
```

This builds the gameplay code and runs the save recovery, harbor audio, opening audio, scene, route, street traffic, season, Sunday, practice drill, interruption and recording tests in a fresh temporary directory. To inspect the four endings, add `-f EndingFixtures` with a new directory name. The runner exports synthetic journals and their checksums. It never needs a player's save folder. The day and tournament replays exercise simulated input. The packaged game and physical controller require separate checks.

## Play

| Action | Keyboard | DualSense |
| --- | --- | --- |
| Move | W A S D | Left stick |
| Confirm or interact | Enter or E | Cross |
| Explore harbor or open map | Tab | Triangle |
| Walk to the selected map destination | J | Square |
| Sprint | Shift | L1 |
| Turn while walking | Q and R or drag | Right stick |
| Jab, cross, hook, kick | J K I L | Square, Triangle, R1, Circle |
| Guard | Shift | L2 |
| Slip | Space | Cross |
| Drive | U | R2 |
| Pause | P | Options |
| Back | Esc | Circle |
| Controls | H | Create |

Practice with any opponent from Exhibition. Adaptive resistance is optional and depends on the connected controller and platform.

See [credits](CREDITS.md) for the motion, font, material and runtime sources.
