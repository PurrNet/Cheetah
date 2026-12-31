// The Workshop scene, played in Unity (Assets/Game/TurretBlueprint.cs, Turret.cs, Builder.cs and Ledger.cs; the two
// blueprints, the two prefabs and the scene are Unity's own bytes, made by Assets/Editor/WorkshopSetup.cs). A game's
// numbers kept in ScriptableObjects, as a Unity developer keeps them, are the build's data:
//  - a turret is bought with what its blueprint says it costs (`turretToBuild.cost`) and made from the blueprint's
//    prefab (`turretToBuild.prefab`), and the builder goes on to the blueprint's upgrade;
//  - plain C# reading a field of the match that names a blueprint is handed the asset itself, whose own fields it
//    reads; a command called with an asset carries its row; a [Local] field written with one hands the match its
//    row; a shown line is handed the asset; an asset the build has no row of is none, and said;
//  - an asset changed in the Inspector while the game plays: the match plays on with the values it was built with,
//    which the Console says once.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class WorkshopTests
    {
        const string Scene = "Assets/Scenes/Workshop.unity";

        PurrRunner runner;
        Builder builder;
        Ledger ledger;
        TurretBlueprint basic, missile;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            basic = AssetDatabase.LoadAssetAtPath<TurretBlueprint>("Assets/Data/Basic.asset");
            missile = AssetDatabase.LoadAssetAtPath<TurretBlueprint>("Assets/Data/Missile.asset");
            Assert.IsNotNull(basic, "the project has the Basic blueprint");
            Assert.IsNotNull(missile, "the project has the Missile blueprint");
            Ledger.Heard.Clear();
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            builder = Object.FindAnyObjectByType<Builder>();
            Assert.IsNotNull(builder, "the Workshop scene has a Builder");
            ledger = Object.FindAnyObjectByType<Ledger>();
            Assert.IsNotNull(ledger, "the Workshop scene has a Ledger");
            // Before the match: what Unity itself read of the scene's file
            Assert.AreSame(basic, builder.turretToBuild, "the scene's builder names the Basic asset in Unity");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(builder.gameObject) && ledger.next != null, 30, "the match to show the builder and the ledger to read it");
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

        static Turret[] Made()
        {
            return SceneObjects.All<Turret>().Where(turret => Shown(turret.gameObject)).ToArray();
        }

        [UnityTest]
        public IEnumerator ATurretIsBoughtWithItsBlueprintsCostAndMadeFromItsPrefab()
        {
            Assert.AreEqual(0, builder.built);
            Assert.AreEqual(400, builder.money);
            // Two orders: Basic (100), then its upgrade, Missile (150), whose upgrade is none
            builder.Order(2);
            yield return Until(() => builder.built == 2 && Made().Length == 2 && builder.turretToBuild == null, 30, "the builder to buy and make two turrets");
            Assert.AreEqual(150, builder.money, "400, less Basic's cost and Missile's, each read from its asset by the match");
            var made = Made();
            var gun = made.Single(turret => turret.blueprint == basic);
            var cannon = made.Single(turret => turret.blueprint == missile);
            Assert.That(gun.gameObject.name, Does.StartWith("Gun"), "Basic's turret is made from Basic's prefab");
            Assert.That(cannon.gameObject.name, Does.StartWith("Cannon"), "Missile's from Missile's");
            Assert.That(Vector3.Distance(new Vector3(0, 0, 5), gun.transform.position), Is.LessThan(0.001f), "where Instantiate said");
            // The Gun's prefab saved it at level 0, so it rose; the Cannon's at 2, so it stayed
            yield return Until(() => gun.level == 1, 30, "the gun to rise");
            Assert.AreEqual(2, cannon.level);
            // What it rose by is heard by plain C#, as the asset
            yield return Until(() => Ledger.Heard.Count == 1, 30, "the ledger to hear the gun rise");
            Assert.AreSame(basic, Ledger.Heard[0], "a shown line is handed the asset");
            // None is next: plain C# reads none
            yield return Until(() => ledger.next == null, 30, "the ledger to read that nothing is next");
            Assert.AreEqual(-1, ledger.nextCost);
            // An order with nothing to build makes nothing
            builder.Order(1);
            yield return Until(() => builder.orders == 0, 30, "the order to be taken");
            Assert.AreEqual(2, builder.built);
            Assert.AreEqual(2, Made().Length);
        }

        [UnityTest]
        public IEnumerator PlainCSharpIsHandedTheAssetsTheBuildBakedItsRowsFrom()
        {
            // The match's row of Basic is Unity's Basic asset to plain C#, whose own fields are read as they are
            Assert.AreSame(basic, ledger.next, "a field of the match that names a blueprint is the asset");
            Assert.AreEqual("Basic", ledger.nextName);
            Assert.AreEqual(100, ledger.nextCost);
            yield return Until(() => builder.priced == 160, 30, "the match to read Basic's Total, 100 and its upgrades 20 and 40");

            // A command called with an asset carries its row
            builder.Pick(missile);
            yield return Until(() => ledger.next == missile, 30, "the pick of Missile to reach the match and come back");
            Assert.AreEqual(150, ledger.nextCost);
            yield return Until(() => builder.priced == 245, 30, "the match to run Missile's own Total, 150 and its upgrade 60, and its warhead 35");
            yield return Until(() => builder.rocket == missile, 30, "a field of the class Missile is of to hold it");
            Assert.AreEqual(35, builder.warhead);
            builder.Pick(basic);
            yield return Until(() => ledger.next == basic, 30, "the pick of Basic");
            yield return Until(() => builder.rocket == null && builder.warhead == 0, 30, "Basic to be no rocket");

            // A [Local] field written with an asset hands the match its row, which the builder's view reads
            ledger.pointing = missile;
            yield return Until(() => builder.hoveredCost == 150, 30, "the hovered blueprint to reach the match's view");
            ledger.pointing = null;
            yield return Until(() => builder.hoveredCost == 0, 30, "none hovered");

            // An asset the build has no row of: none in its place, said once
            var made = ScriptableObject.CreateInstance<TurretBlueprint>();
            made.name = "Made";
            LogAssert.Expect(LogType.Error, new Regex(@"^Purr: Made isn't a TurretBlueprint asset the game was built with.*Use a TurretBlueprint asset from the project's Assets folder"));
            builder.Pick(made);
            builder.Pick(made);
            int ticks = builder.ticks;
            yield return Until(() => builder.ticks >= ticks + 5, 30, "five ticks");
            Assert.AreSame(basic, ledger.next, "a pick of none is no blueprint of the shop's: nothing changes");
            Object.Destroy(made);
        }

        [UnityTest]
        public IEnumerator AnAssetChangedWhileTheGamePlaysIsSaidOnce()
        {
            yield return Until(() => builder.priced == 160, 30, "the match to read Basic's Total");
            var serialized = new SerializedObject(basic);
            LogAssert.Expect(LogType.Warning, new Regex(@"^purr: Basic \(TurretBlueprint\) changed, but the match keeps the values the game was built with"));
            serialized.FindProperty("cost").intValue = 130;
            serialized.ApplyModifiedProperties();
            // Again: said once an asset for each Play
            serialized.FindProperty("cost").intValue = 120;
            serialized.ApplyModifiedProperties();
            int ticks = builder.ticks;
            yield return Until(() => builder.ticks >= ticks + 5 && ledger.nextCost == 120, 30, "five ticks");
            Assert.AreEqual(160, builder.priced, "the match plays on with Basic as it was built");
            Assert.AreEqual(120, ledger.nextCost, "plain C# reads the asset as Unity has it");
            serialized.FindProperty("cost").intValue = 100;
            serialized.ApplyModifiedProperties();
            LogAssert.NoUnexpectedReceived();
        }
    }
}
#endif
