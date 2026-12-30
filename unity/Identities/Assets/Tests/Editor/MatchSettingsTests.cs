// Project Settings > PurrNet Cheetah > Match (PurrMatchSettings) in a game whose settings are in code, as this one's are
// (Game.cs): the attribute's are what the page shows and the game has, and the page's own are in the file purr reads
// (compiler/cli/unity_match.inc, whose tests hold what it makes of each). A game with no attribute is unity/Navigation's.

using System.Collections;
using System.IO;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class MatchSettingsTests
    {
        const string Kept = "ProjectSettings/PurrCheetahMatch.asset", Game = "Assets/Game/Game.cs";

        [TearDown]
        public void PutBack()
        {
            PurrMatchSettings.Own = PurrMatchValues.Default;
            File.Delete(Kept);
        }

        [Test]
        public void TheAttributeIsAllOfTheGamesSettings()
        {
            var own = PurrMatchValues.Default;
            own.maxPlayers = 8;
            own.timeout = 30;
            own.lateJoiners = PurrMatchLateJoiners.AlwaysChecked;
            PurrMatchSettings.Own = own;
            Assert.IsTrue(PurrMatchSettings.InCode);
            Assert.AreEqual(1, PurrMatchSettings.Values.maxPlayers, "the attribute's");
            Assert.AreEqual(5, PurrMatchSettings.Values.timeout, "what the attribute leaves out is the default");
            Assert.IsTrue(PurrMatchSettings.Values.propagateOwnership);
            CollectionAssert.AreEqual(new[] { "Max players (8)", "Timeout (30)", "Late joiners (Always Checked)" }, PurrMatchSettings.Own.Set(), "what the page has that does nothing");
        }

        [Test]
        public void ThePageLinksToTheAttribute()
        {
            var lines = File.ReadAllLines(Game);
            var line = System.Array.FindIndex(lines, text => text.StartsWith("[assembly: Settings(")) + 1;
            Assert.AreEqual($"{Game}:{line}", PurrMatchSettings.Place.ToString());
        }

        // One that the page has and the attribute doesn't would check nobody: what builds or hosts stops for it
        [Test]
        public void AnAuthenticatorTheAttributeLeavesOutStopsABuild()
        {
            Assert.IsNull(PurrMatchSettings.Authenticator(out var wrong));
            Assert.IsNull(wrong, "none is named");
            var own = PurrMatchValues.Default;
            own.authenticator = "Game.SteamAuth";
            PurrMatchSettings.Own = own;
            Assert.IsNull(PurrMatchSettings.Authenticator(out wrong));
            StringAssert.StartsWith("Project Settings > PurrNet Cheetah > Match has the authenticator Game.SteamAuth, but [assembly: Settings] in Assets/Game/Game.cs:", wrong);
            StringAssert.Contains("Add authenticator = typeof(SteamAuth) there", wrong);
            Assert.AreEqual("", PurrMatchSettings.PlayersAuthenticator);
        }

        // Each as purr's reader takes it, a line each by the setting's name; kept within what a match can have
        [Test]
        public void ThePageIsSavedAsPurrReadsIt()
        {
            PurrMatchSettings.Own = new PurrMatchValues
            {
                maxPlayers = 0, timeout = 10, lateJoiners = PurrMatchLateJoiners.NeverChecked, lateJoinLimit = 5000, hostMigration = true, maxRewind = 0.25f,
                prediction = PurrMatchPrediction.Owned, predictionRange = 40.5f, authenticator = "Game.SteamAuth",
            };
            var text = File.ReadAllText(Kept).Replace("\r\n", "\n");
            foreach (var line in new[] { "maxPlayers: 1", "timeout: 10", "lateJoiners: 2", "lateJoinLimit: 3600", "hostMigration: 1", "propagateOwnership: 0", "maxRewind: 0.25", "prediction: 2", "predictionRange: 40.5", "earlyInputs: 0", "authenticator: Game.SteamAuth" })
                StringAssert.Contains($"\n  {line}\n", text);
        }

        // A pull or another branch changes the file under the editor: the page has what the file has
        [UnityTest]
        public IEnumerator AFileSomethingElseWroteIsReadAgain()
        {
            var own = PurrMatchValues.Default;
            own.maxPlayers = 8;
            PurrMatchSettings.Own = own;
            Assert.AreEqual(8, PurrMatchSettings.Own.maxPlayers);
            File.WriteAllText(Kept, File.ReadAllText(Kept).Replace("maxPlayers: 8", "maxPlayers: 32"));
            File.SetLastWriteTimeUtc(Kept, System.DateTime.UtcNow.AddSeconds(5));
            yield return Seconds(1.1);
            Assert.AreEqual(32, PurrMatchSettings.Own.maxPlayers);
            File.Delete(Kept);
            yield return Seconds(1.1);
            Assert.AreEqual(16, PurrMatchSettings.Own.maxPlayers);
        }

        static IEnumerator Seconds(double seconds)
        {
            for (var until = EditorApplication.timeSinceStartup + seconds; EditorApplication.timeSinceStartup < until;) yield return null;
        }
    }
}
