// The 2D physics project's game: the package's PurrRigidbody2D and 2D colliders, which purr bakes into the simulation's 2D
// physics, the Box2D package, on objects with no script of the game's but
// these: Kicker2D, whose code pushes its box through the PurrRigidbody2D; Looker2D, which asks Physics2D; Coin2D and the
// ball's Lander2D, which hear the simulation's 2D messages; and Landing2D, plain C# on Unity's own ball, which hears
// Unity's. The package's tests play it in Unity
// (Assets/Tests), and nothing here is drawn. Its C# is in the namespace Yard2D: one named Physics2D would hide
// UnityEngine.Physics2D from the code inside it.

using PurrNet.Cheetah;

// The match ticks 40 times a second, its runner's Tick Rate (Assets/Tests/Play/Runners.cs), and falls by Physics 2D's
// gravity (ProjectSettings/Physics2DSettings.asset, 12 meters a second each second), which purr reads as it builds
// (Library/Purr/UnityProject.purr). No scene is declared: the match starts in
// Unity's, Build Settings' only one (Assets/Scenes/Physics2D.unity).
[assembly: Settings(title = "Physics2D", maxPlayers = 1)]
