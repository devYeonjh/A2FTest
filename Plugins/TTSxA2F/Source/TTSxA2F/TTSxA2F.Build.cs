// TTSxA2F.Build.cs - Build configuration for TTSxA2F plugin

using UnrealBuildTool;

public class TTSxA2F : ModuleRules
{
    public TTSxA2F(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
            }
        );

        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "Projects",
                "KokoroTTS"
            }
        );
    }
}
