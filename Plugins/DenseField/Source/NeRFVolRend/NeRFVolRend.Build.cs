using UnrealBuildTool;
using System.IO;

public class NeRFVolRend : ModuleRules
{
    public NeRFVolRend(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

        // No RTTI needed — we only use the cnpy load path.
        // CNPY_DISABLE_WRITE guards out all write-path templates that use typeid.
        PrivateDefinitions.Add("CNPY_DISABLE_WRITE=1");

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine",
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "RenderCore",   // FRDGBuilder, AllocatePooledBuffer, shader utils
            "RHI",          // FRHIBufferCreateDesc, FRHIViewDesc
            "Renderer",     // FSceneViewExtensionBase, PostRenderBasePassDeferred
            "Projects",     // IPluginManager for shader path registration
        });

        // cnpy + NeRF math headers
        PublicIncludePaths.AddRange(new string[] {
            Path.Combine(ModuleDirectory, "../../Source/ThirdParty/cnpy"),
            Path.Combine(ModuleDirectory, "../../Source/ThirdParty"),
            Path.Combine(ModuleDirectory, "../Public"),
        });

        // System zlib
        if (Target.Platform == UnrealTargetPlatform.Win64)
            PublicSystemLibraries.Add("zlib.lib");
        else
            PublicSystemLibraries.Add("z");
    }
}
