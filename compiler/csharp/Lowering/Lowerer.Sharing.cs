// For measuring what the simulation's code shares (purrc's `--sharing`, compiler/src/sharing.h). C# says when an object is
// copied (`new List<int>(a)`, `a.ToArray()`), and the Purr written for it says nothing, as the simulation's values are
// copied wherever they are put. `purr-cs --say-copies` writes them as `a.Copy()`, and says the names of the types that are
// plain values in C# too: its structs and its tuples.

#nullable disable
using System.Collections.Concurrent;
using System.Linq;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // (An analyzer built with `-p:DefineConstants=SAY_COPIES` says them as Unity compiles)
#if SAY_COPIES
        public static bool SayCopies = true;
#else
        public static bool SayCopies;
#endif
        // ...with what the simulation has of the structs of Unity's own, which are values in C# as well
        static readonly ConcurrentDictionary<string, bool> plainValues = new ConcurrentDictionary<string, bool>(new[]
        {
            "UnityRay", "UnityRaycastHit", "UnityRaycastHit2D", "UnityContactPoint", "UnityContactPoint2D", "UnityContactFilter2D",
            "UnityJointLimits", "UnityJointMotor", "UnityJointSpring", "UnitySoftJointLimit", "UnitySoftJointLimitSpring", "UnityJointDrive",
            "UnityJointAngleLimits2D", "UnityJointMotor2D", "UnityJointSuspension2D", "UnityJointTranslationLimits2D", "UnityKeyframe", "UnityWheelHit",
        }.ToDictionary(name => name, _ => true));

        // `new List<int>(a)`, whose copy is what Purr has of `a` wherever it's put
        static string Copied(string place) => SayCopies ? place + ".Copy()" : place;

        // `name` is a value in C# too: a struct, a tuple
        static void PlainValue(string name)
        {
            if (SayCopies)
                plainValues[name] = true;
        }

        // The last line of the Purr then, for `--sharing-values`
        static string PlainValues() => SayCopies ? "// plain values: " + string.Join(",", plainValues.Keys.OrderBy(name => name, System.StringComparer.Ordinal)) + "\n" : "";
    }
}
