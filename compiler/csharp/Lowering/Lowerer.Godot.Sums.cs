using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    // Godot's Mathf and vector methods whose rule isn't Purr's own function's: packages/godot has them as Godot's source does,
    // and as GodotSharp's where the two differ (Godot.CSharp: what's near enough to be equal, Wrap, a vector's Snapped)
    sealed partial class Lowerer
    {
        // A call of Mathf's that is one of these, or null
        string GodotMathfSum(string name, bool whole, string all)
        {
            switch (name)
            {
                case "PosMod": return "Godot." + (whole ? "PosMod" : "FPosMod") + "(" + all + ")";
                case "Wrap": return "Godot." + (whole ? "WrapInt" : "CSharp.Wrap") + "(" + all + ")";
                case "InverseLerp": case "Remap": case "AngleDifference": case "LerpAngle": case "RotateToward": case "PingPong": case "Snapped":
                    return "Godot." + name + "(" + all + ")";
                case "IsZeroApprox": case "IsEqualApprox": return "Godot.CSharp." + name + "(" + all + ")";
                case "SmoothStep": return "Math.SmoothStep(" + all + ")";
            }
            return null;
        }

        // A call on a Vector2 or Vector3 that is one of these, or null. `of` is the vector, `args` what it's given
        string GodotVectorSum(InvocationExpressionSyntax call, string type, string name, ExpressionSyntax target, string of, List<string> args)
        {
            string all = string.Join(", ", new[] { of }.Concat(args));
            switch (name)
            {
                case "DirectionTo": return "Math.Normalize(" + args[0] + " - " + Operand(target, of) + ")";
                case "LimitLength": return "Godot." + name + "(" + (args.Count == 0 ? of + ", 1.0" : all) + ")";
                case "Slide": case "Project": case "AngleTo": case "SignedAngleTo": return "Godot." + name + "(" + all + ")";
                case "Reflect": return "Godot.MirrorAbout(" + all + ")"; // About the line: Bounce is the one that comes off a wall
                case "IsZeroApprox": case "IsEqualApprox": return "Godot.CSharp." + name + "(" + all + ")";
                case "Cross": case "Angle": case "Orthogonal": case "Aspect":
                    return type == "Vector2" ? "Godot." + name + "(" + all + ")" : null;
                case "AngleToPoint": return "Godot.Angle(" + args[0] + " - " + Operand(target, of) + ")";
                case "Snapped":
                {
                    if (model.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type?.Name != type)
                        args[0] = GodotValueTypes[type] + "(" + args[0] + ")"; // One step for every part
                    return "Godot.CSharp.Snapped(" + of + ", " + args[0] + ")";
                }
                case "Round": case "Floor": case "Ceil": case "Min": case "Max": return "Math." + name + "(" + all + ")";
                case "Inverse": return "(1.0 / " + Operand(target, of) + ")";
                case "IsNormalized": return "(Math.Abs(Math.LengthSq(" + of + ") - 1.0) < 0.000001)";
            }
            return null;
        }
    }
}
