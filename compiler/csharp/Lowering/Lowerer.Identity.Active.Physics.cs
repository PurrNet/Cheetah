// An object that is off and its physics: Unity takes the
// Rigidbody and colliders of an object turned off out of its physics world, and puts them back as it is turned on.
// The packages do it for an entity with their own `Off`: a turn
// adds and removes it with UnityEngine.Inactive, where the game has the package. What Unity sends of it differs by
// physics, as Unity 6000.0.85f2 was seen to: its 3D physics sends neither side an `OnCollisionExit` or
// `OnTriggerExit` as one goes off, where Box3D says both parted, so a 3D exit is dropped where either side is off, or
// the collider's own object is, a child of either's; its
// 2D physics sends both their exits (`Physics2D.callbacksOnDisable`), as Box2D says them, so a 2D one is kept. Both
// send the enter again as the object is back, as the packages do.
//
// Nothing of it is written where the code turns nothing off: a game that doesn't lowers to the text it had.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The packages' components a turn adds and removes beside UnityEngine.Inactive: each package the game has
        // whose `Off` it declares (Identity.Active, Turned)
        IEnumerable<string> OffComponents()
        {
            foreach (var package in new[] { "Box3D", "Box2D" })
                if (compilation.GetTypeByMetadataName("PurrNet.Cheetah.Game." + package + ".Off") != null)
                    yield return package + ".Off";
        }

        // Whether a marked touch message is a 3D exit that an object going off would send, which Unity's 3D physics
        // doesn't: where the code turns objects off
        bool OffDropsExit(IMethodSymbol method) =>
            switchable && turnsOff && (method.Name == "OnCollisionExit" || method.Name == "OnTriggerExit") && Touch2D(method.Name) == "";

        // ...the World it asks whether either side is off (Unity.Physics.Messages, TouchFacts), as a handler of the API's
        // `Parted` does (Lowerer.Touches.cs, OffDropsParted)
        void OffTouchFacts(Facts f)
        {
            if (TouchNamed(f.Method) != null && OffDropsExit(f.Method) || f.Entry && TouchNamed(f.Method) == null && switchable && turnsOff && !Has(f.Method, "Local") && TouchHeard(OnEventType(f.Method)) == "Box3D.Parted")
                Raise(ref f.World, Access.Read);
        }

        // ...and the line its handler starts with, after the one that tells a sensor's from a collider's
        // (Unity.Physics.Messages, TouchHanded): the parting of an object that is off, or of one with an object that
        // is, is none of Unity's; nor is that of a collider of either one's body whose own object is (a child turned off)
        IEnumerable<string> OffTouchLines(IMethodSymbol method, string touch)
        {
            if (OffDropsExit(method))
                yield return OffPartedLine(touch);
        }

        string OffPartedLine(string touch) =>
            "if (" + string.Join(" || ", new[] { code.Own, touch + ".other", touch + ".part", touch + ".otherPart" }.Select(e => code.WorldName + ".Has<" + InactiveComponent + ">(" + e + ")")) + ") return;";
    }
}
