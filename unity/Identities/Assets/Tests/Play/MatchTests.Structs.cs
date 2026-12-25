// Structs of the game's own C# through the runner (Assets/Game/Tally.cs), proven in a match: a singleton of the
// match's with [Local] fields, read whole and its local fields written, and a local singleton, this machine's as a
// whole, set and got. The runner knows a local field, and a struct that is local as a whole, by
// PurrNet.Cheetah's [Local] on it (PurrLayout). Where it doesn't know one, a local field reads as zero with a
// warning that it "isn't a field of Purr's Tally", Set says the struct "has no local fields", and a local singleton
// is refused as no singleton of the running build's: each of these tests fails then.

using System.Collections;
using System.Text.RegularExpressions;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        [UnityTest]
        public IEnumerator AStructOfTheGamesOwnReadsAndWritesItsLocalFieldsThroughTheRunner()
        {
            // Its match field is the match's, counted each tick, and its local fields are its local part's: the
            // view's answer to a mark nothing wrote yet is there
            yield return Until(() => runner.Get<Tally>().ticks > 0 && runner.Get<Tally>().echoed == 1, 10, "the match's Tally to count a tick, and its view to answer a mark of zero");
            var tally = runner.Get<Tally>();
            Assert.AreEqual(0, tally.marked, "nothing marked it yet");

            // Written through the runner, the local field is in the simulation's own local state: the view read it
            // there and answered in the other field, and both read back
            tally.marked = 20;
            Assert.IsTrue(runner.Set(tally), "a [Local] field of the game's own struct is written through the runner");
            yield return Until(() => runner.Get<Tally>().echoed == 41, 10, "the view to answer the mark plain C# wrote");
            Assert.AreEqual(20, runner.Get<Tally>().marked, "the field reads back as it was written");
            var ticks = runner.Get<Tally>().ticks;
            yield return Until(() => runner.Get<Tally>().ticks > ticks, 10, "the match to go on a tick");
            Assert.AreEqual(20, runner.Get<Tally>().marked, "and it stays, beside the match's field as the match goes on");
            Assert.AreEqual(41, runner.Get<Tally>().echoed);

            // The match's field is no script's to write: a value with another one is refused whole, its local
            // fields with it
            var forged = runner.Get<Tally>();
            forged.ticks += 1000;
            forged.marked = 7;
            LogAssert.Expect(LogType.Error, new Regex("Tally\\.ticks belongs to the match, so Set<Tally> wrote nothing"));
            Assert.IsFalse(runner.Set(forged), "a match field given another value than the match has refuses the write");
            yield return null;
            yield return null;
            Assert.AreEqual(20, runner.Get<Tally>().marked, "and nothing of the refused value was written");
        }

        [UnityTest]
        public IEnumerator ALocalSingletonOfTheGamesOwnIsSetAndGotThroughTheRunner()
        {
            // This machine's as a whole: the view's answer to a volume nothing set yet is got
            yield return Until(() => runner.Get<Desk>().heard == 1, 10, "Tallies.purr's view to answer a volume of zero");
            Assert.AreEqual(0, runner.Get<Desk>().volume, "nothing set it yet");

            // Set whole through the runner, it is the simulation's own local singleton: the view read the volume
            // there and answered, and it is got as it was set
            Assert.IsTrue(runner.Set(new Desk { volume = 9 }), "a local singleton that is a struct of the game's own C# is set through the runner");
            yield return Until(() => runner.Get<Desk>().heard == 10, 10, "the view to answer the volume plain C# set");
            Assert.AreEqual(9, runner.Get<Desk>().volume, "it is got as it was set");

            // ...and set again from what was got, as a script that changes one field of it does
            var desk = runner.Get<Desk>();
            desk.volume += 1;
            Assert.IsTrue(runner.Set(desk));
            yield return Until(() => runner.Get<Desk>().heard == 11, 10, "the view to answer the volume set from the one got");
            Assert.AreEqual(10, runner.Get<Desk>().volume);
        }
    }
}
