using UnrealBuildTool;
using System.IO;
public class OneMoreRound : ModuleRules
{
    public OneMoreRound(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent",
            "RHI", "RenderCore", "Slate", "SlateCore", "AudioMixer", "HairStrandsCore", "RigLogicModule", "RigLogicLib", "AnimGraphRuntime"
        });
        PrivateDependencyModuleNames.Add("Renderer");
        if (target.Type == TargetType.Editor)
            PrivateDependencyModuleNames.AddRange(new[] {
                "MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription",
                "AnimationCore", "SkeletalMeshUtilitiesCommon"
            });
        if (target.Platform == UnrealTargetPlatform.Mac)
            PublicFrameworks.Add("GameController");
        if (target.Platform == UnrealTargetPlatform.Win64)
        {
            string sdl = Path.Combine(ModuleDirectory, "..", "..", "Platforms", "Windows", "ThirdParty", "SDL3");
            RuntimeDependencies.Add("$(TargetOutputDir)/SDL3.dll", Path.Combine(sdl, "SDL3.dll"), StagedFileType.NonUFS);
            RuntimeDependencies.Add("$(TargetOutputDir)/SDL3-LICENSE.txt", Path.Combine(sdl, "LICENSE.txt"), StagedFileType.NonUFS);
        }
        PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "Shared"));
    }
}
