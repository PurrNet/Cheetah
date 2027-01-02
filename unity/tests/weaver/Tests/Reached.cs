// What is said of the values plain C# isn't shown, in methods the match calls without naming their class (the fixture
// Weaver.Reach, and the package's IdentityWeaver.MatchOnly.cs): nothing where only the match calls them, and what was
// always said where plain C# does too, or where nothing of the assembly calls them.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah.CodeGen;

namespace WeaverTests
{
    static class Reached
    {
        public static void Run()
        {
            var said = new List<WeaveMessage>();
            Program.Check(Program.Weave("Weaver.Reach", null, null, said), "the fixture of methods the match reaches is woven");
            var read = said.Where(m => m.Code == "PCS0601").ToList();
            foreach (var quiet in new[] { "Burst.pattern", "Burst.extra", "Door.boards", "Door.hinges", "Door.knocks", "Door.planks" })
                Program.Check(!read.Any(m => m.Text.Contains(quiet + " ")), $"{quiet}, which only the match or the editor reads, is not said" + Program.Told(read));
            foreach (var (plain, at) in new[] { ("Burst.loaded", "Loaded"), ("Door.lamps", "Lit"), ("Door.keys", "Unlock"), ("Door.bells", "Rings") })
                Program.Same(read.Count(m => m.Text.Contains(plain + " is read here")), 1, $"{plain}, which plain C# may read in {at}, is said once" + Program.Told(read));
            Program.Same(read.Count, 4, "and nothing else" + Program.Told(read));
            Program.Same(said.Count(m => m.Error), 0, "with no error" + Program.Told(said));
        }
    }
}
