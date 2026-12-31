using UnrealBuildTool;

public class Orcen : ModuleRules
{
    public Orcen(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AIModule",
            "Slate", "SlateCore", "UMG", "AnimGraphRuntime", "AnimationCore"
        });
        PrivateDependencyModuleNames.AddRange(new[] {
            "Json", "RenderCore", "RHI", "ImageWrapper", "ImageCore", "MovieSceneCapture", "ProceduralMeshComponent"
        });
    }
}
