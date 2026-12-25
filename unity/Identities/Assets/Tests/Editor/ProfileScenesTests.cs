// A Build Profile with a Scene List of its own: purr builds the match from the project's list,
// so the runner takes the match's first scene from there too, and a profile's that is another list is said.
//
// An EditMode test: a Build Profile is the editor's.

using System.Reflection;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Build.Profile;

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

        [TearDown]
        public void PutBack()
        {
            BuildProfile.SetActiveBuildProfile(before);
            EditorBuildSettings.globalScenes = listed;
            AssetDatabase.DeleteAsset(Asset);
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
