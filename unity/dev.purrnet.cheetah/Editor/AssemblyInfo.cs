using System.Runtime.CompilerServices;

// The identities project's editor tests (unity/Identities) ask where a message of purr's is said, and which
// assemblies' C# isn't lowered
[assembly: InternalsVisibleTo("Identities.EditorTests")]
// The physics project's (unity/Physics) ask what a component's own menu makes (PurrBodies)
[assembly: InternalsVisibleTo("Physics.EditorTests")]
// ...and the 2D physics project's time the export of a level's tilemaps and composites (PurrShapes2D)
[assembly: InternalsVisibleTo("Physics2D.EditorTests")]
// ...and the navigation project's (unity/Navigation) what an agent's own menu makes (PurrAgentMenu)
[assembly: InternalsVisibleTo("Navigation.EditorTests")]
// ...and the tilemaps project's (unity/Tilemaps) what the editor exports of one (PurrTiles)
[assembly: InternalsVisibleTo("Tilemaps.EditorTests")]
// The Android build step (Editor/Android), which is compiled only while Android is the build target, asks the
// player's build processor which CPUs purr builds for
[assembly: InternalsVisibleTo("PurrNet.Cheetah.Editor.Android")]
// unity/tests/consensus/runner.mjs's editor steps
[assembly: InternalsVisibleTo("RunnerRooms.Editor")]
