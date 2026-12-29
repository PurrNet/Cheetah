// A Build Profile with a Scene List of its own: purr builds the match from the project's list,
// so the runner takes the match's first scene from there too, and a profile's that is another list is said.
//
// An EditMode test: a Build Profile is the editor's. Unity 2022.3 has none.

#if UNITY_6000_0_OR_NEWER
using System.Collections;
using System.Reflection;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Build.Profile;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class ProfileScenesTests
    {
        const string Asset = "Assets/ProfileScenesTests.asset";
        const string Arena = "Assets/Scenes/Arena.unity", Bells = "Assets/Scenes/Bells.unity";

        BuildProfile before;
        EditorBuildSettingsScene[] listed;

        [SetUp]
        public void Keep()
        {
            before = BuildProfile.GetActiveBuildProfile();
            listed = EditorBuildSettings.globalScenes;
        }

        // Unity compiles the scripts again once another profile is active, some editor frames later: loaded here, as
        // the next test would lose its variables in the middle
        [UnityTearDown]
        public IEnumerator PutBack()
        {
            BuildProfile.SetActiveBuildProfile(before);
            EditorBuildSettings.globalScenes = listed;
            AssetDatabase.DeleteAsset(Asset);
            var since = EditorApplication.timeSinceStartup;
            while (!HintTests.Compiling && EditorApplication.timeSinceStartup - since < 2) yield return null;
            if (HintTests.Compiling) yield return new WaitForDomainReload();
        }

        // Unity makes a profile only from its window: its own maker, by name
        static BuildProfile Profile(params string[] scenes)
        {
            var make = typeof(BuildProfile).GetMethod("CreateInstance", BindingFlags.Static | BindingFlags.NonPublic, null,
                new[] { typeof(BuildTarget), typeof(StandaloneBuildSubtarget) }, null);
            Assert.IsNotNull(make, "Unity's BuildProfile.CreateInstance(BuildTarget, StandaloneBuildSubtarget) has another form");
            var profile = (BuildProfile)make.Invoke(null, new object[] { EditorUserBuildSettings.activeBuildTarget, StandaloneBuildSubtarget.Player });
            profile.overrideGlobalScenes = true;
            profile.scenes = System.Array.ConvertAll(scenes, path => new EditorBuildSettingsScene(path, true));
            AssetDatabase.CreateAsset(profile, Asset);
            BuildProfile.SetActiveBuildProfile(profile);
            Assert.AreEqual(scenes.Length, EditorBuildSettings.scenes.Length, "the profile's own list is the editor's now");
            return profile;
        }

        static void Project(params string[] scenes) =>
            EditorBuildSettings.globalScenes = System.Array.ConvertAll(scenes, path => new EditorBuildSettingsScene(path, true));

        [Test]
        public void AProfileWithAnotherListIsSaidAndTheMatchStartsInTheOpenScene()
        {
            Project(Bells);
            Profile(Arena);
            Assert.AreEqual(Bells, PurrRunner.StartScenePath(), "the scene purr's build starts the match in: with the Arena open, the runner sends it");
            var said = PurrPlayerBuild.ProfileScenes(new[] { Arena, Bells });
            Assert.IsNotNull(said, "a list the match doesn't have is said");
            StringAssert.Contains("Purr: the active Build Profile (ProfileScenesTests) has a Scene List of its own", said);
            StringAssert.Contains(Arena, said);
            StringAssert.Contains(Bells, said);
        }

        [Test]
        public void AnEmptyProjectListIsSaid()
        {
            Project();
            Profile(Arena);
            Assert.IsNotNull(PurrPlayerBuild.ProfileScenes(new[] { Arena }));
            Assert.IsNull(PurrPlayerBuild.ProfileScenes(new string[0]), "with nothing simulated in either, it's nothing of Cheetah's");
        }

        [Test]
        public void AProfileWithTheStartOfTheProjectsListIsFine()
        {
            Project(Arena, Bells);
            Assert.IsNull(PurrPlayerBuild.ProfileScenes(new[] { Arena, Bells }), "no profile's own list");
            Profile(Arena);
            Assert.IsNull(PurrPlayerBuild.ProfileScenes(new[] { Arena, Bells }), "a demo of the first level is the same match");
        }
    }
}
#endif
