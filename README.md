# One More Round

Daigo Mori used to fight for the Port Crown. Now he opens Tideway Gym at five in the morning. The landlord wants ¥340,000 by Sunday. Between classes and six nights on the fight card, Daigo has one week to find the money. Ren Kanda, the first student he ever coached, has entered the same tournament.

A single-player martial arts story set in Yokohama. Daytime lessons affect your conditioning and the combinations Ren brings into the final. Spend money on the gym or hold on to it. Losing a bout can advance the story. The last result and the rent decide how the story ends.

## Development build

This private source tree targets Unreal Engine 5.9 on Apple silicon and Windows x64. Production art, performance, input and packaging are still in development. No Steam login is required to play locally.

Install Unreal with its platform tools and a compatible C++ toolchain on the target system. Use Python 3 from the directory containing OneMoreRound.uproject. Set UE_ROOT if Unreal is outside its default Epic Games folder.

```sh
python3 Tools/Build/unreal.py setup
python3 Tools/Build/unreal.py play
```

On Windows, use the Python launcher in place of python3 if needed. Setup builds the native project module and runs the Unreal material import. Allow time for shader compilation on first launch. The material inputs live in Tools/Art/Baked. Rebuilding the editor alone uses the editor command.

Local MetaHuman assemblies, third-party engine files, shader caches, packaged builds and saves are excluded from version control. Characters use the shared mesh path when their separately assembled face assets are absent. A fresh checkout will therefore look different from a workstation with local MetaHuman assets installed.

For a local Shipping build, run the package command on each target OS after setup. Supply a new empty directory with the output option if a prior build already exists. Signing, hardware testing, distribution and Steam submission are separate steps. The Direct3D 11 Windows companion has its own [build and input notes](Platforms/Windows/README.md).

## Play

| Action | Keyboard | DualSense |
| --- | --- | --- |
| Move | W A S D | Left stick |
| Confirm or interact | Enter or E | Cross |
| Jab, cross, hook, kick | J K I L | Square, Triangle, R1, Circle |
| Guard | Shift | L2 |
| Slip | Space | Cross |
| Drive | U | R2 |
| Pause | P | Options |
| Back | Esc | Circle |
| Controls | H | Create |

Drive costs 50 focus. Practice with any opponent from Exhibition. Adaptive resistance is optional and depends on the connected controller and platform.

See [credits](CREDITS.md) for the motion, font, material and runtime sources.
