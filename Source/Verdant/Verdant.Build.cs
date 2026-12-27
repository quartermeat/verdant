using UnrealBuildTool;

public class Verdant : ModuleRules
{
    public Verdant(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent" });
        PrivateDependencyModuleNames.AddRange(new[] { "Json", "MeshDescription", "StaticMeshDescription", "MeshConversion" });
    }
}
