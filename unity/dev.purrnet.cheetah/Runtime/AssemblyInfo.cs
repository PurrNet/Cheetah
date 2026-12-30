using System.Runtime.CompilerServices;

// The runtime for game C# reaches what the runner keeps of an entity's GameObject, and is told as one starts and stops
// showing an entity (PurrIdentities): this assembly doesn't reference the API the game's classes derive from
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Runtime.CSharp")]
// The API reads and writes a packet's fields by their places (PurrFieldAt)
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Api")]
// The editor's half says when the build's prefabs and scenes may have been written again (PurrRunner.MapSerial)
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Editor")]
// The adapter to PurrNet's transports (Runtime/Transports, compiled where the project has PurrNet's package) says
// what carries the matches of a runner that was given no network (PurrRunner.FindNetwork)
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Transports")]
// The identities project's tests (unity/Identities) count what a frame makes and read what the runner keeps
[assembly: InternalsVisibleTo("Identities.Tests")]
[assembly: InternalsVisibleTo("Identities.Record")]
[assembly: InternalsVisibleTo("Identities.EditorTests")]
// The physics project's tests (unity/Physics) read the runner's tick and what UnityOnlyPhysics counts
[assembly: InternalsVisibleTo("Physics.Tests")]
[assembly: InternalsVisibleTo("Physics.EditorTests")]
// The 2D physics project's tests (unity/Physics2D), the same
[assembly: InternalsVisibleTo("Physics2D.Tests")]
[assembly: InternalsVisibleTo("Physics2D.EditorTests")]
// The porter's and the transports' tests make their own runners (PurrRunner.LaterRunners)
[assembly: InternalsVisibleTo("Porter.Tests")]
[assembly: InternalsVisibleTo("MatchTransport.Tests")]
// unity/tests/consensus/runner.mjs's editor steps
[assembly: InternalsVisibleTo("RunnerRooms.Editor")]
// A player's build goes through this assembly whatever names it, and keeps what Unity calls of it as a player starts
// (Runtime/CSharp/AssemblyInfo.cs says why)
[assembly: UnityEngine.Scripting.AlwaysLinkAssembly]
