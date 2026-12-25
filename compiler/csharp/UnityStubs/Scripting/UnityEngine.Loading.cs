// What the generated sampler of the camera and the screen is hooked up with as the game loads (Generator.Screen.cs).
//
// In a folder of its own: UnityStubs.csproj compiles every file under it, and the weaver's test compiles the files of
// UnityStubs alone, not its folders (unity/tests/weaver/Stubs/Stubs.csproj), and forwards these two to its own
// Scripting assembly as Unity 7000's core module does (unity/tests/weaver/Scripting), which a second declaration here
// would break (CS0436, CS0729).

namespace UnityEngine
{
    public enum RuntimeInitializeLoadType { AfterSceneLoad, BeforeSceneLoad, AfterAssembliesLoaded, BeforeSplashScreen, SubsystemRegistration }

    [System.AttributeUsage(System.AttributeTargets.Method)]
    public sealed class RuntimeInitializeOnLoadMethodAttribute : System.Attribute
    {
        public RuntimeInitializeOnLoadMethodAttribute() { }
        public RuntimeInitializeOnLoadMethodAttribute(RuntimeInitializeLoadType loadType) { }
    }
}
