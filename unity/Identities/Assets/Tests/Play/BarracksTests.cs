// The Barracks scene, played in Unity: classes under classes and an interface (Assets/Game/Soldier.cs, Medic.cs,
// Barrel.cs, Sergeant.cs, IHittable.cs, Roster.cs; the Medic prefab and the scene are Unity's own bytes, made by
// Assets/Editor/BarracksSetup.cs). Held here:
//  - a Medic's object is one script and its entity has a Soldier and a Medic: the Soldier's health set on the prefab's
//    script, and over it on a scene's instance, is the Soldier component's, and plain C# reading medic.health reads it;
//  - the Medic's override runs for its entity, with the Soldier's code inside it (base.Drill()), and a plain
//    Soldier's Drill runs for the rookie alone;
//  - a reference typed by the class above names the Medic's object, and one typed by the interface the Barrel's or the
//    Medic's, whichever the Inspector set, alone and in a list: the call through it runs the class of the entity;
//  - GetComponent of the class above gives the Medic, of the interface the class that implements it, from the game's
//    own plain C# (Roster) and from this assembly's alike;
//  - [Local] fields of the class above and of the class's own go both ways, each by its own number.
// The scene is not in Build Settings, so it is opened by its path, which an editor does and a player doesn't.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class BarracksTests
    {
        const string Scene = "Assets/Scenes/Barracks.unity";

        PurrRunner runner;
        Medic medic, reserve;
        Soldier rookie;
        Barrel barrel;
        Sergeant sergeant;
        Roster roster;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            medic = GameObject.Find("Medic").GetComponent<Medic>();
            reserve = GameObject.Find("Reserve").GetComponent<Medic>();
            rookie = GameObject.Find("Rookie").GetComponent<Soldier>();
            barrel = Object.FindAnyObjectByType<Barrel>();
            sergeant = Object.FindAnyObjectByType<Sergeant>();
            roster = Object.FindAnyObjectByType<Roster>();
            Assert.IsNotNull(barrel, "the Barracks scene has a Barrel");
            // Before the match: what Unity itself read of the scene's file into the fields. A field typed by an
            // interface it doesn't save: the object is in the field the post-processor gave the class, which nothing
            // but the bake reads, and the interface's own field is empty until the match fills it.
            Assert.AreEqual(30, medic.health, "the scene's Medic has its own health over the prefab's, as Unity has it");
            Assert.AreEqual(35, reserve.health, "...and the other one the prefab's");
            Assert.AreSame(medic, sergeant.squad, "a Medic in a field typed by the class above, as Unity has it");
            Assert.IsNull(sergeant.mark, "Unity doesn't save a field typed by an interface");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(medic.gameObject) && Shown(reserve.gameObject) && Shown(rookie.gameObject) && Shown(barrel.gameObject) && Shown(sergeant.gameObject),
                30, "the match to show the barracks");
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
        public IEnumerator TheClassAbovesFieldsAreTheSubclassObjects()
        {
            // Past the first volley, the twentieth shot
            yield return Until(() => sergeant.volleys >= 1 && medic.hits >= 2, 30, "two shots at the Medic and a volley");
            // The Medic's health is the Soldier component's: 30 baked from the scene over the prefab's 35, a point
            // healed a tick by the Medic's Drill, and four taken by each hit (its own Hit, the Soldier's inside it)
            Assert.AreEqual(4 * medic.hits, medic.lost, "each hit of five took four of the Medic, through its own Hit");
            Assert.AreEqual(30 + medic.healed - medic.lost, medic.health, $"the Medic's health (healed {medic.healed}, lost {medic.lost})");
            Assert.AreEqual(35 + reserve.healed, reserve.health, "the prefab's other Medic, never hit, from the prefab's 35");
            Assert.Greater(medic.healed, 0, "the Medic's override of Drill ran");
            Assert.AreEqual(medic.drills, reserve.drills, "...with the Soldier's inside it, on both");
            Assert.Greater(medic.drills, 0, "...which counts its drills");
            Assert.Greater(rookie.drills, 0, "the plain Soldier's Drill ran for the rookie");
            Assert.AreEqual(sergeant.treated, medic.hits, "every hit of the patient through the interface hit the Medic");
            // The rookie and the barrel, hit through the list and the mark
            Assert.AreEqual(sergeant.volleys, rookie.hits, "each volley hit the rookie, through the list");
            Assert.AreEqual(2 * rookie.hits, rookie.lost, "...by two, the Soldier's own Hit");
            Assert.AreEqual(45 - rookie.lost, rookie.health, "...from the 45 the scene set");
            Assert.AreEqual(sergeant.marked + sergeant.volleys, barrel.dents, "the barrel was hit through the mark and the list");
            Assert.AreEqual(20 - sergeant.marked - 2 * sergeant.volleys, barrel.hp, "...by one and by two");
            Assert.AreEqual(0, reserve.hits, "nothing named the reserve, and `nobody` named nothing");
            // The game's own plain C# read the same this frame
            Assert.AreEqual(medic.health, roster.health, "the game's plain C# read the Medic's health");
            Assert.AreEqual(medic.healed, roster.healed, "...and its own field");
        }

        // A method of another object that moves that object's own transform:
        // the Barrel's Hit, through the interface, knocks
        // it up by what hit it, from where the scene put it; the rookie's Step, through a reference, moves it forward
        [UnityTest]
        public IEnumerator AMethodCalledByAnotherObjectMovesThatObjectsTransform()
        {
            // A frame shows a float blended between the last tick and this one, and an int as this tick's:
            // the hits and the steps come each fifth shot, so in the four ticks
            // after one the two ticks agree, and what is shown is where they put it
            yield return Until(() => sergeant.marked >= 2 && sergeant.volleys >= 1 && sergeant.shots % 5 != 0, 30, "two shots at the mark and a volley, and a tick after");
            Assert.AreEqual(new Vector3(2, 20 - barrel.hp, 0), barrel.transform.localPosition, $"the Barrel's own transform, up by each hit (hp {barrel.hp}, dents {barrel.dents})");
            Assert.AreEqual(new Vector3(0, 0, 0.5f * (sergeant.shots / 5)), rookie.transform.localPosition, $"the rookie's own, half a unit each fifth shot ({sergeant.shots} shots)");
            Assert.AreEqual(new Vector3(-2, 0, 0), medic.transform.localPosition, "the Medic, whom nothing moves, where the scene put it");
        }

        [UnityTest]
        public IEnumerator ReferencesByTheClassAboveAndByTheInterfaceAreTheObjects()
        {
            yield return Until(() => sergeant.shots >= 2, 30, "two shots");
            Assert.AreSame(medic, sergeant.squad, "a reference typed by the class above is the Medic's object");
            Assert.AreSame(rookie, sergeant.rookie, "...and a Soldier's");
            Assert.AreSame(barrel, sergeant.mark, "a reference typed by the interface, set in the Inspector, is the Barrel");
            Assert.AreSame(medic, sergeant.patient, "...and the Medic");
            Assert.IsNull(sergeant.nobody, "...and nothing for one that names nothing");
            Assert.AreEqual(2, sergeant.targets.Count, "a list of the interface, set in the Inspector");
            Assert.AreSame(barrel, sergeant.targets[0], "...the Barrel");
            Assert.AreSame(rookie, sergeant.targets[1], "...and the rookie");
            Assert.AreSame(roster.squad, medic, "the game's plain C# read the reference");
            Assert.Greater(sergeant.squadHealth, 0, "the simulation read the Medic's health through the Soldier reference");
        }

        [UnityTest]
        public IEnumerator GetComponentOfTheClassAboveAndOfTheInterface()
        {
            yield return Until(() => roster.medicAsSoldier != null, 30, "the game's plain C# to ask");
            // The game's own plain C#
            Assert.AreSame(medic, roster.medicAsSoldier, "GetComponent<Soldier>() of the Medic's object gives the Medic");
            Assert.AreSame(medic, roster.medicAsMedic, "...and GetComponent<Medic>()");
            Assert.AreSame(barrel, roster.barrelAsHittable, "GetComponent<IHittable>() gives the class that implements it");
            Assert.IsTrue(roster.gotHittable, "...and TryGetComponent finds it");
            Assert.IsTrue(roster.medicHittable, "HasComponent<IHittable>() of the Medic");
            Assert.IsFalse(roster.barrelSoldier, "...and HasComponent<Soldier>() of the Barrel, which is none");
            // ...and this assembly's
            Assert.AreSame(medic, medic.GetComponent<Soldier>(), "GetComponent<Soldier>() from another assembly");
            Assert.AreSame(medic, medic.gameObject.GetComponent<IHittable>(), "...and GetComponent<IHittable>()");
            Assert.IsTrue(barrel.TryGetComponent(out IHittable found) && ReferenceEquals(found, barrel), "...and TryGetComponent");
            Assert.IsNull(rookie.GetComponent<Medic>(), "a plain Soldier's object has no Medic");
            Assert.IsNull(barrel.GetComponent<Soldier>(), "...and the Barrel's no Soldier");
            Assert.IsTrue(medic.HasComponent<Soldier>() && medic.HasComponent<Medic>() && !rookie.HasComponent<Medic>(), "HasComponent of each class");
            Assert.IsTrue(barrel.HasComponent<IHittable>() && !sergeant.HasComponent<IHittable>(), "...and of the interface");
        }

        [UnityTest]
        public IEnumerator PlainCSharpReadsThroughTheInterface()
        {
            yield return Until(() => sergeant.marked >= 1 && roster.markLeft >= 0, 30, "a shot at the mark");
            Assert.AreEqual(barrel.hp, roster.markLeft, "Left of the mark is the Barrel's hp, read through the interface");
            Assert.AreEqual(medic.health, roster.patientLeft, "...and of the patient the Medic's health, the Soldier's property");
            Assert.AreEqual(barrel.hp, sergeant.mark.Left, "...from this assembly too");
        }

        [UnityTest]
        public IEnumerator LocalFieldsOfBothClassesGoBothWays()
        {
            medic.salutes = 7;    // The Soldier's [Local] field, on a Medic
            medic.bandages = 9;   // The Medic's own
            rookie.salutes = 3;
            yield return Until(() => medic.returned == 8 && medic.counted == 18 && rookie.returned == 4, 10,
                $"the views to answer (the Medic's returned {medic.returned}, counted {medic.counted}; the rookie's returned {rookie.returned})");
            Assert.AreEqual(0, reserve.counted, "...and nothing written for the other Medic");
        }
    }
}
#endif
