// A simulated class's statics the simulation keeps, as the editor's compile leaves them: the lowering says which they
// are in the facts it writes of the assembly, and the post-processor writes the class the fill that stores the
// match's value into each, for plain C# to read the static as it is written (the package's
// Editor/CodeGen/IdentityWeaver.Statics.cs; Assets/Tests/Play/MarketTests.cs plays them).

using System;
using System.IO;
using System.Linq;
using System.Reflection;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;

namespace Identities.EditorTests
{
    public class StaticsTests
    {
        const BindingFlags Declared = BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;
        const string Fill = "<Purr>FillStatics";

        [Test]
        public void TheLoweringSaysWhichStaticsTheSimulationKeeps()
        {
            var facts = File.ReadAllText(Path.Combine(PurrSettings.ProjectFolder, "Library/Purr/csharp/Identities.Game.identities.json"));
            StringAssert.Contains("\"statics\": { \"singleton\": \"Identities.MarketStatics\"", facts, "the singleton that keeps the Market's statics for the match");
            foreach (var name in new[] { "Sold", "Newest", "Sales", "Stalls" })
                StringAssert.Contains($"{{ \"name\": \"{name}\", \"key\": \"{name}\", \"kind\": \"state\"", facts, $"Market.{name} is the match's");
            // `Market.Instance` is set by an Awake Unity runs and used by no code of the simulation's: plain C#'s own
            string Of(string singleton) => facts.Split('\n').First(line => line.Contains($"\"singleton\": \"{singleton}\""));
            StringAssert.DoesNotContain("\"name\": \"Instance\"", Of("Identities.MarketStatics"), "a static the simulation's code doesn't use is none of the match's");
            // `Janitor.Instance` says there is one, where its Awake keeps the first across scene loads: the match goes by it too
            StringAssert.Contains("\"name\": \"Instance\"", Of("Identities.JanitorStatics"), "a static that a kept singleton goes by is the match's");
        }

        [Test]
        public void AClassWithKeptStaticsIsWrittenTheirFill()
        {
            var fill = typeof(Market).GetMethod(Fill, Declared);
            Assert.IsNotNull(fill, "the post-processor wrote the Market the fill of its statics");
            Assert.IsTrue(fill.IsStatic && fill.IsAssembly, "static, and the assembly's own");
            CollectionAssert.AreEqual(new[] { typeof(IntPtr), typeof(IntPtr), typeof(int[]) }, fill.GetParameters().Select(p => p.ParameterType).ToArray(),
                "it takes the singleton's value, its local fields and the places the running game has each static at");
            // A simulated class with no static kept, and a plain script that reads another's, are written none
            Assert.IsNull(typeof(Stall).GetMethod(Fill, Declared), "a class with no static kept has no fill");
            Assert.IsNull(typeof(Board).GetMethod(Fill, Declared), "a plain script has none");
            // The statics are C#'s own fields still: plain C# reads them as written
            Assert.IsNotNull(typeof(Market).GetField("Sold", Declared));
            Assert.AreEqual(typeof(Stall), typeof(Market).GetField("Newest", Declared).FieldType);
        }
    }
}
