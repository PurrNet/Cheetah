// The Route scene, played in Unity (Assets/Game/Route.cs; the scene is Unity's own bytes, made by
// Assets/Editor/RouteSetup.cs): what is under an object, asked by the simulation's code and by Unity of the same
// objects. The Route's points are empty children with no script,
// which are in the match because Route asks what is under its object; its OnEarlySpawned keeps them in a static array, as the
// corpus's Waypoints.cs does; the Stops under it are found depth first; and objects are found by their names. Each
// number the simulation's code writes is compared with Unity's own answer.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class RouteTests
    {
        const string Scene = "Assets/Scenes/Route.unity";

        PurrRunner runner;
        Route route;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            route = Object.FindAnyObjectByType<Route>();
            Assert.IsNotNull(route, "the Route scene has the Route");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(route.gameObject) && route.count > 0, 30, "the match to show the Route and run its Look");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator TheChildrenWithNoScriptAreInTheMatchInUnitysOrder()
        {
            var points = route.transform;
            Assert.AreEqual(3, points.childCount, "the scene has three points under the Route");
            Assert.AreEqual(points.childCount, route.count, "transform.childCount in the simulation is Unity's");
            Assert.AreEqual(points.childCount, route.kept, "OnEarlySpawned kept every child in the static array");
            var children = 0;
            for (var i = 0; i < points.childCount; i++) children = children * 10 + points.GetChild(i).GetComponentInChildren<Stop>(true).n;
            Assert.AreEqual(123, children, "Unity's children are P0 (Sign under it), P1 and P2 (Post under it), in that order");
            Assert.AreEqual(children, route.children, "GetChild(i) in the simulation is Unity's child i");
            Assert.AreEqual(children, route.kepts, "the static array's points are the children, in Unity's order");
            // The empty points are entities the match shows, and an object with no entity above it is not
            yield return Until(() => Shown(points.GetChild(0).gameObject) && Shown(points.GetChild(2).gameObject), 30, "the match to show P0 and P2");
            var pebble = GameObject.Find("Pebble");
            Assert.IsNotNull(pebble, "the scene has the Pebble");
            Assert.IsFalse(Shown(pebble), "the Pebble, under no entity, is no entity of the match");
        }

        [UnityTest]
        public IEnumerator TheStopsUnderTheRouteAreFoundAsUnityFindsThem()
        {
            var found = 0;
            foreach (var stop in route.GetComponentsInChildren<Stop>()) found = found * 10 + stop.n;
            Assert.AreEqual(123, found, "Unity finds Sign, P1 and Post, depth first, and not Far");
            Assert.AreEqual(found, route.stops, "GetComponentsInChildren<Stop>() in the simulation finds them in Unity's order");
            Assert.AreEqual(route.GetComponentInChildren<Stop>().n, route.nearest, "...and GetComponentInChildren<Stop>() Unity's first");
            yield break;
        }

        [UnityTest]
        public IEnumerator ObjectsFoundByTheirNamesAreTheOnesUnityFinds()
        {
            Assert.AreEqual(3, route.transform.Find("P2/Post").GetComponent<Stop>().n, "Unity finds the Post under P2");
            Assert.AreEqual(3, route.post, "transform.Find(\"P2/Post\") in the simulation finds it");
            Assert.AreEqual(9, GameObject.Find("Far").GetComponent<Stop>().n, "Unity finds Far, under no Route");
            Assert.AreEqual(9, route.far, "GameObject.Find(\"Far\") in the simulation finds it");
            var loose = GameObject.Find("/Loose");
            Assert.IsNotNull(loose, "Unity finds Loose at the top of the scene");
            Assert.AreEqual(1, route.loose, "GameObject.Find(\"/Loose\") in the simulation finds it, an object with no script");
            Assert.AreEqual(route.transform.Find("P1").GetSiblingIndex(), route.at, "GetSiblingIndex() in the simulation is Unity's");
            Assert.AreEqual(1, route.at, "P1 is the second of the Route's points");
            // Loose is an entity the match shows, because the code finds it; the Pebble under it, which none finds, is not
            yield return Until(() => Shown(loose), 30, "the match to show Loose");
            Assert.IsFalse(Shown(GameObject.Find("Pebble")), "the Pebble, on no path the code finds, is no entity of the match");
        }

        [UnityTest]
        public IEnumerator AnEmptyObjectAFieldIsSetToIsInTheMatch()
        {
            Assert.AreEqual(1, route.goal.GetComponents<Component>().Count(each => !(each is PurrEntity)), "the scene's Goal has its Transform and nothing else");
            Assert.AreEqual(7, Mathf.RoundToInt(route.goal.position.x), "Unity has the Goal at 7");
            yield return Until(() => route.goalAt != 0, 30, "the simulation to read the Goal");
            Assert.AreEqual(7, route.goalAt, "the simulation reads the place the scene has the Goal at, under a plain object");
            yield return Until(() => Shown(route.goal.gameObject), 30, "the match to show the Goal");
            Assert.IsFalse(Shown(route.goal.parent.gameObject), "the Yard above it, which no field names, is no entity of the match");
        }
    }
}
#endif
