// A NavMeshAgent made the package's by its menu, and a PurrNavMeshAgent in an Inspector in Play

using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

public class AgentEditorTests
{
    [RequireComponent(typeof(NavMeshAgent))]
    sealed class Needs : MonoBehaviour { }

    static NavMeshAgent Unitys(string name)
    {
        var agent = new GameObject(name).AddComponent<NavMeshAgent>();
        agent.agentTypeID = NavMesh.GetSettingsByIndex(1).agentTypeID;
        agent.baseOffset = 0.5f;
        agent.speed = 6;
        agent.angularSpeed = 240;
        agent.acceleration = 20;
        agent.stoppingDistance = 1.5f;
        agent.autoBraking = false;
        agent.radius = 0.75f;
        agent.height = 3;
        agent.obstacleAvoidanceType = ObstacleAvoidanceType.MedQualityObstacleAvoidance;
        agent.avoidancePriority = 20;
        agent.areaMask = 1 | 1 << 3;
        agent.autoRepath = false;
        agent.enabled = false;
        return agent;
    }

    // Added to an object, it has the size Unity's has there
    [TestCase(PrimitiveType.Capsule)]
    [TestCase(PrimitiveType.Cube)]
    [TestCase(PrimitiveType.Quad)]
    public void OneAddedFitsItsObject(PrimitiveType type)
    {
        GameObject one = GameObject.CreatePrimitive(type), other = GameObject.CreatePrimitive(type);
        one.transform.localScale = other.transform.localScale = new Vector3(1, 2, 1);
        var unitys = one.AddComponent<NavMeshAgent>();
        var made = other.AddComponent<PurrNavMeshAgent>();
        Assert.AreEqual(unitys.baseOffset, made.baseOffset, 0.001f);
        Assert.AreEqual(unitys.height, made.height, 0.001f);
        Assert.AreEqual(unitys.radius, made.radius, 0.001f);
        Object.DestroyImmediate(one);
        Object.DestroyImmediate(other);
    }

    [Test]
    public void OneAddedToAnObjectThatIsntDrawnHasUnitysDefaults()
    {
        var made = new GameObject().AddComponent<PurrNavMeshAgent>();
        Assert.AreEqual((0f, 2f, 0.5f), (made.baseOffset, made.height, made.radius));
        Object.DestroyImmediate(made.gameObject);
    }

    static void Same(PurrNavMeshAgent made)
    {
        Assert.AreEqual("Large", made.agentType);
        Assert.AreEqual(0.5f, made.baseOffset);
        Assert.AreEqual(6, made.speed);
        Assert.AreEqual(240, made.angularSpeed);
        Assert.AreEqual(20, made.acceleration);
        Assert.AreEqual(1.5f, made.stoppingDistance);
        Assert.IsFalse(made.autoBraking);
        Assert.AreEqual(0.75f, made.radius);
        Assert.AreEqual(3, made.height);
        Assert.AreEqual(ObstacleAvoidanceType.MedQualityObstacleAvoidance, made.obstacleAvoidanceType);
        Assert.AreEqual(20, made.avoidancePriority);
        Assert.AreEqual(1 | 1 << 3, made.areaMask);
        Assert.IsFalse(made.autoRepath);
        Assert.IsFalse(made.enabled);
    }

    [Test]
    public void MakeSimulatedKeepsTheSettings()
    {
        var agent = Unitys("Enemy");
        var on = agent.gameObject;
        try
        {
            Same((PurrNavMeshAgent)PurrAgentMenu.MakeSimulated(agent, false));
            Assert.IsNull(on.GetComponent<NavMeshAgent>(), "Unity's is gone");
        }
        finally
        {
            Object.DestroyImmediate(on);
        }
    }

    [Test]
    public void AnAgentAnotherComponentNeedsStaysTurnedOff()
    {
        var agent = Unitys("Enemy");
        agent.gameObject.AddComponent<Needs>();
        try
        {
            LogAssert.Expect(LogType.Warning, new Regex("Enemy's NavMeshAgent wasn't removed, because Needs requires it"));
            Same((PurrNavMeshAgent)PurrAgentMenu.MakeSimulated(agent, false));
            Assert.IsFalse(agent.enabled);
        }
        finally
        {
            Object.DestroyImmediate(agent.gameObject);
        }
    }

