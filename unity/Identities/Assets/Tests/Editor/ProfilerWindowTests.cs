using System.Collections.Generic;
using System.IO;
using System.Text;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;

namespace Identities.EditorTests
{
    // What the Profiler window keeps to show of what the match hands it. Which seconds
    // those are, with a pause and Record off left out, is the match's (tests/test_profile_window.c).
    public class ProfilerWindowTests
    {
        // A span as purr/profile_window.h lays it out, with one system
        static byte[] Bytes(uint number, uint ticks, uint version = 1)
        {
            var bytes = new MemoryStream();
            using var to = new BinaryWriter(bytes);
            void Text(string text)
            {
                to.Write((ushort)Encoding.UTF8.GetByteCount(text));
                to.Write(Encoding.UTF8.GetBytes(text));
            }
            foreach (var n in new[] { version, number, 0u, ticks, 2u, 1u, 60u }) to.Write(n);
            foreach (var n in new[] { 1.0, 5.0, 0.5, 0.25, 0.75 }) to.Write(n);
            Text($"{ticks} ticks");
            Text("Rollbacks: 1");
            Text("0.30 ms");
            to.Write(2u);
            to.Write(0.2);
            to.Write(0.3);
            to.Write(1u);
            to.Write(0.1);
            to.Write(0.75);
            to.Write(7u);
            to.Write(5u);
            Text("Ball.Tick");
            Text("Assets/Ball.cs");
            foreach (var column in new[] { "0.100", "75", "0.100", "0.090", "1" }) Text(column);
            to.Write(0u);
            to.Flush();
            return bytes.ToArray();
        }

        static List<float> asked;

        static bool Take(PurrProfilerKept kept, uint number)
        {
            asked = new List<float>();
            return kept.Take(seconds =>
            {
                asked.Add(seconds);
                return Bytes(number, seconds == 0 ? 90u : (uint)seconds * 20);
            }, 0.5, 0.25);
        }

        [Test]
        public void ASpanIsReadAsTheMatchWroteIt()
        {
            var read = PurrProfileShown.Read(Bytes(3, 20));
            Assert.AreEqual((3u, false, 20u, 2u, 1u, 60u), (read.number, read.paused, read.ticks, read.ticksAgain, read.rollbacks, read.frames));
            Assert.AreEqual((1.0, 5.0, 0.5, 0.25, 0.75), (read.seconds, read.systemsMs, read.afterMs, read.againMs, read.rollbackMs));
            Assert.AreEqual(("20 ticks", "Rollbacks: 1", "0.30 ms"), (read.summary, read.cost, read.highest));
            CollectionAssert.AreEqual(new[] { 0.2, 0.3 }, read.bars);
            var row = read.systems[0];
            Assert.AreEqual(("Ball.Tick", "Assets/Ball.cs", 7, 5, 0.1, 0.75), (row.name, row.file, row.line, row.column, row.ms, row.share));
            CollectionAssert.AreEqual(new[] { "0.100", "75", "0.100", "0.090", "1" }, row.columns);
            Assert.AreEqual(0, read.views.Count);
            Assert.IsNull(PurrProfileShown.Read(Bytes(3, 20, version: 2)), "a library of another version's says nothing the window can read");
            Assert.IsNull(PurrProfileShown.Read(null));
        }

        [Test]
        public void TheWindowTakesNumbersThatAreOthers()
        {
            var kept = new PurrProfilerKept();
            Assert.IsNull(kept.Of(0), "nothing was measured");
            Assert.IsFalse(kept.Take(_ => null, 0, 0));
            Assert.IsTrue(Take(kept, 1));
            Assert.AreEqual((20u, 100u, 90u), (kept.Of(0).ticks, kept.Of(1).ticks, kept.Of(2).ticks), "a second, five, and since cleared");
            Assert.IsFalse(Take(kept, 1), "the same again is nothing to draw");
            Assert.AreEqual(1, asked.Count, "...and costs one look");
            Assert.IsTrue(Take(kept, 2));
            kept.Drop();
            Assert.IsNull(kept.Of(0));
        }

        [Test]
        public void AScriptReloadKeepsThem()
        {
            var before = PurrProfilerKept.Saved(); // An open window's
            try
            {
                var kept = new PurrProfilerKept();
                Take(kept, 4);
                kept.Save();
                var saved = PurrProfilerKept.Saved();
                Assert.AreEqual((4u, 100u, 0.5, 0.25), (saved.Of(0).number, saved.Of(1).ticks, saved.matchMs, saved.showMs));
                kept.Drop();
                kept.Save();
                Assert.IsNull(PurrProfilerKept.Saved().Of(0));
            }
            finally
            {
                before.Save();
            }
        }
    }
}
