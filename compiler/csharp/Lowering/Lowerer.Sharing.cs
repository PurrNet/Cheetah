// For measuring what the simulation's code shares (purrc's `--sharing`, compiler/src/sharing.h). C# says when an object is
// copied (`new List<int>(a)`, `a.ToArray()`), and the Purr written for it says nothing, as the simulation's values are
// copied wherever they are put. `purr-cs --say-copies` writes them as `a.Copy()`, and hands over the names of the types
// that are plain values in C# too: its structs and its tuples.

#nullable disable
using System.Collections.Concurrent;
using System.Linq;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        public static bool SayCopies;
        static readonly ConcurrentDictionary<string, bool> plainValues = new ConcurrentDictionary<string, bool>();

        // `new List<int>(a)`, whose copy is what Purr has of `a` wherever it's put
        static string Copied(string place) => SayCopies ? place + ".Copy()" : place;

        // `name` is a value in C# too: a struct, a tuple
        static void PlainValue(string name)
        {
            if (SayCopies)
                plainValues[name] = true;
        }

        public static string PlainValues() => string.Join(",", plainValues.Keys.OrderBy(name => name, System.StringComparer.Ordinal));
    }
}
