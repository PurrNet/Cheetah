// What is above an object at the top of a Unity scene: nothing, though the match has the scene's own entity over it. Its
// `transform.parent` is null and its `transform.root` is itself, so two objects of a scene have two roots, as in Unity. One
// in a plain GameObject, a folder of a scene, has that above it, and so it does here, though the match has nothing of it.
// Lowered as an assembly of a Unity project is (project.txt), which is what has scenes; bake.purr is what the build
// declares, objects.tprefab what it writes of the scene, and compiler/tests/e2e/identity_scene_top_scene.purr what makes
// it. Run in compiler/tests/e2e/identity_scene_top_test.c.

using PurrNet.Cheetah;

[assembly: Settings(title = "Top", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }
