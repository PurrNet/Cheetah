// What the port left of the project, after it ran (Steps.Port) and Unity compiled and purr built the game: Walker is a
// simulated class, the analyzer lowered it, and the prefab and the scene still have their Walker, the script they name
// by its .meta's GUID, with the values the Inspector gave them, read as Unity serialized them.

using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Porter.EditorTests
{
    public class PortedTests
    {
        const string PrefabPath = "Assets/Prefabs/Walker.prefab";
        const string ScenePath = "Assets/Scenes/Port.unity";

        [Test]
        public void WalkerIsSimulatedAndLowered()
        {
            Assert.IsTrue(typeof(SimulatedIdentity).IsAssignableFrom(typeof(Walker)), "the port made Walker a SimulatedIdentity");
            var lowered = System.IO.Path.Combine(PurrSettings.ProjectFolder, "Library/Purr/csharp/Porter.Game.purr");
            FileAssert.Exists(lowered, "Unity's compile lowered the game's assembly");
            StringAssert.Contains("component Walker", System.IO.File.ReadAllText(lowered));
        }

        [Test]
        public void ThePrefabKeepsItsScriptAndItsValues()
        {
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(PrefabPath);
            Assert.IsNotNull(prefab, PrefabPath);
            Assert.AreEqual(0, GameObjectUtility.GetMonoBehavioursWithMissingScriptCount(prefab), "no component of the prefab lost its script");
            var walker = prefab.GetComponent<Walker>();
            Assert.IsNotNull(walker, "the prefab's component is still a Walker");
            var serialized = new SerializedObject(walker);
            Assert.AreEqual(2.5f, serialized.FindProperty("speed").floatValue, "the speed the Inspector gave the prefab");
            Assert.AreEqual(7, serialized.FindProperty("steps").intValue, "the steps the Inspector gave the prefab");
        }

        [Test]
        public void TheScenesWalkersKeepTheirValuesAndTheirOverride()
        {
            EditorSceneManager.OpenScene(ScenePath, OpenSceneMode.Single);
            foreach (var (name, speed) in new[] { ("Walker", 2.5f), ("FastWalker", 4f) })
            {
                var placed = GameObject.Find(name);
                Assert.IsNotNull(placed, $"the scene has {name}");
                Assert.AreEqual(0, GameObjectUtility.GetMonoBehavioursWithMissingScriptCount(placed), $"{name}'s Walker kept its script");
                var serialized = new SerializedObject(placed.GetComponent<Walker>());
                Assert.AreEqual(speed, serialized.FindProperty("speed").floatValue, $"{name}'s speed");
                Assert.AreEqual(7, serialized.FindProperty("steps").intValue, $"{name}'s steps, the prefab's");
            }
        }
    }
}
