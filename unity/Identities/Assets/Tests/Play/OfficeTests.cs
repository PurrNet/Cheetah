// Managers that are children where they are made (the Core prefab's, under a root that is no entity, and a Foyer's Doorman,
// under one that is) and that their own code takes out from under their parent and keeps across scene loads:
// `transform.SetParent(null)`, then `DontDestroyOnLoad(gameObject)`, in simulated code and in an `Awake` of Unity's, which
// runs before a match first looks at the scene. Each is shown once, by the GameObject Unity has of it where there is one,
// at the top and in its place: as the match starts, once the scene has gone, for one who joins after, and for one who
// joins from the same scene. KeptTests.cs asks the same of objects at the top of their scene.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

namespace Identities.Tests
{
    public class OfficeTests
    {
        static readonly Vector3 StewardAt = new Vector3(1, 0, 10), JanitorAt = new Vector3(2, 0, 10), BucketAt = new Vector3(2, 1, 10);
        static readonly Vector3 PorterAt = new Vector3(3, 0, 0), DoormanAt = new Vector3(4, 1, 0), HiredAt = new Vector3(8, 1, 0);

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator PlayTheOffice()
        {
            yield return OpenTheOffice();
            Play();
            yield return Until(() => Shown<Steward>().Count > 0 && Keeper("Loft") != null, "the Office's match");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            // Unity's own, which no match has
            foreach (var one in Everywhere<Radio>()) Object.Destroy(one.gameObject);
            foreach (var one in Everywhere<Janitor>()) Object.Destroy(one.gameObject);
            foreach (var one in Everywhere<Porter>()) Object.Destroy(one.gameObject);
            yield return null;
        }

        static IEnumerator OpenTheOffice()
        {
            yield return Open("Office", LoadSceneMode.Single);
            yield return Open("Loft", LoadSceneMode.Additive);
        }

        static IEnumerator Open(string scene, LoadSceneMode mode)
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode($"Assets/Scenes/{scene}.unity", new LoadSceneParameters(mode));
        }

