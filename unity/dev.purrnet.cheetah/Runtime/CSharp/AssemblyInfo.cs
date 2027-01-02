// A player's build (managed stripping at any level but its lowest) leaves out an assembly no kept assembly names,
// before it looks for the methods Unity calls as a player starts. A game written as simulated classes names the API
// and never this assembly, whose PurrIdentities makes the runner for a scene of them and is told of each object by
// it: with this, the assembly is always gone through, and what Unity calls of it is kept (unity/tests/players.mjs).
[assembly: UnityEngine.Scripting.AlwaysLinkAssembly]
// The identities project's editor tests ask what the Inspector's field of an interface takes (PurrThroughDrawer)
[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("Identities.EditorTests")]
// The physics project's tests have a job write a crowd's bones (PurrBonesShown)
[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("Physics.Tests")]
