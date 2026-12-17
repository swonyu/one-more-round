# One More Round

Daigo Mori used to fight for the Port Crown. Now he opens Tideway Gym at five in the morning. The landlord wants ¥340,000 by Sunday. Between classes and six nights on the fight card, Daigo has one week to find the money. Ren Kanda, the first student he ever coached, has entered the same tournament.

In this single-player game set in Yokohama, the lessons you teach by day can change the combinations Ren throws in the final. Spend money on the gym or keep it for the rent. You can lose a fight and still finish the week. The last bout and the rent decide which of four endings you play.

[Run the offline checks](#offline-checks) · [Build with Unreal](#development-build) · [Build the Windows player](Platforms/Windows/README.md#rebuild-from-the-project) · [Controls](#play)

## The harbor

Press **Tab** or **Triangle** in the gym to go outside. Press it again to open the map. On day one, find **Night Noodles**. Mr. Oki has money left over from your tab. **Take the Refund** adds ¥6,000 to your cash. **Set Two More Places** buys two meals and gives you 15 extra focus for tonight's fight. The [choice](Source/Siraj/Shared/District.cpp) saves immediately.

The map has ten destinations and a different offer each day. Mark a route or use assisted walking. Move to take control again. For roadwork, choose **Run the Quay** at Bay Lookout and steer through four gates back to Tideway. Finish once a day for eight extra stamina that night. Run again to beat your time, or stop from the map. Neither activity costs a class. Turning hints off hides ordinary street prompts.

## Sunday

Choose **Walk the Harbor** after the last scene. The shops and people you met during the week have something new to say. Visit Bay Lookout to run the course with Ren or take the long way home through the market. Your best Sunday time lasts until you return to the ending. The [Sunday replay test](Tests/Sunday.cpp) checks that your saved career stays the same.

To revisit the ending, choose **Last Chapter** from the title screen. Tap **J** or **Square** to hold a line. Use **Esc** or **Circle** to skip the scene, then choose **Credits** on the results screen.

## In the ring

In **Exhibition**, move to **Rules** and press left or right to select **One-two**. Choose **Start**. Guard the jab and slip the cross. Pause to check landed strikes, guards and slips. Change **Practice** to **Repeat kick** to keep your counts. **Restart Bout** clears them. [Practice](Tests/Practice.cpp) has no timer and leaves your career alone.

You can also pick a still partner or repeat a jab, cross or hook. Exhibition defaults to three rounds of 75 seconds. Watch the amber focus meter. [Drive](Source/Siraj/Shared/Bout.cpp) needs 50 focus and 25 stamina.

### Coming back to a match

Switching apps during play or a cutscene puts you in Pause. If you were already in Settings, the guide or Pause, the same screen stays open. A native DualSense disconnect during play also pauses. Release any buttons you were holding, then press Cross or Enter on **Resume**.

## Development build

The [Unreal project](OneMoreRound.uproject) targets Unreal Engine 5.9 on Apple silicon and Windows x64. Install the engine with its platform tools and a compatible C++ toolchain. Set `UE_ROOT` if Unreal is outside its default Epic Games folder. Run these commands from the project root. On Windows, use the Python launcher if needed.

```sh
python3 Tools/Build/unreal.py setup
python3 Tools/Build/unreal.py play
```

[Setup](Tools/Build/unreal.py) builds the editor module and imports [baked materials](Tools/Art/Baked). Allow time for shader compilation. If you see `Missing or empty game files`, restore the listed tracked inputs and run `setup` again. The `editor` command alone skips the import. Local play needs no Steam login.

A fresh checkout uses the shared meshes when local MetaHuman assemblies are missing. Engine files, shader caches, packaged builds and saves stay outside version control. Production art, performance, input and packaging are still in development.

<details>
<summary>Local character assets and packaging</summary>

With compatible assemblies, setup also prepares Daigo's portrait and training materials. The [RoundArmBake](Source/Siraj/Private/RoundArmBakeCommandlet.cpp) and [RoundHairBake](Source/Siraj/Private/RoundHairBakeCommandlet.cpp) commandlets add forearm meshes and loose hair strands. They need matching meshes, UVs and groom bindings. Use `-Preview` on an assembled copy before baking and `-Verify` to reopen generated assets afterward. The arm command accepts installed actors such as `-Actors=Daigo+Ren`.

After setup, run `python3 Tools/Build/unreal.py package` on each target OS for a local Shipping build. If the output folder has files, pass `--output` with a new empty directory. On Apple silicon this requests arm64 without automatic provisioning. Signing, hardware tests, distribution and Steam submission are separate steps.

</details>

## Offline checks

On macOS with Python 3.9 or newer and a C++20 compiler, start with [save recovery](Tests/SavePolicy.cpp). The [runner](Tools/Build/check.py) uses a temporary directory and defaults to `clang++`. You can point `CXX` at another compiler. No Unreal installation or player save is required.

```sh
python3 Tools/Build/check.py SavePolicy
```

Expect `Passed SavePolicy`. The test simulates an interrupted write, reloads a valid checkpoint and checks that a stale writer cannot replace newer progress.

For all twelve suites, install ffmpeg with libx264 and ffprobe, then run `python3 Tools/Build/check.py`. To keep the [season replay](Tests/Season.cpp) saves, use a new directory name with `-f`.

```sh
python3 Tools/Build/check.py -f EndingFixtures
(cd EndingFixtures && shasum -a 256 -c SHA256SUMS)
```

Expect four `OK` lines, one per ending. If the directory already exists, choose a new name in both commands. The suites cover audio, poses, scenes, harbor routes and traffic, Sunday, practice, interruptions and recording. Input is simulated. A packaged build and the strength of the adaptive triggers need separate hardware checks.

## Play

| Action | Keyboard | DualSense |
| - | - | - |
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

Adaptive resistance is optional and depends on your controller and platform. See the [Windows input guide](Platforms/Windows/README.md#dualsense) for the Direct3D 11 companion and [credits](CREDITS.md) for motion, fonts, materials and runtime sources.