        void Play()
        {
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner != null && runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        static IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > 10) Assert.Fail($"Waited 10 seconds for {what}");
                yield return null;
            }
        }

        // Every one there is but the copies the runner keeps asleep to make others from
        static List<T> Everywhere<T>() where T : Component
        {
            var all = new List<T>();
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
            foreach (var one in Object.FindObjectsByType<T>(FindObjectsInactive.Include))
#else
            foreach (var one in Object.FindObjectsByType<T>(FindObjectsInactive.Include, FindObjectsSortMode.None))
#endif
            {
                if (one.transform.root.GetComponentInChildren<PurrRunner>(true) == null) all.Add(one);
            }
            return all;
        }

        static List<T> Shown<T>() where T : Component =>
            Everywhere<T>().FindAll(one => one.TryGetComponent<PurrEntity>(out var view) && view.showing);

        // The one there is of a class, which shows the match's
        static T Only<T>() where T : Component
        {
            var all = Everywhere<T>();
            Assert.AreEqual(1, all.Count, $"one {typeof(T).Name} is in Unity");
            Assert.AreEqual(1, Shown<T>().Count, $"it shows the match's {typeof(T).Name}");
            return all[0];
        }

        static AtticKeeper Keeper(string scene) => Shown<AtticKeeper>().Find(one => one.gameObject.scene.name == scene);
        static bool IsOpen(string scene) => SceneManager.GetSceneByName(scene).isLoaded;

        static void IsAtTheTop(Component one, Vector3 at)
        {
            Assert.IsNull(one.transform.parent, $"{one.name} is under nothing");
            Assert.IsTrue(one.gameObject.activeInHierarchy, $"{one.name} is on");
            Assert.Less(Vector3.Distance(at, one.transform.position), 1e-4f, $"{one.name} is at {one.transform.position}, and the match has it at {at}");
        }

        static Doorman DoormanBy(Vector3 at) => Shown<Doorman>().Find(one => Vector3.Distance(at, one.transform.position) < 1e-4f);

        // The managers, each once, at the top and going on, with one Doorman or two
        IEnumerator AreThere(bool hired = false)
        {
            var steward = Only<Steward>();
            var janitor = Only<Janitor>();
            var porter = Only<Porter>();
            IsAtTheTop(steward, StewardAt);
            IsAtTheTop(janitor, JanitorAt);
            IsAtTheTop(porter, PorterAt);
            Assert.AreSame(janitor, Janitor.Instance, "plain C#'s static is the one shown");
            var bucket = Only<Drawer>();
            Assert.AreSame(janitor.transform, bucket.transform.parent, "what is under it came along");
            Assert.AreSame(bucket, janitor.bucket);
            Assert.Less(Vector3.Distance(BucketAt, bucket.transform.position), 1e-4f, $"the bucket is at {bucket.transform.position}");
            Assert.AreEqual(hired ? 2 : 1, Shown<Doorman>().Count, "the Doormen");
            var doorman = DoormanBy(DoormanAt);
            Assert.IsNotNull(doorman, "the Doorman of the Foyer in the scene is where the match has it");
            IsAtTheTop(doorman, DoormanAt);
            if (hired)
            {
                Assert.IsNotNull(DoormanBy(HiredAt), "the Doorman of the Foyer the match made is where the match has it");
                IsAtTheTop(DoormanBy(HiredAt), HiredAt);
            }
            int a = steward.ticks, b = janitor.ticks, c = porter.ticks, d = bucket.ticks, e = doorman.ticks;
            yield return Until(() => steward.ticks > a + 5 && janitor.ticks > b + 5 && porter.ticks > c + 5 && bucket.ticks > d + 5 && doorman.ticks > e + 5, "them to go on");
        }

        IEnumerator Ticks()
        {
            var keeper = Keeper("Loft");
            var from = keeper.ticks;
            yield return Until(() => keeper.ticks > from + 30, "thirty ticks");
        }

        IEnumerator CloseTheOffice()
        {
            yield return Ticks();
            Keeper("Loft").Close("Office");
            yield return Until(() => !IsOpen("Office"), "the Office to go");
            yield return Ticks();
        }

        // Another machine takes the match in, with the Loft open and, where it `has` it, an Office of its own
        IEnumerator Join(bool has)
        {
            var bytes = runner.SaveCheckpoint(out var why);
            Assert.IsNotNull(bytes, why);
            Object.Destroy(runner.gameObject);
            yield return null;
            if (has) yield return OpenTheOffice();
            else yield return Open("Loft", LoadSceneMode.Single);
            yield return null;
            Assert.AreEqual(has ? 1 : 0, Everywhere<Steward>().Count, "the Stewards of this machine before its match");
            Assert.AreEqual(has ? 1 : 0, Everywhere<Janitor>().Count, "its Janitors");
            Play();
            yield return Until(() => Keeper("Loft") != null, "the match of its own");
            var ticks = Keeper("Loft").ticks;
            Assert.IsTrue(runner.LoadCheckpoint(bytes, out why), why);
            yield return Until(() => Keeper("Loft") != null && Keeper("Loft").ticks > ticks + 60, "the match it joined");
            yield return Ticks();
        }

        [UnityTest]
        public IEnumerator TheyComeOutFromUnderTheirPrefabs()
        {
            var steward = Everywhere<Steward>()[0];
            var janitor = Janitor.Instance;
            Assert.IsNotNull(janitor, "Unity's Awake ran before the match looked");
            yield return Ticks();
            yield return AreThere();
            Assert.AreSame(steward, Only<Steward>(), "the scene's own GameObject shows it");
            Assert.AreSame(janitor, Only<Janitor>(), "the GameObject its Awake moved shows it");
        }

        [UnityTest]
        public IEnumerator TheyStayAsTheSceneGoesAndAreThereForOneWhoJoins()
        {
            yield return Ticks();
            Component steward = Only<Steward>(), janitor = Only<Janitor>(), porter = Only<Porter>(), doorman = Only<Doorman>();
            yield return CloseTheOffice();
            Assert.IsTrue(steward != null && janitor != null && porter != null && doorman != null, "they go on with the GameObjects they had");
            yield return AreThere();
            Assert.IsEmpty(Shown<Foyer>(), "the Foyer went with its scene");

            yield return Join(false);
            Assert.IsFalse(IsOpen("Office"), "the scene isn't loaded for what came from it");
            yield return AreThere();
            janitor = Only<Janitor>();
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            Assert.IsTrue(janitor == null || !janitor.gameObject.activeInHierarchy, "it goes with its match");
        }

        // The first scene of a game, as a rule: everyone has it open, with managers of their own
        [UnityTest]
        public IEnumerator OneWhoHasTheSceneTooJoins([Values(false, true)] bool gone)
        {
            if (gone) yield return CloseTheOffice();
            else yield return Ticks();
            yield return Join(true);
            yield return Until(() => IsOpen("Office") != gone, gone ? "the Office to go" : "the Office");
            yield return AreThere();
        }

        // A match left and another started from the same scene: what left it waits for the next one
        [UnityTest]
        public IEnumerator TheNextMatchHereShowsThemAgain()
        {
            yield return Ticks();
            yield return AreThere();
            var before = Keeper("Loft").ticks;
            Session.Leave();
            Session.Start();
            yield return Until(() => Keeper("Loft") != null && Keeper("Loft").ticks > 0 && Keeper("Loft").ticks < before, "the next match");
            yield return Ticks();
            yield return AreThere();
            yield return CloseTheOffice();
            yield return AreThere();
        }

        // Why it ended, kept in a [Local] static field by the class that hears it, and read with no match there
        [UnityTest]
        public IEnumerator WhyTheMatchEndedIsReadOnceItIsOver()
        {
            yield return Ticks();
            Assert.AreEqual("", Janitor.gone);
            Session.Leave();
            yield return Until(() => Janitor.gone != "", "the reason to reach plain C#");
            Assert.AreEqual("Left", Janitor.gone);
            Session.Start();
            yield return Until(() => Shown<Janitor>().Count > 0 && Only<Janitor>().ticks > 0, "the next match");
            Assert.AreEqual("Left", Janitor.gone, "until that one ends");
        }

        // Kept by plain C# from outside its class, which the match never hears of: it goes with its scene, and that is said
        [UnityTest]
        public IEnumerator OneThatOnlyPlainCodeKeptGoesWithItsSceneAndIsSaid()
        {
            yield return Until(() => Shown<Foyer>().Count == 1, "the Foyer");
            var foyer = Only<Foyer>();
            Object.DontDestroyOnLoad(foyer.gameObject);
            LogAssert.Expect(LogType.Warning, new Regex("^Purr: \"Foyer\" went with .*Office\\.unity, though plain C# kept it .*EarlySpawned"));
            yield return CloseTheOffice();
            Assert.IsTrue(foyer == null, "the match has none");
            yield return AreThere();
        }

        [UnityTest]
        public IEnumerator OneMadeInTheMatchLeavesItsPrefabToo()
        {
            yield return Until(() => Shown<Bursar>().Count == 1, "the Bursar");
            Shown<Bursar>()[0].Open(8);
            yield return Until(() => Shown<Doorman>().Count == 2, "the Doorman of the Foyer the match made");
            yield return Ticks();
            yield return AreThere(true);
            yield return CloseTheOffice();
            yield return AreThere(true);
            yield return Join(false);
            yield return AreThere(true);
        }
    }
}
#endif
