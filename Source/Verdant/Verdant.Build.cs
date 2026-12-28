using UnrealBuildTool;

public class Verdant : ModuleRules
{
    public Verdant(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "AudioMixer" });
        PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "HTTPServer", "Slate", "SlateCore", "Json", "MeshDescription", "StaticMeshDescription", "MeshConversion" });
    }
}
