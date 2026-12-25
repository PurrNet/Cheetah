// The porter's project: one MonoBehaviour, Walker, on a prefab with values
// the Inspector gave it and twice in a scene, one of them with a value of its own. Its test makes Walker simulated with
// the package's own "Make Simulated" function, as a developer would from its menu, and plays the match. Nothing here is
// drawn.

using PurrNet.Cheetah;

// No scene is declared: the match starts in Unity's, Build Settings' only one (Assets/Scenes/Port.unity).
[assembly: Settings(title = "Porter", maxPlayers = 1)]
