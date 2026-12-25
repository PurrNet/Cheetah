// Prefabs kept where a Unity developer keeps them beside a field of their own: in a class of the game's data
// (`[Serializable] class BuildOption { public Unit prefab; public int cost; }`, an array of them set in the
// Inspector) and in an array (`public Unit[] unitPrefabs;`, `public GameObject[] cratePrefabs;`). A data class keeps
// a prefab as a struct does and an array of prefabs is a list of them; objects.tprefab is what the bake would write.

using PurrNet.Cheetah;

[assembly: Settings(title = "Kept prefabs", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
