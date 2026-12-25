// The physics project's game: the package's PurrRigidbody and colliders, which purr bakes into the simulation's physics,
// on objects with no script of the game's, and a dropper whose
// command makes more. The package's tests play it in Unity (Assets/Tests), and nothing here is drawn. Its C# is in
// the namespace Yard: one named Physics would hide UnityEngine.Physics from the code inside it.

using PurrNet.Cheetah;

// The match ticks 40 times a second, its runner's Tick Rate (Assets/Tests/Play/Runners.cs), and falls by the project's
// gravity (ProjectSettings/DynamicsManager.asset, 12 meters a second each second), which purr reads as it builds
// (Library/Purr/UnityProject.purr). No scene is declared: the match starts in
// Unity's, Build Settings' only one (Assets/Scenes/Physics.unity).
[assembly: Settings(title = "Physics", maxPlayers = 1)]
