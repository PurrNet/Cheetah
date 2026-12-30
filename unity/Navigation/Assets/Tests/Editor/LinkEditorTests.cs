// A NavMeshLink in an Inspector in Play, what's said of one, and the links in the NavMeshes the editor exports

using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using Unity.AI.Navigation;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.TestTools;
using Directory = System.IO.Directory;
using File = System.IO.File;

#pragma warning disable CS0618 // Unity's older OffMeshLink, which scenes still have

public class LinkEditorTests
{
    const string Scene = "Assets/Scenes/Links.unity";

    static IEnumerator Frames(int count)
    {
        for (var i = 0; i < count; i++) yield return null;
    }

    static string Exported(string mesh)
    {
        const string folder = "Temp/Links";
        if (Directory.Exists(folder)) Directory.Delete(folder, true);
        Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(AssetDatabase.LoadAssetAtPath<NavMeshData>($"Assets/NavMeshes/{mesh}.asset"), out string guid, out long id));
        Assert.IsTrue(PurrNavMeshes.Export(folder, guid, id), "it's exported");
        return File.ReadAllText(Directory.GetFiles(folder, "*.navmesh").Single());
    }

    // Those the bake made down the cliff, each one way. A NavMesh with none is exported as it always was
    [Test]
    public void AnExportHasTheLinksTheBakeMade()
    {
        StringAssert.DoesNotContain("links", Exported("Yard"));
        var links = Regex.Matches(Exported("Cliff"), @"\{ ""start"": \[(\S+),(\S+),(\S+)\], ""end"": \[(\S+),(\S+),(\S+)\], ""bothWays"": false, ""area"": 2, ""mask"": 4, ""reach"": 0.5, ""rise"": -1, ""single"": true, ""kind"": 1 \}");
        Assert.AreEqual(new SerializedObject(AssetDatabase.LoadAssetAtPath<NavMeshData>("Assets/NavMeshes/Cliff.asset")).FindProperty("m_OffMeshLinks").arraySize, links.Count);
        Assert.Greater(links.Count, 2);
        float Of(System.Text.RegularExpressions.Match link, int part) => float.Parse(link.Groups[part].Value, System.Globalization.CultureInfo.InvariantCulture);
        foreach (System.Text.RegularExpressions.Match link in links) Assert.Greater(Of(link, 2) - Of(link, 5), 2.5f, "it goes down");
    }

    static void Change(UnityEngine.Object of, Action<SerializedObject> change)
    {
        var serialized = new SerializedObject(of);
        change(serialized);
        serialized.ApplyModifiedProperties();
        Undo.FlushUndoRecordObjects();
    }

    [UnityTest]
    public IEnumerator ALinkInTheInspectorIsTheMatchs()
    {
        Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        Assert.IsTrue(PurrObjectHints.Load(120), "purr answers what the bake does with each kind of component");
        EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
        foreach (var (name, kind) in new[] { ("Plank", "NavMeshLink"), ("Older", "OffMeshLink") })
        {
            var hint = PurrObjectHints.Of(GameObject.Find(name));
            Assert.AreEqual("An entity of the match: its link from one NavMesh to another", hint.entityLine);
            CollectionAssert.Contains(hint.rows.Select(r => r.Line).ToList(), kind + " (Simulated): a way over for the match's agents, where simulated code walks a NavMesh");
        }
        yield return new EnterPlayMode();
        {
            Bridge bridge = null;
            IEnumerator Until(Func<bool> so, string what)
            {
                var started = EditorApplication.timeSinceStartup;
                while (!so())
                {
                    Assert.Less(EditorApplication.timeSinceStartup - started, 60, what);
                    yield return null;
                }
            }
            yield return Until(() => PurrRunner.current != null && PurrRunner.current.running && GameObject.Find("Bridge") is GameObject shown && (bridge = shown.GetComponent<Bridge>()) != null
                && GameObject.Find("Walker").GetComponent<Guard>().trail.Count > 5, "the match starts");
            var runner = PurrRunner.current;
            var older = GameObject.Find("Older").GetComponent<OffMeshLink>();
            Assert.IsTrue(PurrInspectedBodies.Is(bridge.link) && PurrInspectedBodies.Is(bridge.other) && PurrInspectedBodies.Is(older));
            Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
            yield return Frames(2);
            // Both links of one object: each change is that link's alone
#if UNITY_6000_0_OR_NEWER
            const string on = "m_Activated";
#else
            const string on = "m_Enabled"; // (All it has before Unity 6)
#endif
            Change(bridge.link, s => s.FindProperty(on).boolValue = false);
            Change(bridge.other, s =>
            {
                s.FindProperty("m_StartPoint").vector3Value += Vector3.up * 0.25f;
                s.FindProperty("m_Width").floatValue = 2;
                s.FindProperty("m_Bidirectional").boolValue = false;
                s.FindProperty("m_AutoUpdatePosition").boolValue = true;
#if UNITY_6000_0_OR_NEWER
                s.FindProperty("m_IsOverridingCost").boolValue = true;
                s.FindProperty("m_CostModifier").floatValue = 3;
#else
                s.FindProperty("m_CostModifier").intValue = 3;
#endif
            });
            Change(older, s => s.FindProperty("m_CostOverride").floatValue = 2);
            var start = bridge.other.startPoint;
            yield return Frames(3);
            Assert.IsTrue(runner.Resume());
            var trail = GameObject.Find("Walker").GetComponent<Guard>().trail;
            var ticks = trail.Count;
            yield return Until(() => trail.Count > ticks + 60, "the match goes on");
            Assert.IsFalse(new SerializedObject(bridge.link).FindProperty(on).boolValue, "it's the match's, which would have changed it back");
            Assert.AreEqual(0, bridge.link.width);
            Assert.IsTrue(new SerializedObject(bridge.other).FindProperty(on).boolValue);
            Assert.AreEqual(start, bridge.other.startPoint);
            Assert.AreEqual(2, bridge.other.width);
            Assert.IsFalse(bridge.other.bidirectional);
            Assert.IsTrue(bridge.other.autoUpdate);
            Assert.AreEqual(3, bridge.other.costModifier);
            Assert.AreEqual(2, older.costOverride);
            Guard walker = GameObject.Find("Walker").GetComponent<Guard>(), second = GameObject.Find("Second").GetComponent<Guard>();
            walker.Go();
            second.Go();
            yield return Until(() => Vector3.Distance(second.transform.position - Vector3.up, second.goal) < 0.1f, "who has a link to go over");
            Assert.Greater(Vector3.Distance(walker.transform.position, walker.goal), 10, "nobody goes over the one that's off");

#if UNITY_6000_0_OR_NEWER
            // An end at what isn't in the match is said, and is as it was
            var alone = new GameObject("Alone");
            LogAssert.Expect(LogType.Warning, new Regex("Start Transform of Bridge's NavMeshLink wasn't changed in the match: Alone isn't an object of the match"));
            Change(bridge.link, s => s.FindProperty("m_StartTransform").objectReferenceValue = alone.transform);
            Assert.IsTrue(bridge.link.startTransform == null);
#endif
        }
        yield return new ExitPlayMode();
    }
}
