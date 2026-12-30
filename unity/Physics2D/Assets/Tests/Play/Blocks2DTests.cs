// The Blocks2D scene, played in Unity (Assets/Editor/BlocksSetup2D.cs makes it): bodies whose colliders a CompositeCollider2D
// merges, falling, resting, moving what stands on them and weighing what Unity's own beside them do, though Unity won't let
// the Rigidbody2D a composite requires be removed; and what Unity's physics has of them. The scene is not in Build Settings,
// so it is opened by its path: an editor's test. Unity 6 saved it, and 2022.3 doesn't read which colliders a composite merges.

#if UNITY_EDITOR && UNITY_2023_1_OR_NEWER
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

namespace Yard2D.Tests
{
    public class Blocks2DTests
    {
        const string Scene = "Assets/Scenes/Blocks2D.unity";

        PurrRunner runner;

        IEnumerator Start(PhysicsMirror mirror)
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("BlockTiles"), "the Blocks2D scene has its bodies (Assets/Editor/BlocksSetup2D.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            runner = Runners.Make();
            runner.physicsMirror = mirror;
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            Time.captureDeltaTime = 0;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static readonly string[] Names = { "BlockTiles", "BlockBoxes", "BlockOutline", "BlockEdge", "BlockLift", "BlockRider", "BlockChild" };

        [UnityTest]
        public IEnumerator MergedBodiesGoAndWeighAsUnitysOwn()
        {
            yield return Start(PhysicsMirror.Off);
            var mine = GameObject.Find("Blocker").GetComponent<Blocker2D>();
            var theirs = GameObject.Find("UnityBlocker").GetComponent<UnityBlocker2D>();
            var at = new[] { 15, 59, 120 };
            var (my, their) = (new Vector3[at.Length, Names.Length], new Vector3[at.Length, Names.Length]);
            // Where each side's bodies are at each of those steps of its own, and how they're turned
            bool Seen()
            {
                for (var i = 0; i < at.Length; i++)
                    for (var c = 0; c < Names.Length; c++)
                    {
                        if (mine.ticks <= at[i]) my[i, c] = Placed(Names[c], 0);
                        if (theirs.ticks <= at[i]) their[i, c] = Placed("Unity" + Names[c], 60);
                    }
                return mine.ticks > at[at.Length - 1] && theirs.ticks > at[at.Length - 1];
            }
            Time.captureDeltaTime = Time.fixedDeltaTime; // One step a frame, so each count is seen
            yield return Until(Seen, 60, "120 steps of each side");
            var wrong = new System.Collections.Generic.List<string>();
            for (var i = 0; i < at.Length; i++)
                for (var c = 0; c < Names.Length; c++)
                {
                    var said = $"step {at[i]}, {Names[c]}: the simulation's at {my[i, c]:0.000}, Unity's at {their[i, c]:0.000}";
                    Debug.Log("[measured] " + said);
                    // (falling, a step of either's count is up to 0.15 of a meter)
                    var near = i == 0 ? 0.2f : 0.05f;
                    if (Mathf.Abs(my[i, c].x - their[i, c].x) > near || Mathf.Abs(my[i, c].y - their[i, c].y) > near
                        || Mathf.Abs(Mathf.DeltaAngle(my[i, c].z, their[i, c].z)) > 2) wrong.Add(said);
                }
            foreach (var (what, my1, their1) in new[]
            {
                ("the tiles", mine.tilesWeight, theirs.tilesWeight), ("the boxes", mine.boxesWeight, theirs.boxesWeight),
                ("the outline", mine.outlineWeight, theirs.outlineWeight), ("the edge", mine.edgeWeight, theirs.edgeWeight)
            })
            {
                var said = $"{what}: the simulation's {my1.x:0.000} kg about ({my1.y:0.000}, {my1.z:0.000}), inertia {my1.w:0.000}; Unity's {their1.x:0.000} about ({their1.y:0.000}, {their1.z:0.000}), {their1.w:0.000}";
                Debug.Log("[measured] " + said);
                if (Mathf.Abs(my1.x - their1.x) > 0.001f || Mathf.Abs(my1.y - their1.y) > 0.002f || Mathf.Abs(my1.z - their1.z) > 0.002f
                    || Mathf.Abs(my1.w - their1.w) > 0.01f * their1.w) wrong.Add(said);
            }
            Assert.IsEmpty(wrong, "not as Unity's own:\n" + string.Join("\n", wrong));
            Assert.Less(my[1, 0].y, 0.05f, "the tiles fell from 3 meters to the floor");
            Assert.AreEqual(0.5f, my[1, 2].y, 0.05f, "...and so did the outline");
            Assert.AreEqual(0.5f, my[1, 3].y, 0.05f, "...and the edge");
            Assert.Greater(my[2, 5].x - my[1, 5].x, 1.2f, "the lift took its rider along");
            Assert.AreEqual(0.5f, my[1, 6].y, 0.05f, "the body under a merged level's object rests on that level");
        }

        static Vector3 Placed(string name, float x)
        {
            var at = GameObject.Find(name).transform;
            return new Vector3(at.position.x - x, at.position.y, at.eulerAngles.z);
        }

        // The mirror Off: Unity's physics has nothing of a body of the match's, the Rigidbody2D its composite requires out of
        // it with all it merges; nor of the body under a merged level, while the level is Unity's too, as all scenery is
        [UnityTest]
        public IEnumerator TheMirrorOffLeavesUnityNothingOfAMergedBody()
        {
            yield return Start(PhysicsMirror.Off);
            yield return Until(() => GameObject.Find("Blocker").GetComponent<Blocker2D>().ticks > 60, 30, "the bodies to rest");
            Physics2D.SyncTransforms();
            foreach (var name in new[] { "BlockTiles", "BlockBoxes", "BlockLift", "BlockChild" })
            {
                var at = (Vector2)GameObject.Find(name).transform.position + new Vector2(0.4f, 0.4f);
                Assert.IsEmpty(Physics2D.OverlapPointAll(at).Select(c => c.name), $"Unity's physics has nothing at {name}");
            }
            Assert.IsNotNull(GameObject.Find("BlockTiles").GetComponent<Rigidbody2D>(), "the composite's Rigidbody2D is there");
            Assert.IsNotNull(Physics2D.OverlapPoint(new Vector2(45, -0.5f)), "the merged level is Unity's scenery too");
        }

        // The mirror on: Unity's composite is where the match's body is, for a plain script's queries, and Unity's own
        // physics doesn't pull at it
        [UnityTest]
        public IEnumerator TheMirrorOnHasAMergedBodyWhereTheMatchHasIt()
        {
            yield return Start(PhysicsMirror.WhenAsked);
            yield return Until(() => GameObject.Find("Blocker").GetComponent<Blocker2D>().ticks > 60, 30, "the bodies to rest");
            foreach (var name in new[] { "BlockTiles", "BlockBoxes", "BlockLift", "BlockChild" })
            {
                var body = GameObject.Find(name);
                var found = Physics2D.OverlapPoint((Vector2)body.transform.position + new Vector2(0.4f, 0.4f));
                Assert.IsNotNull(found, $"Unity's physics has {name} at {body.transform.position}");
                Assert.AreSame(body, found.gameObject);
            }
            Assert.AreEqual(RigidbodyType2D.Kinematic, GameObject.Find("BlockTiles").GetComponent<Rigidbody2D>().bodyType);
            Assert.AreEqual(0f, GameObject.Find("BlockTiles").transform.position.y, 0.05f, "the tiles rest where the match has them");
        }
    }
}
#endif
