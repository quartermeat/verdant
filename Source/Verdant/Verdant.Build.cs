using UnrealBuildTool;

public class Verdant : ModuleRules
{
    public Verdant(ReadOnlyTargetRules Target) : base(Target)
    {
        // Dungeon translation units intentionally reuse room-local names.
        bUseUnity = false;
        if (Target.Configuration == UnrealTargetConfiguration.Shipping)
        {
            string Stamp = System.Environment.GetEnvironmentVariable("VERDANT_BUILD_INFO_B64") ?? "";
            if (Stamp.Length == 0)
                throw new BuildException("Shipping needs VERDANT_BUILD_INFO_B64 from the release tool.");
            byte[] Info = System.Convert.FromBase64String(Stamp);
            if (System.Convert.ToBase64String(Info) != Stamp)
                throw new BuildException("Expected canonical base64 release metadata.");
            // Only canonical base64 and decimal bytes reach the preprocessor.
            PrivateDefinitions.Add("VERDANT_RELEASE_B64=\"" + Stamp + "\"");
            PrivateDefinitions.Add("VERDANT_RELEASE_BYTES=" + string.Join(",", Info));
        }
        // PlanetWorld reads and watches this file outside the content pak.
        RuntimeDependencies.Add("$(ProjectDir)/World/planet.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/World/bosses.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/World/hospital.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/World/HospitalStayed.pcm", StagedFileType.NonUFS);
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "AudioMixer" });
        PrivateDependencyModuleNames.AddRange(new[] { "ApplicationCore", "HTTPServer", "Slate", "SlateCore", "Json", "MeshDescription", "StaticMeshDescription", "MeshConversion" });
    }
}
