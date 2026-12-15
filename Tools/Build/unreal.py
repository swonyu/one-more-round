"""Build the native editor, import the surface library, play, or package."""
import argparse
import json
import os
import platform
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROJECT = ROOT / 'OneMoreRound.uproject'


def resolve_engine(engine, target):
    if engine:
        path = Path(engine).expanduser().resolve()
    else:
        path = Path('/Users/Shared/Epic Games' if target == 'Mac'
                    else os.environ.get('ProgramFiles', 'C:/Program Files') + '/Epic Games') / 'UE_5.9'
    if (path / 'Engine' / 'Build').is_dir():
        path /= 'Engine'
    version = path / 'Build' / 'Build.version'
    if not version.is_file():
        raise SystemExit('Set UE_ROOT to your installed Unreal Engine directory.')
    data = json.loads(version.read_text(encoding='utf-8-sig'))
    if (data['MajorVersion'], data['MinorVersion']) != (5, 9):
        raise SystemExit('This branch targets Unreal Engine 5.9.')
    return path


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('step', choices=['editor', 'materials', 'setup', 'play', 'package'])
    cli.add_argument('--engine', default=os.environ.get('UE_ROOT'))
    cli.add_argument('--output', type=Path, default=ROOT / 'Saved' / 'Distribution')
    cli.add_argument('--jobs', type=int, choices=range(1, 33), default=2)
    cli.add_argument('--reimport', action='store_true', help='Replace existing surface textures')
    args = cli.parse_args()
    target = {'Darwin':'Mac', 'Windows':'Win64'}.get(platform.system())
    if not target:
        cli.error('Run this script on macOS or Windows.')
    engine = resolve_engine(args.engine, target)
    mac = target == 'Mac'
    batches = engine / 'Build' / 'BatchFiles'
    build = batches / ('Mac/Build.sh' if mac else 'Build.bat')
    uat = batches / ('RunUAT.sh' if mac else 'RunUAT.bat')
    editor = engine / 'Binaries' / target / ('UnrealEditor.app/Contents/MacOS/UnrealEditor'
                                               if mac else 'UnrealEditor-Cmd.exe')

    def run(*command, env=None):
        subprocess.run([str(c) for c in command], check=True, cwd=ROOT, env=env)

    if args.step in ('editor','setup'):
        extra = ['-architecture=arm64'] if mac and platform.machine() == 'arm64' else []
        run(build, 'OneMoreRoundEditor', target, 'Development', '-Project='+str(PROJECT),
            '-WaitMutex', '-NoHotReloadFromIDE', '-MaxParallelActions='+str(args.jobs), *extra)
    if args.step in ('materials','setup'):
        art = ROOT / 'Tools' / 'Art'
        env = os.environ.copy()
        env.update(ROUND_PACKED=str(art / 'Baked'), ROUND_REPACK=str(int(args.reimport)))
        run(editor, PROJECT, '-run=pythonscript', '-script="'+str(art / 'MakeMaterials.py')+'"',
            '-NoP4', '-NoSplash', '-Unattended', '-NoSound', '-NoLiveCoding', '-RenderOffscreen',
            '-AllowCommandletRendering', '-stdout', '-FullStdOutLogOutput', env=env)
        for item in ('M_Fighter','M_Tideway','Pores','Faces','Relief','Finish',
                     'M_HarborMorning','M_HarborSunset','QwantaniMorning','QwantaniSunset'):
            asset = ROOT / 'Content' / 'Materials' / (item+'.uasset')
            if not asset.is_file() or not asset.stat().st_size:
                raise SystemExit('Material import incomplete. Missing '+item)
    if args.step == 'play':
        player = editor if mac else editor.with_name('UnrealEditor.exe')
        run(player, PROJECT, '-game', '-NoSplash', '-NoLiveCoding', '-windowed', '-ResX=1600','-ResY=900')
    if args.step == 'package':
        output = args.output.resolve()
        if output.exists() and (not output.is_dir() or any(output.iterdir())):
            cli.error('Choose an empty output directory.')
        output.mkdir(exist_ok=True, parents=True)
        local = []
        if mac:
            # A local archive should never try to provision a developer team.
            local.append('-NoCodeSign')
            if platform.machine() == 'arm64':
                local.append('-clientarchitecture=arm64')
        # The editor, UBT and shader workers have separate concurrency limits.
        # Keep a one-job build practical when sharing a development machine.
        cooker = '-CoreLimit='+str(max(3, args.jobs+1))
        if args.jobs == 1:
            cooker += ' -ini:Engine:[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=95'
            cooker += ' -ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads='+str(max(1,(os.cpu_count() or 2)-1))
        run(uat,'BuildCookRun','-project='+str(PROJECT),'-NoP4','-platform='+target,
            '-clientconfig=Shipping','-build','-cook','-stage','-pak','-package','-archive',
            '-archivedirectory='+str(output),'-unattended','-utf8output',
            '-UbtArgs=-MaxParallelActions='+str(args.jobs), '-NoDebugInfo',
            '-AdditionalCookerOptions='+cooker, *local)


if __name__ == '__main__':
    main()
