// The attribute of Unity's that marks code run as an assembly loads, forwarded as Unity 7000's core module forwards
// it: it is declared in ../Scripting. (RequireComponent and DisallowMultipleComponent, which the post-processor writes
// onto a game's classes, are the stand-ins' own, which the package's physics components are marked with:
// compiler/csharp/UnityStubs/UnityEngine.Objects.cs)

using System.Runtime.CompilerServices;

[assembly: TypeForwardedTo(typeof(UnityEngine.RuntimeInitializeOnLoadMethodAttribute))]
[assembly: TypeForwardedTo(typeof(UnityEngine.RuntimeInitializeLoadType))]
