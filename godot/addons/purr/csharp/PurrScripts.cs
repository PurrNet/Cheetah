// Tells Godot the script paths of the simulated bases (Api/Simulated*.cs). Godot looks for paths in the game's own
// assembly only, and the bases are in the API's. A base without one gets a second script each time the editor loads the
// rebuilt game, and Godot logs "An item with the same key has already been added" for it.
// Compiled into the game's assembly, whose first method to run runs this: before Godot asks for any base's script.
// Only the editor loads an assembly again, as a collectible one.
using System.Runtime.CompilerServices;
using System.Runtime.Loader;
using Godot.Bridge;

namespace PurrNet.Cheetah
{
    static class PurrScripts
    {
#pragma warning disable CA2255 // the game's assembly is the application here
        [ModuleInitializer]
#pragma warning restore CA2255
        internal static void Find()
        {
            if (AssemblyLoadContext.GetLoadContext(typeof(PurrScripts).Assembly)?.IsCollectible == true) Look();
        }

        // Apart, so nothing of Godot is loaded where there is none: a dedicated server runs the game's authenticator
        // from this assembly with no GodotSharp beside it
        [MethodImpl(MethodImplOptions.NoInlining)]
        static void Look() => ScriptManagerBridge.LookupScriptsInAssembly(typeof(SimulatedIdentity).Assembly);
    }
}
