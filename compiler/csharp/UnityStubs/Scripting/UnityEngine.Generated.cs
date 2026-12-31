// What the C# purr unity writes of a game's types says of itself (compiler/cli/unity_code.c): the icon of a component's
// script, and an assembly a player's build keeps though nothing names it. No game code writes them, and the weaver's
// test has its own (UnityEngine.Loading.cs says why this folder is apart).

namespace UnityEngine
{
    [System.AttributeUsage(System.AttributeTargets.Class)]
    public sealed class IconAttribute : System.Attribute
    {
        public string path { get; }
        public IconAttribute(string path) { this.path = path; }
    }
}

namespace UnityEngine.Scripting
{
    [System.AttributeUsage(System.AttributeTargets.Assembly)]
    public sealed class AlwaysLinkAssemblyAttribute : System.Attribute { }
}
