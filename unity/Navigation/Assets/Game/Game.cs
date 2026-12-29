// The navigation project's game: the NavMeshes baked in Unity's editor, asked by simulated code (Navigation.FindPath,
// Nearest, Raycast) on a level that's moved and turned, on a prefab the match spawns, for two agent types and by area. Its
// tests ask Unity's own NavMesh the same and hold the two together (Assets/Tests).

using PurrNet.Cheetah;

[assembly: Settings(title = "Navigation", maxPlayers = 4)]
