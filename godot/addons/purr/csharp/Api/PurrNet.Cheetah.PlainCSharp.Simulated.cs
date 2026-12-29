// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// What a member of the simulation's says where plain C# calls it: that it is the simulation's, where to call it, and
// what plain C# has instead. One text for purr's built-ins and for the packages' (Geometry, Navigation, Chunks...).
// GDScript's is addons/purr/runtime/simulated_only.gd, TypeScript's web/packages/cheetah/src/simulated-only.ts.

using System;
using System.ComponentModel;

namespace PurrNet.Cheetah
{
    /// <summary>What this API's members do when plain C# calls them. Not for game code.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static partial class PlainCSharp
    {
        /// <summary>The exception for a member that only works in simulated code.</summary>
        public static Exception Simulated(string member)
        {
            var dot = member.LastIndexOf('.');
            var type = dot < 0 ? member : member.Substring(0, dot);
            var name = member.Substring(dot + 1);
            var angle = type.IndexOf('<');
            if (angle >= 0) type = type.Substring(0, angle);
            string instead = "";
            // This machine's own: its entities, what it watches, the match it is in. The match can't change them
            if (type == "Local" || type == "LocalEntity" || type == "Session")
            {
#if !GODOT
                if (name == "Start") instead = " To start a match in a scene by name from plain C#, call PurrRunner.current.Request(PurrRequest.Start, name).";
#endif
                return new InvalidOperationException(
                    $"{member} only works in simulated code that this machine runs for itself. Call it in a static [View, Native] method." + instead);
            }
            switch (type)
            {
            case "bool": instead = " In plain C#, keep the value of the last frame and compare."; break;
#if GODOT
            case "Math": instead = " In plain C#, use Godot.Mathf."; break;
            case "Random": instead = " In plain C#, use Godot.GD.RandRange or System.Random, but never to decide match results."; break;
#else
            case "Math": instead = " In plain C#, use Unity.Mathematics.math or UnityEngine.Mathf."; break;
            case "Debug": instead = " In plain C#, use UnityEngine.Debug."; break;
            case "Entity" when name.EndsWith("Component", StringComparison.Ordinal) && !Changes(name):
                instead = " In plain C#, name the component itself, like entity.GetComponent<Health>(), and not a method's own type parameter.";
                break;
            case "Match" when name != "Spawn" && name != "Send":
            case "Time": instead = " In plain C#, use UnityEngine.Time, and PurrRunner.current.status for the match's ticks."; break;
            case "Random": instead = " In plain C#, use UnityEngine.Random or System.Random, but never to decide match results."; break;
            case "File":
            case "Directory":
            case "Path": instead = " In plain C#, use System.IO."; break;
            case "Application": instead = " In plain C#, use UnityEngine.Application."; break;
            case "Navigation":
            case "Navigation.AgentType": instead = " In plain C#, use UnityEngine.AI.NavMesh, or read a field the match keeps the answer in."; break;
            case "Clipboard": instead = " In plain C#, use UnityEngine.GUIUtility.systemCopyBuffer."; break;
            case "Web":
            case "WebRequest": instead = " In plain C#, use UnityEngine.Networking.UnityWebRequest."; break;
            case "Json": instead = " In plain C#, use UnityEngine.JsonUtility."; break;
#endif
            default: if (Changes(name)) instead = " To change the match from plain C#, call a [Command] method that does it."; break;
            }
            return new InvalidOperationException(
                $"{member} only works in simulated code: a [Simulate], [On<T>] or [Command] method, or a method one of those calls." + instead);
        }

        // What an entity, the World and Match have that changes the match, which plain C# asks for with a command
        static bool Changes(string name) =>
            name == "Spawn" || name == "Send" || name == "Destroy" || name == "GiveOwnership" || name == "RemoveOwnership"
            || name == "AddComponent" || name == "RemoveComponent" || name == "Add" || name == "Remove" || name == "Set" || name == "Edit";
    }
}
