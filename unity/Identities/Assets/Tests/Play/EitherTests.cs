// The Either scene, played in Unity (Assets/Game/Either/Muzzle.cs; the scene is Unity's own bytes, made by
// Assets/Editor/EitherSetup.cs): one line, `var made = Instantiate(shot, transform.position, transform.rotation);
// Destroy(made, 1f);`, written both ways, and two objects of its class whose `shot` the Inspector set to different
// kinds. The Gun's is the Slug prefab, a simulated
// class: what the line makes is an entity of the match, shown where the simulation has it and gone a second on. The
// Barrel's is the Puff prefab, particles alone: what the line makes is Unity's copy of it, made once on this machine
// as the line runs, where the simulation has the Barrel, with no entity, and gone a second on by Unity's own Destroy.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor does
// and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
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
    public class EitherTests
    {
        const string Scene = "Assets/Scenes/Either.unity";

        PurrRunner runner;
        Either.Muzzle gun, barrel;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            foreach (var found in SceneObjects.All<Either.Muzzle>(inactive: true))
            {
                if (found.name == "Gun") gun = found;
                if (found.name == "Barrel") barrel = found;
            }
            Assert.IsNotNull(gun, "the Either scene has the Gun");
            Assert.IsNotNull(barrel, "...and the Barrel");
            Assert.IsNotNull(gun.shot, "the Gun's shot is set in the Inspector");
            Assert.IsNotNull(barrel.shot, "...and the Barrel's");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Showing(gun.gameObject) && Showing(barrel.gameObject) && gun.ticks > 0, 30, "the match to show the Muzzles and tick them");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Showing(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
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

        // The Slugs Unity shows, each an entity's object
        static List<Either.Slug> Slugs() => SceneObjects.All<Either.Slug>().ToList();

        // The copies Unity made of the Puff prefab: particles, named as Unity names a copy
        static List<ParticleSystem> Puffs() =>
            SceneObjects.All<ParticleSystem>().Where(p => p.name == "Puff(Clone)").ToList();

        // The Gun's line spawns: a Slug that is an entity of the match, where the simulation had the Gun as the line
        // ran, which the simulation moves on; and its entity goes a second on, the match's Destroy after a time. The
        // runner puts the object of an entity that went to sleep in its pool (MatchTests' Ball), where a later Slug
        // may wake it, so what is watched is the entity the object shows.
        [UnityTest]
        public IEnumerator TheGunsLineSpawnsAnEntity()
        {
            yield return Until(() => Slugs().Any(s => Showing(s.gameObject)), 10, "the Gun's first Slug to show");
            var slug = Slugs().First(s => Showing(s.gameObject));
            var shown = slug.entity;
            Assert.AreEqual(-2f, slug.transform.position.x, 1e-4f, "the Slug was made at the Gun");
            var first = slug.transform.position.z;
            yield return Until(() => !slug.entity.Equals(shown) || slug.transform.position.z > first, 5, "the simulation to move the Slug");
            Assert.IsTrue(slug.entity.Equals(shown) && slug.transform.position.z > first, "the Slug moves as the match moves it");
            Assert.IsTrue(Puffs().All(p => Mathf.Abs(p.transform.position.x - 2f) < 1e-4f), "no Puff was made at the Gun");
            var waited = Time.realtimeSinceStartup;
            yield return Until(() => !slug.entity.Equals(shown), 5, "the Slug's entity to go a second on");
            Assert.Greater(Time.realtimeSinceStartup - waited, 0.3f, "it went after its time, not as it was made");
        }

        // The Barrel's line is shown: Unity's copy of the Puff, made where the simulation had the Barrel, which is no
        // entity of the match; no Slug is made at the Barrel; and Unity's own Destroy ends it a second on
        [UnityTest]
        public IEnumerator TheBarrelsLineIsShownAndMakesNoEntity()
        {
            yield return Until(() => Puffs().Count > 0, 10, "the Barrel's first Puff");
            var puff = Puffs()[0];
            Assert.IsFalse(puff.TryGetComponent<PurrEntity>(out _), "a Puff is no entity of the match");
            Assert.AreEqual(2f, puff.transform.position.x, 1e-4f, "the Puff was made at the Barrel");
            Assert.IsTrue(Slugs().All(s => Mathf.Abs(s.transform.position.x + 2f) < 1e-4f), "no Slug was made at the Barrel");
            Assert.LessOrEqual(Puffs().Count, barrel.fired, "each of the Barrel's shots made one Puff at most");
            yield return Until(() => puff == null, 5, "Unity to destroy the Puff a second on");
            Assert.AreEqual(gun.fired, barrel.fired, "the two fire together, whatever their shot holds");
        }
    }
}
#endif