    // A variant of the prefab and one placed in a scene have what they changed (PurrOverrides; the Physics project's
    // MakeSimulatedPrefabTests has the rest)
    [Test]
    public void AVariantsAgentKeepsItsOwn()
    {
        const string folder = "Assets/MakeSimulatedAgents";
        static void Set(GameObject o, float speed, int priority, bool on)
        {
            var agent = new SerializedObject(o.GetComponent<NavMeshAgent>());
            agent.FindProperty("m_Speed").floatValue = speed;
            agent.FindProperty("avoidancePriority").intValue = priority;
            agent.FindProperty("m_Enabled").boolValue = on;
            agent.ApplyModifiedPropertiesWithoutUndo();
        }
        static void Is(GameObject o, float speed, int priority, bool on)
        {
            var agent = new SerializedObject(o.GetComponent<PurrNavMeshAgent>());
            Assert.AreEqual((speed, priority, on), (agent.FindProperty("m_Speed").floatValue, agent.FindProperty("m_AvoidancePriority").intValue, agent.FindProperty("m_Enabled").boolValue), o.name);
            Assert.IsFalse(o.TryGetComponent<NavMeshAgent>(out _), $"{o.name}'s NavMeshAgent is gone");
        }
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        AssetDatabase.CreateFolder("Assets", "MakeSimulatedAgents");
        try
        {
            var made = new GameObject("Enemy", typeof(NavMeshAgent));
            Set(made, 3, 40, false);
            var enemy = PrefabUtility.SaveAsPrefabAsset(made, folder + "/Enemy.prefab");
            Object.DestroyImmediate(made);
            var boss = (GameObject)PrefabUtility.InstantiatePrefab(enemy);
            Set(boss, 6, 20, true);
            PrefabUtility.SaveAsPrefabAsset(boss, folder + "/Boss.prefab");
            Object.DestroyImmediate(boss);
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(enemy);
            Set(placed, 9, 10, true);

            PurrAgentMenu.MakeSimulated(enemy.GetComponent<NavMeshAgent>(), true);
            AssetDatabase.SaveAssets();
            Is(enemy, 3, 40, false);
            Is(AssetDatabase.LoadAssetAtPath<GameObject>(folder + "/Boss.prefab"), 6, 20, true);
            Is(placed, 9, 10, true);
        }
        finally
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            AssetDatabase.DeleteAsset(folder);
        }
    }

    // A box the package's has none of. Unticked, it asked for something the match's agents don't do
    [Test]
    public void WhatTheMatchsAgentsDontDoIsSaid()
    {
        var agent = Unitys("Enemy");
        agent.autoTraverseOffMeshLink = false;
        var on = agent.gameObject;
        try
        {
            LogAssert.Expect(LogType.Warning, new Regex("Enemy's Auto Traverse Off Mesh Link was off"));
            Same((PurrNavMeshAgent)PurrAgentMenu.MakeSimulated(agent, false));
        }
        finally
        {
            Object.DestroyImmediate(on);
        }
    }

    static IEnumerator Frames(int count)
    {
        for (var i = 0; i < count; i++) yield return null;
    }

    static void Change(Object of, Action<SerializedObject> change)
    {
        var serialized = new SerializedObject(of);
        change(serialized);
        serialized.ApplyModifiedProperties();
        Undo.FlushUndoRecordObjects();
    }

    [UnityTest]
    public IEnumerator AnAgentInTheInspectorIsTheMatchs()
    {
        Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        EditorSceneManager.OpenScene("Assets/Scenes/Agents.unity", OpenSceneMode.Single);
        yield return new EnterPlayMode();
        {
            PurrNavMeshAgent agent = null;
            var started = EditorApplication.timeSinceStartup;
            while (true)
            {
                var shown = GameObject.Find("Walker");
                agent = shown != null ? shown.GetComponent<PurrNavMeshAgent>() : null;
                var r = PurrRunner.current;
                if (r != null && r.running && agent != null && !r.EntityOf(shown).IsNull && agent.hasPath) break;
                Assert.Less(EditorApplication.timeSinceStartup - started, 60, "the match shows the Walker");
                yield return null;
            }
            var runner = PurrRunner.current;
            Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
            yield return Frames(2);
            PurrInspected.Fill(agent.gameObject);
            Change(agent, s =>
            {
                s.FindProperty("m_Speed").floatValue = 9;
                s.FindProperty("m_StoppingDistance").floatValue = 2;
                s.FindProperty("m_AutoBraking").boolValue = false;
                s.FindProperty("m_ObstacleAvoidanceType").intValue = (int)ObstacleAvoidanceType.LowQualityObstacleAvoidance;
                s.FindProperty("m_AvoidancePriority").intValue = 7;
                s.FindProperty("m_WalkableMask").intValue = ~(1 << 3);
                s.FindProperty("m_AutoRepath").boolValue = false;
            });
            yield return Frames(2);
            Assert.AreEqual(9, agent.speed, "the match's speed");
            Assert.AreEqual(2, agent.stoppingDistance);
            Assert.IsFalse(agent.autoBraking);
            Assert.AreEqual(ObstacleAvoidanceType.LowQualityObstacleAvoidance, agent.obstacleAvoidanceType);
            Assert.AreEqual(7, agent.avoidancePriority);
            Assert.AreEqual(~(1 << 3), agent.areaMask);
            Assert.IsFalse(agent.autoRepath);

            // What the object was left with is the match's again as it's looked at
            var stale = new SerializedObject(agent);
            stale.FindProperty("m_Speed").floatValue = 1;
            stale.FindProperty("m_WalkableMask").intValue = 1;
            stale.ApplyModifiedPropertiesWithoutUndo();
            PurrInspected.Fill(agent.gameObject);
            stale.Update();
            Assert.AreEqual(9, stale.FindProperty("m_Speed").floatValue);
            Assert.AreEqual(~(1 << 3), stale.FindProperty("m_WalkableMask").intValue);

            // Its agent type is read as the object is made: said, and the box is as it was
            LogAssert.Expect(LogType.Warning, new Regex("Agent Type ID of Walker's PurrNavMeshAgent wasn't changed in the match: .*Set it outside Play"));
            Change(agent, s => s.FindProperty("m_AgentTypeID").intValue = NavMesh.GetSettingsByIndex(1).agentTypeID);
            Assert.AreEqual(0, new SerializedObject(agent).FindProperty("m_AgentTypeID").intValue);

            // Off, it stands; the match goes on with it as it was changed
            Change(agent, s => s.FindProperty("m_Enabled").boolValue = false);
            Assert.IsTrue(runner.Resume());
            // (By the match's ticks: an editor with no window draws many frames in one, and shows what's between two)
            var walker = agent.GetComponent<Walker>();
            var ticks = walker.trail.Count;
            started = EditorApplication.timeSinceStartup;
            while (walker.trail.Count < ticks + 10)
            {
                Assert.Less(EditorApplication.timeSinceStartup - started, 60, "the match goes on");
                yield return null;
            }
            Assert.IsFalse(agent.enabled);
            Assert.AreEqual(0, agent.velocity.magnitude);
        }
        yield return new ExitPlayMode();
    }
}
