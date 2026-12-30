// A NavMeshObstacle in an Inspector in Play, what's said of one, and the NavMeshes the editor exports beside those that carve

using System;
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.TestTools;
using Directory = System.IO.Directory;
using File = System.IO.File;

public class ObstacleEditorTests
{
    const string Scene = "Assets/Scenes/Obstacles.unity", House = "Assets/NavMeshes/House.asset";

    static IEnumerator Frames(int count)
    {
        for (var i = 0; i < count; i++) yield return null;
    }

    static string Exported(string folder)
    {
        if (Directory.Exists(folder)) Directory.Delete(folder, true);
        var data = AssetDatabase.LoadAssetAtPath<NavMeshData>(House);
        Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(data, out string guid, out long id));
        Assert.IsTrue(PurrNavMeshes.Export(folder, guid, id), "it's exported");
        return File.ReadAllText(Directory.GetFiles(folder, "*.navmesh").Single());
    }

    // The match cuts its obstacles' holes itself, so an export has none, though those of the open scene carve
    [UnityTest]
    public IEnumerator AnExportHasNoHoles()
    {
        var folder = "Temp/Obstacles";
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        yield return Frames(2);
        var alone = Exported(folder);
        StringAssert.Contains(", \"radius\": 0.5, \"height\": 2,\n", alone, "who walks it");
        var scene = EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
        yield return Frames(5);
        var door = GameObject.Find("Guard's door").GetComponent<Door>().blocks;
        Assert.IsTrue(door.carving);
        Assert.AreEqual(alone, Exported(folder), "beside obstacles that carve");
        Assert.IsTrue(door.carving, "and they carve again");
        Assert.IsFalse(scene.isDirty, "with nothing to save");
        yield return Frames(3);
        var way = new NavMeshPath();
        NavMesh.CalculatePath(door.transform.position - door.transform.right * 3, door.transform.position + door.transform.right * 3, NavMesh.AllAreas, way);
        Assert.AreEqual(NavMeshPathStatus.PathPartial, way.status, "the door shuts Unity's own way as before");
    }

    static void Change(UnityEngine.Object of, Action<SerializedObject> change)
    {
        var serialized = new SerializedObject(of);
        change(serialized);
        serialized.ApplyModifiedProperties();
        Undo.FlushUndoRecordObjects();
    }

    [UnityTest]
    public IEnumerator AnObstacleInTheInspectorIsTheMatchs()
    {
        Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        Assert.IsTrue(PurrObjectHints.Load(120), "purr answers what the bake does with each kind of component");
        EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
        // What the build made of it
        var hint = PurrObjectHints.Of(GameObject.Find("Guard's crate"));
        Assert.AreEqual("An entity of the match: its NavMeshObstacle", hint.entityLine);
        CollectionAssert.Contains(hint.rows.Select(r => r.Line).ToList(), "NavMeshObstacle (Simulated): in the way of the match's agents, where simulated code walks a NavMesh");
        CollectionAssert.Contains(PurrObjectHints.Of(GameObject.Find("Guard")).rows.Select(r => r.Line).ToList(), "PurrNavMeshAgent (Simulated): walks the match's NavMeshes to where simulated code sends it");
        yield return new EnterPlayMode();
        {
            Guard guard = null;
            var started = EditorApplication.timeSinceStartup;
            IEnumerator Until(Func<bool> so, string what)
            {
                started = EditorApplication.timeSinceStartup;
                while (!so())
                {
                    Assert.Less(EditorApplication.timeSinceStartup - started, 60, what);
                    yield return null;
                }
            }
            yield return Until(() => PurrRunner.current != null && PurrRunner.current.running && GameObject.Find("Guard") is GameObject shown && (guard = shown.GetComponent<Guard>()).trail.Count > 5, "the match starts");
            var obstacle = GameObject.Find("Guard's door").GetComponent<Door>().blocks;
            var runner = PurrRunner.current;
            guard.Go();
            yield return Until(() => guard.GetComponent<PurrNavMeshAgent>().hasPath, "it's sent");
            Assert.AreEqual(Navigation.PathStatus.Partial, guard.GetComponent<PurrNavMeshAgent>().pathStatus, "the door is shut");
            Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
            yield return Frames(2);
            // A door half as wide leaves a way beside it
            PurrInspected.Fill(obstacle.gameObject);
            Change(obstacle, s =>
            {
                s.FindProperty("m_Extents").vector3Value = new Vector3(0.5f, 0.5f, 0.1f);
                s.FindProperty("m_Center").vector3Value = new Vector3(0, 0, 0.4f);
                s.FindProperty("m_CarveOnlyStationary").boolValue = false;
                s.FindProperty("m_MoveThreshold").floatValue = 0.25f;
                s.FindProperty("m_TimeToStationary").floatValue = 2;
            });
            yield return Frames(3);
            Assert.IsTrue(runner.Resume());
            var ticks = guard.trail.Count;
            yield return Until(() => guard.trail.Count > ticks + 60, "the match goes on");
            Assert.AreEqual(new Vector3(1, 1, 0.2f), obstacle.size, "it's the match's, which would have changed it back");
            Assert.AreEqual(new Vector3(0, 0, 0.4f), obstacle.center);
            Assert.IsFalse(obstacle.carveOnlyStationary);
            Assert.AreEqual(0.25f, obstacle.carvingMoveThreshold);
            Assert.AreEqual(2, obstacle.carvingTimeToStationary);
            yield return Until(() => Vector3.Distance(guard.transform.position - Vector3.up, guard.goal) < 0.1f, "the guard goes through beside it");

            // Turned off, and read again as the object is looked at
            Assert.IsTrue(runner.Pause());
            yield return Frames(2);
            PurrInspected.Fill(obstacle.gameObject);
            Change(obstacle, s => s.FindProperty("m_Enabled").boolValue = false);
            yield return Frames(3);
            var stale = new SerializedObject(obstacle);
            stale.FindProperty("m_Extents").vector3Value = Vector3.one;
            stale.FindProperty("m_Enabled").boolValue = true;
            stale.ApplyModifiedPropertiesWithoutUndo();
            PurrInspected.Fill(obstacle.gameObject);
            stale.Update();
            Assert.AreEqual(new Vector3(0.5f, 0.5f, 0.1f), stale.FindProperty("m_Extents").vector3Value);
            Assert.IsFalse(stale.FindProperty("m_Enabled").boolValue);
        }
        yield return new ExitPlayMode();
    }
}
