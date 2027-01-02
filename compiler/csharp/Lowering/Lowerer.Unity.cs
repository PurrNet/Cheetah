// UnityEngine's and Unity.Mathematics' types and math, as Purr's. Unity.Mathematics is Purr's own naming, so `math`
// lowers one to one; UnityEngine's Mathf and Vector members keep Unity's behavior, through helpers written once into
// the output where Purr's built-in differs. Anything else is refused with what to write.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsUnity(INamedTypeSymbol type) => type != null && NamespaceEquals(type.ContainingNamespace, "UnityEngine");
        static bool IsMathematics(INamedTypeSymbol type) => type != null && NamespaceEquals(type.ContainingNamespace, "Unity.Mathematics");

        static readonly Dictionary<string, string> UnityTypes = new Dictionary<string, string>
        {
            ["Vector2"] = "float2", ["Vector3"] = "float3", ["Vector4"] = "float4",
            ["Vector2Int"] = "int2", ["Vector3Int"] = "int3",
            ["Quaternion"] = "quaternion", ["Matrix4x4"] = "float4x4",
            ["Color"] = "Color", ["Rect"] = "Rect", ["BoundsInt"] = "Tiles.Block",
            // Unity's own objects, which a [Local] field holds as Purr's does (`local UnityEngine.Mesh badge;`): a script
            // or the Inspector gives one, and Purr's code hands it to an `extern` function
            ["Mesh"] = "UnityEngine.Mesh", ["Material"] = "UnityEngine.Material", ["AudioClip"] = "UnityEngine.AudioClip",
        };

        string UnityTypeName(INamedTypeSymbol type, SyntaxNode at)
        {
            if (UnityTypes.TryGetValue(type.Name, out var name))
                return name;
            // A wait kept is its seconds (Lowerer.Identity.Clock.cs)
            if (IsWaitForSeconds(type) && at.FirstAncestorOrSelf<BaseFieldDeclarationSyntax>() == null)
                return "float";
            if (PhysicsTypeName(type, at) is string physical)
                return physical;
            // A CharacterController's CollisionFlags are Unity's number for them (Lowerer.Unity.Controller.cs)
            if (ControllerTypeName(type) is string flags)
                return flags;
            // ...and the animator's infos are the package's, and HumanBodyBones Unity's number for each (Lowerer.Unity.Animator.cs)
            if (AnimatorTypeName(type) is string animated)
                return animated;
            // A curve or a gradient, as the Inspector sets it (Lowerer.Unity.Curves.cs)
            if (CurveTypeName(type) is string curve)
                return curve;
            if (IsRigidbodyType2D(type))
                return RigidbodyType2DName(type, at);
            // A Rigidbody2D's constraints are Unity's number for them (Lowerer.Unity.Physics2D.cs), and a Rigidbody's
            // (Lowerer.Unity.Physics.Constraints.cs); so is how a PhysicsMaterial2D combines (Unity.Physics2D.Materials)
            if (IsRigidbodyConstraints2D(type) || IsRigidbodyConstraints(type) || IsMaterialCombine2D(type))
                return "int";
            // A started coroutine, as `StartCoroutine` returned it: the task's handle
            if (IsCoroutineHandle(type))
                return "Task";
            // A GameObject or a Transform in the simulation's code is the entity it is of (Identity.Objects)
            if (IsEntityObject(type))
                return "Entity";
            // A key as a value is Unity's number for it; read as a key, what it can be is known (Identity.Keys)
            if (IsKeyCode(type))
                return "int";
            // ...and a touch's phase is Unity's number for it (Identity.Touch)
            if (IsTouchPhase(type))
                return "int";
            Report(at, "PCS0300", $"`UnityEngine.{type.Name}` isn't supported in simulated code. Use simulated types here, and keep Unity objects in a MonoBehaviour or a [Local] field.");
            return "int";
        }

        static readonly Dictionary<string, string[]> Directions = new Dictionary<string, string[]>
        {
            ["zero"] = new[] { "0", "0", "0", "0" },
            ["one"] = new[] { "1", "1", "1", "1" },
            ["up"] = new[] { "0", "1", "0" },
            ["down"] = new[] { "0", "-1", "0" },
            ["left"] = new[] { "-1", "0", "0" },
            ["right"] = new[] { "1", "0", "0" },
            ["forward"] = new[] { "0", "0", "1" },
            ["back"] = new[] { "0", "0", "-1" },
        };

        static int VectorSize(string unityType) => unityType switch
        {
            "Vector2" or "Vector2Int" => 2,
            "Vector3" or "Vector3Int" => 3,
            _ => 4,
        };

        // `bound` is what the member is of where it is written after a `?.` (`aim?.magnitude`: Lowerer.Maybe.cs)
        string UnityMember(ExpressionSyntax m, ISymbol symbol, string bound = null)
        {
            // (a member of Unity's physics after a `?.` is not read here: it is as it was before the physics' queries)
            if (m is MemberAccessExpressionSyntax written && PhysicsMember(written, symbol) is string physical)
                return physical;
            if (IsUnity(symbol.ContainingType) && CurveMember(m, symbol, bound) is string curve)
                return curve;
            // Unity's RigidbodyType2D is the Box2D package's BodyType, of the same names (Lowerer.Unity.Physics2D.cs)
            if (symbol is IFieldSymbol bodyType && IsRigidbodyType2D(bodyType.ContainingType))
                return "Box2D.BodyType." + bodyType.Name;
            // ...and its RigidbodyConstraints2D is Unity's number for each, and a Rigidbody's RigidbodyConstraints
            if (symbol is IFieldSymbol frozen && frozen.HasConstantValue && (IsRigidbodyConstraints2D(frozen.ContainingType) || IsRigidbodyConstraints(frozen.ContainingType) || IsMaterialCombine2D(frozen.ContainingType)))
                return Convert.ToInt32(frozen.ConstantValue).ToString(System.Globalization.CultureInfo.InvariantCulture);
            // ...and so are a CharacterController's CollisionFlags
            if (CollisionFlagsMember(symbol) is string flag)
                return flag;
            // ...and the way a CapsuleCollider2D lies
            if (symbol is IFieldSymbol lying && lying.HasConstantValue && IsCapsuleDirection2D(lying.ContainingType))
                return Convert.ToInt32(lying.ConstantValue).ToString(System.Globalization.CultureInfo.InvariantCulture);
            // ...and HumanBodyBones, and the animator's infos' members (Lowerer.Unity.Animator.cs)
            if (HumanBodyBonesMember(symbol) is string bone)
                return bone;
            if (InfoMember(m, symbol) is string info)
                return info;
            string type = symbol.ContainingType.Name, name = symbol.Name;
            string receiver() => bound ?? Expression(((MemberAccessExpressionSyntax)m).Expression);
            if ((TileValueMember(m, symbol, receiver) ?? MatrixMember(m, symbol, receiver)) is string valued) // (Unity.Tilemaps, Unity.Matrices)
                return valued;

            if (IsMathematics(symbol.ContainingType))
            {
                if (m is MemberAccessExpressionSyntax of && MaskPart(of, symbol) is string part)
                    return part;
                // Unity.Mathematics is how Purr names its math: its members are Purr's.
                if (type == "math")
                {
                    if (name == "PI" || PurrMathHas(MathName(name)))
                        return "Math." + (name == "PI" ? "PI" : MathName(name));
                    return Refused(m, $"`math.{name}` has no simulated version. Use a value from `PurrNet.Cheetah.Math`.");
                }
                if (symbol.IsStatic && !MathematicsStatics.Contains(type + "." + name))
                    return Refused(m, $"`{type}.{name}` has no simulated version. Use one of these: " + string.Join(", ", MathematicsStatics.Where(s => s.StartsWith(type + ".", StringComparison.Ordinal))));
                return symbol.IsStatic ? type + "." + name : receiver() + "." + name;
            }
            if (type == "Color" && symbol.IsStatic && Colors.TryGetValue(name, out var color))
                return color;
            if (UnityTypes.TryGetValue(type, out var purr) && type.StartsWith("Vector", StringComparison.Ordinal))
            {
                if (symbol.IsStatic && Directions.TryGetValue(name, out var parts))
                {
                    int size = VectorSize(type);
                    if (parts.Length < size || name == "forward" && size == 2 || name == "back" && size == 2)
                        return Refused(m, $"`{type}.{name}` has no {size}D value.");
                    return purr + "(" + string.Join(", ", parts.Take(size)) + ")";
                }
                if (symbol.IsStatic && name == "kEpsilon")
                    return "0.00001";
                if (symbol.IsStatic && name == "kEpsilonNormalSqrt")
                    return "1E-15";
                if (!symbol.IsStatic)
                {
                    bool whole = type.EndsWith("Int", StringComparison.Ordinal);
                    switch (name)
                    {
                        case "x": case "y": case "z": case "w": return receiver() + "." + name;
                        case "magnitude": return "Math.Length(" + receiver() + ")";
                        // A whole vector's is a whole number, which Purr's LengthSq (a float) isn't
                        case "sqrMagnitude": return (whole ? Unity("Unity" + type + "SqrMagnitude") : "Math.LengthSq") + "(" + receiver() + ")";
                        case "normalized": return UnityNormalized(type) + "(" + receiver() + ")";
                    }
                }
            }
            if (type == "Color" && !symbol.IsStatic)
            {
                switch (name)
                {
                    case "r": case "g": case "b": case "a": return receiver() + "." + name;
                    case "grayscale": return Unity("UnityColorGrayscale") + "(" + receiver() + ")";
                    case "maxColorComponent": return Unity("UnityColorMaxComponent") + "(" + receiver() + ")";
                }
            }
            if (type == "Rect" && !symbol.IsStatic && (name is "x" or "y" or "width" or "height" or "position" or "size" or "center"))
                return receiver() + "." + name;
            if (type == "Quaternion")
            {
                switch (name)
                {
                    case "identity": return "quaternion.identity";
                    case "kEpsilon": return "0.000001";
                    // Purr's quaternion keeps its four numbers in `value`
                    case "x": case "y": case "z": case "w": return receiver() + ".value." + name;
                    case "normalized": return "Math.Normalize(" + receiver() + ")";
                    // (Set, `rotation.eulerAngles = angles;`, is the assignment's: EulerAnglesSet)
                    case "eulerAngles": return Unity("UnityQuaternionEulerAngles") + "(" + receiver() + ")";
                }
            }
            if (type == "Mathf")
            {
                switch (name)
                {
                    case "Infinity": return Infinity(m, "Mathf.Infinity", false);
                    case "NegativeInfinity": return Infinity(m, "Mathf.NegativeInfinity", true);
                    case "PI": return "3.1415927";
                    case "Deg2Rad": return "0.017453292";
                    case "Rad2Deg": return "57.29578";
                    case "Epsilon": return "1.401298E-45";
                }
            }
            if (type == "Random")
                return Roll(name, null, m); // In Purr code, Unity's rolls are Purr's: the run's own generator, the same on every machine
            return UnityRefused(m, type, name);
        }

        string UnityCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string type = method.ContainingType.Name, name = method.Name;
            if ((BlockCall(call, method) ?? MatrixCall(call, method)) is string valued) // (Unity.Tilemaps, Unity.Matrices)
                return valued;
            // What has no Purr spelling says so first: nothing of its arguments is the matter
            if (IsUnity(method.ContainingType) && UnityMathRefused.ContainsKey(type + "." + name))
                return UnityRefused(call, type, name);
            // math.any, math.all and math.select are written from what they are asked of (Lowerer.Unity.Masks.cs)
            if (IsMathematics(method.ContainingType) && type == "math" && MaskCall(call, method) is string masked)
                return masked;
            // A log line with a format, or handed the object it is about, which is never read (Lowerer.Small.cs)
            if (IsUnity(method.ContainingType) && type == "Debug" && Logged(call, method) is string line)
                return line;
            // A curve's or a gradient's Evaluate, and the curves Unity makes (Lowerer.Unity.Curves.cs)
            if (CurveCall(call, method) is string curve)
                return curve;
            var args = call.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList();
            string all = string.Join(", ", args);
            // An argument the lowering writes beside an operator: in parentheses where it is more than a name or a call
            string operand(int i) => Operand(call.ArgumentList.Arguments[i].Expression, args[i]);
            // What a method of a value is called on (`velocity.Normalize()`): a method that changes it is the
            // value set, `velocity = ...`
            string self() => Expression(((MemberAccessExpressionSyntax)call.Expression).Expression);
            // The `out` arguments from the one at `from` on
            string outs(int from) => string.Join(", ", args.Skip(from).Select(a => "out " + a));
            // `a + (b - a) * t` writes `a` twice: an `a` that is worked out (a call, a roll) goes through a function,
            // which works it out once
            string lerp(string helper, string t) => RepeatsWork(call.ArgumentList.Arguments[0].Expression)
                ? helper + "(" + args[0] + ", " + args[1] + ", " + t + ")"
                : "(" + operand(0) + " + (" + operand(1) + " - " + operand(0) + ") * " + t + ")";

            if (IsMathematics(method.ContainingType))
            {
                if (type == "math")
                {
                    // math.float2(1, 2) makes a float2, as `new float2(1, 2)` does
                    if (name.StartsWith("float", StringComparison.Ordinal) || name.StartsWith("int", StringComparison.Ordinal) || name.StartsWith("bool", StringComparison.Ordinal) || name == "quaternion")
                        return name + "(" + all + ")";
                    if (name == "radians" && args.Count == 1 && model.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is { HasValue: true } degrees
                        && (degrees.Value is int || degrees.Value is float || degrees.Value is double))
                        return Number(Convert.ToDouble(degrees.Value, System.Globalization.CultureInfo.InvariantCulture), true) + "deg";
                    if (name == "hash" && args.Count == 1) // (Lowerer.Hashes.cs)
                        return MathHashCall(call, method, args[0]);
                    if (!PurrMathHas(MathName(name)))
                        return Refused(call, $"`math.{name}` has no simulated version. Use a function from `PurrNet.Cheetah.Math`.");
                    return "Math." + MathName(name) + "(" + all + ")";
                }
                // quaternion.EulerZXY is Unity.Mathematics' spelling of the order Purr's Euler takes.
                if (type == "quaternion" && name == "EulerZXY")
                    return "quaternion.Euler(" + all + ")";
                if (method.IsStatic && !MathematicsStatics.Contains(type + "." + name))
                    return Refused(call, $"`{type}.{name}` has no simulated version. Use one of these: " + string.Join(", ", MathematicsStatics.Where(s => s.StartsWith(type + ".", StringComparison.Ordinal))));
                // `a.Equals(b)` of two vectors is every part equal: Purr's `==`
                if (!method.IsStatic && name == "Equals" && args.Count == 1 && ComparedType(method.ContainingType) != null && Same(method.Parameters[0].Type, method.ContainingType)
                    && call.Expression is MemberAccessExpressionSyntax equal)
                    return "(" + Operand(equal.Expression, self()) + " == " + operand(0) + ")";
                return (method.IsStatic ? type : Expression(((MemberAccessExpressionSyntax)call.Expression).Expression)) + "." + name + "(" + all + ")";
            }
            switch (type)
            {
                case "Mathf":
                    switch (name)
                    {
                        case "Abs": case "Sqrt": case "Sin": case "Cos": case "Tan": case "Asin": case "Acos": case "Atan": case "Atan2":
                        case "Floor": case "Ceil": case "Round": case "Pow": case "Exp": case "Log10": case "Log" when args.Count == 1:
                            return "Math." + name + "(" + all + ")";
                        case "Log": return "(Math.Log(" + args[0] + ") / Math.Log(" + args[1] + "))";
                        case "Min": case "Max":
                            // Of two, or of the numbers themselves however many: Unity keeps the smaller one by one
                            if (args.Count >= 2)
                                return args.Skip(1).Aggregate(args[0], (so, next) => "Math." + name + "(" + so + ", " + next + ")");
                            return Refused(call, $"`Mathf.{name}` can't take a list or array in simulated code. Loop over it and keep the {(name == "Min" ? "smallest" : "largest")}, or pass the numbers: `Mathf.{name}(a, b, c)`.");
                        case "FloorToInt": return "int(Math.Floor(" + all + "))";
                        case "CeilToInt": return "int(Math.Ceil(" + all + "))";
                        case "RoundToInt": return "int(Math.Round(" + all + "))";
                        case "Sign": return Unity("UnityMathfSign") + "(" + all + ")";
                        case "Clamp" when method.Parameters[0].Type.SpecialType == SpecialType.System_Single: return Unity("UnityMathfClamp") + "(" + all + ")";
                        case "Clamp": return Unity("UnityMathfClampInt") + "(" + all + ")";
                        case "Clamp01": return Unity("UnityMathfClamp") + "(" + all + ", 0, 1)";
                        case "LerpUnclamped": return lerp(Unity("UnityMathfLerpUnclamped"), operand(2));
                        case "Lerp": case "InverseLerp": case "MoveTowards": case "Repeat": case "Approximately":
                        case "DeltaAngle": case "LerpAngle": case "MoveTowardsAngle": case "PingPong": case "SmoothStep":
                            return Unity("UnityMathf" + name) + "(" + all + ")";
                        case "NextPowerOfTwo": case "ClosestPowerOfTwo": case "IsPowerOfTwo": return Unity("UnityMathf" + name) + "(" + all + ")";
                        case "SmoothDamp": case "SmoothDampAngle": return SmoothDamp(call, type, name);
                    }
                    break;
                case "Vector2":
                case "Vector3":
                case "Vector4":
                    switch (name)
                    {
                        case "Dot": return "Math.Dot(" + all + ")";
                        case "Cross" when type == "Vector3": return "Math.Cross(" + all + ")";
                        case "Distance": return "Math.Distance(" + all + ")";
                        case "Min": case "Max": return "Math." + name + "(" + all + ")";
                        case "Magnitude": return "Math.Length(" + all + ")";
                        case "SqrMagnitude": return "Math.LengthSq(" + (method.IsStatic ? all : self()) + ")";
                        case "Normalize" when method.IsStatic: return UnityNormalized(type) + "(" + all + ")";
                        case "Normalize": return self() + " = " + UnityNormalized(type) + "(" + self() + ")";
                        case "LerpUnclamped": return lerp(Unity("{V}LerpUnclamped", type), operand(2));
                        case "Lerp": return lerp(Unity("{V}LerpUnclamped", type), Unity("UnityMathfClamp") + "(" + args[2] + ", 0, 1)");
                        case "Scale" when method.IsStatic: return "(" + operand(0) + " * " + operand(1) + ")";
                        case "Scale": return self() + " = " + self() + " * " + operand(0);
                        case "Set": return self() + " = " + UnityTypes[type] + "(" + all + ")";
                        case "MoveTowards": case "Angle" when type != "Vector4": case "ClampMagnitude" when type != "Vector4": case "Reflect" when type != "Vector4":
                            return Unity("{V}" + name, type) + "(" + all + ")";
                        case "SignedAngle": case "Perpendicular": case "Project": case "ProjectOnPlane":
                            return Unity("Unity" + type + name) + "(" + all + ")";
                        case "RotateTowards": case "SlerpUnclamped": return Unity("UnityVector3" + name) + "(" + all + ")";
                        case "Slerp": return Unity("UnityVector3SlerpUnclamped") + "(" + args[0] + ", " + args[1] + ", " + Unity("UnityMathfClamp") + "(" + args[2] + ", 0, 1))";
                        case "OrthoNormalize": return Unity(args.Count == 3 ? "UnityVector3OrthoNormalize3" : "UnityVector3OrthoNormalize") + "(" + all + ")";
                        case "SmoothDamp" when type != "Vector4": return SmoothDamp(call, type, name);
                    }
                    break;
                case "Vector2Int":
                case "Vector3Int":
                    switch (name)
                    {
                        case "Distance": return "Math.Length(" + operand(0) + " - " + operand(1) + ")";
                        case "Min": case "Max": return "Math." + name + "(" + all + ")";
                        case "Scale" when method.IsStatic: return "(" + operand(0) + " * " + operand(1) + ")";
                        case "Scale": return self() + " = " + self() + " * " + operand(0);
                        case "Set": return self() + " = " + UnityTypes[type] + "(" + all + ")";
                        // Unity's order: no smaller than min, then no larger than max
                        case "Clamp": return self() + " = Math.Min(" + args[1] + ", Math.Max(" + args[0] + ", " + self() + "))";
                        case "FloorToInt": return UnityTypes[type] + "(Math.Floor(" + all + "))";
                        case "CeilToInt": return UnityTypes[type] + "(Math.Ceil(" + all + "))";
                        case "RoundToInt": return UnityTypes[type] + "(Math.Round(" + all + "))";
                        // Whole numbers have no rounding to allow for: Equals is `==`
                        case "Equals": return "(" + self() + " == " + operand(0) + ")";
                    }
                    break;
                case "Quaternion":
                    switch (name)
                    {
                        // Unity's Euler angles are degrees, applied about z, then x, then y: Unity.Mathematics' EulerZXY.
                        case "Euler" when args.Count == 3: return "quaternion.Euler(float3(" + all + ") * 0.017453292)";
                        case "Euler" when args.Count == 1: return "quaternion.Euler(" + operand(0) + " * 0.017453292)";
                        case "AngleAxis": return "quaternion.AxisAngle(Math.Normalize(" + args[1] + "), " + operand(0) + " * 0.017453292)";
                        // Purr's LookRotation and FromToRotation are Unity's, with its fallbacks (the spec, Math)
                        case "LookRotation": return "quaternion.LookRotation(" + args[0] + ", " + (args.Count == 2 ? args[1] : "float3(0, 1, 0)") + ")";
                        case "SetLookRotation": return self() + " = quaternion.LookRotation(" + args[0] + ", " + (args.Count == 2 ? args[1] : "float3(0, 1, 0)") + ")";
                        case "FromToRotation": return "quaternion.FromToRotation(" + all + ")";
                        case "SetFromToRotation": return self() + " = quaternion.FromToRotation(" + all + ")";
                        case "Dot": case "Inverse": return "Math." + name + "(" + all + ")";
                        case "Normalize" when method.IsStatic: return "Math.Normalize(" + all + ")";
                        case "Normalize": return self() + " = Math.Normalize(" + self() + ")";
                        case "Set": return self() + " = quaternion(" + all + ")";
                        // Both take the short way around, as Unity's do
                        case "SlerpUnclamped": return "Math.Slerp(" + all + ")";
                        case "Slerp": return "Math.Slerp(" + args[0] + ", " + args[1] + ", " + Unity("UnityMathfClamp") + "(" + args[2] + ", 0, 1))";
                        case "LerpUnclamped": return "Math.Nlerp(" + all + ")";
                        case "Lerp": return "Math.Nlerp(" + args[0] + ", " + args[1] + ", " + Unity("UnityMathfClamp") + "(" + args[2] + ", 0, 1))";
                        case "ToAngleAxis": return Unity("UnityQuaternionToAngleAxis") + "(" + self() + ", " + outs(0) + ")";
                        case "Angle": case "RotateTowards": return Unity("UnityQuaternion" + name) + "(" + all + ")";
                    }
                    break;
                case "Color":
                    switch (name)
                    {
                        case "HSVToRGB": return Unity("UnityColorHSVToRGB") + "(" + all + (args.Count == 3 ? ", true)" : ")");
                        case "RGBToHSV": return Unity("UnityColorRGBToHSV") + "(" + args[0] + ", " + outs(1) + ")";
                        case "LerpUnclamped": return lerp(Unity("UnityColorLerpUnclamped"), operand(2));
                        case "Lerp": return lerp(Unity("UnityColorLerpUnclamped"), Unity("UnityMathfClamp") + "(" + args[2] + ", 0, 1)");
                    }
                    break;
                case "Rect" when name == "Contains" && !method.IsStatic:
                    return Expression(((MemberAccessExpressionSyntax)call.Expression).Expression) + ".Contains(" + all + ")";
                case "Rect" when name == "MinMaxRect" && args.Count == 4:
                    return Unity("UnityRectMinMaxRect") + "(" + all + ")";
                case "Debug":
                    // The simulation has one log: a warning and an error are its lines, said to be one
                    if ((name == "Log" || name == "LogWarning" || name == "LogError") && args.Count == 1)
                    {
                        var logged = Strip(call.ArgumentList.Arguments[0].Expression);
                        bool isText = model.GetTypeInfo(logged).Type?.SpecialType == SpecialType.System_String;
                        if (name == "Log")
                            return "Debug.Log(" + (isText ? args[0] : Logged(logged, args[0])) + ")";
                        // What kind the line is, is said at its start (the text in parentheses where it is a sum or a choice)
                        return "Debug.Log(\"" + (name == "LogWarning" ? "Warning: " : "Error: ") + "\" + " + (!isText ? Logged(logged, args[0]) : logged is InterpolatedStringExpressionSyntax ? args[0] : operand(0)) + ")";
                    }
                    break;
                case "Random":
                    // Unity's int Range leaves its max out, as Purr's NextInt does; its float Range may give the max,
                    // which Purr's NextFloat doesn't: a difference of one value in four billion.
                    return Roll(name, method, call);
            }
            return UnityRefused(call, type, name);
        }

        // Unity.Mathematics' lowercase names as Purr's: math.lengthsq is Math.LengthSq.
        static string MathName(string name) => name switch
        {
            "lengthsq" => "LengthSq",
            "distancesq" => "DistanceSq",
            "normalizesafe" => "Normalize",
            "smoothstep" => "SmoothStep",
            _ => name.Length == 0 ? name : char.ToUpperInvariant(name[0]) + name.Substring(1),
        };

        // Whether Purr's Math has `name`: the generated API declares every one of them.
        bool PurrMathHas(string name) =>
            compilation.GetTypeByMetadataName("PurrNet.Cheetah.Math")?.GetMembers(name).Length > 0;

        // Unity.Mathematics' statics of its own types that Purr has by the same name.
        static readonly HashSet<string> MathematicsStatics = new HashSet<string>
        {
            "quaternion.identity", "quaternion.AxisAngle", "quaternion.Euler", "quaternion.LookRotation",
            "float4x4.identity", "float4x4.TRS", "float4x4.Translate", "float4x4.Scale", "float4x4.PerspectiveFov", "float4x4.Ortho",
            "float3x3.identity", "float2x2.identity",
        };

        string Use(string name, string code)
        {
            helpers[name] = code;
            return name;
        }

        // ...and one that stands for C# the developer wrote, by which purrc names what it gives (LineMap):
        // `GetComponent<Collider>()`, `Collider.enabled`, `.transform.root` of what it is handed, `.` for just that, a struct's
        // field `RaycastHit.transform`
        readonly SortedDictionary<string, string> saidNames = new SortedDictionary<string, string>(StringComparer.Ordinal);

        string Use(string name, string code, string said)
        {
            Said(name, said);
            return Use(name, code);
        }

        void Said(string name, string said)
        {
            if (!saidNames.ContainsKey(name))
                saidNames[name] = string.Join(" ", said.Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries));
        }
    }
}
