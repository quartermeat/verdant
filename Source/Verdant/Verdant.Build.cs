using UnrealBuildTool;

public class Verdant : ModuleRules
{
    public Verdant(ReadOnlyTargetRules Target) : base(Target)
    {
        // Dungeon translation units intentionally reuse room-local names.
        bUseUnity = false;
        // PlanetWorld reads and watches this file outside the content pak.
        RuntimeDependencies.Add("$(ProjectDir)/World/planet.json", StagedFileType.NonUFS);
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "AudioMixer" });
        PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "HTTPServer", "Slate", "SlateCore", "Json", "MeshDescription", "StaticMeshDescription", "MeshConversion" });
    }
}
