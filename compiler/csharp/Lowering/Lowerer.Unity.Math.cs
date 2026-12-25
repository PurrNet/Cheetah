// Unity's math that Purr has no spelling for, each with why and what to write; and Unity's own formulas written in
// Purr, each put once into the output where it is used. The coverage test (`purr-cs --tests`, unity-math-coverage)
// goes through every public member of Unity's math types: each lowers, or is refused with a reason from here.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string Infinite = "isn't supported in simulated code. Use a large finite value like `float.MaxValue`, or a separate `bool`.";
        // What `Mathf.Infinity` and `float.PositiveInfinity` are in the simulation's code: the largest float, `float.MaxValue`
        const string LargestFloat = "3.4028235E+38";
        const string NativeCode = "isn't supported in simulated code, because its result can differ between machines.";
        const string FormatsText = "isn't supported in simulated code. Use `$\"{value}\"`, or `$\"{value.x:F2}\"` for one component.";
        const string ExactEquals = "isn't supported in simulated code. Use `a == b`, or compare each component for an exact match.";
        const string ForDrawing = "isn't supported in simulated code. Call it in a [View] method or other plain C#.";
        const string PickedByNumber = "can't use an index in simulated code. Use named components like `.x` or `.r`, or an array: `[Length(3)] public float[] parts`.";

        // `Type.Name`, every overload of the name alike.
        static readonly Dictionary<string, string> UnityMathRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Mathf.CorrelatedColorTemperatureToRGB"] = ForDrawing,
            ["Mathf.Gamma"] = ForDrawing,
            ["Mathf.GammaToLinearSpace"] = ForDrawing,
            ["Mathf.LinearToGammaSpace"] = ForDrawing,
            ["Mathf.FloatToHalf"] = "isn't supported in simulated code. Keep the float.",
            ["Mathf.HalfToFloat"] = "isn't supported in simulated code. Keep the float.",
            ["Mathf.PerlinNoise"] = NativeCode + " Use `PurrNet.Cheetah.Math.Perlin(new float2(x, y))`, which returns -1 to 1.",
            ["Mathf.PerlinNoise1D"] = NativeCode + " Use `PurrNet.Cheetah.Math.Perlin(new float2(x, 0))`, which returns -1 to 1.",

            ["Vector2.Equals"] = ExactEquals,
            ["Vector2.ToString"] = FormatsText,
            ["Vector2.positiveInfinity"] = Infinite,
            ["Vector2.negativeInfinity"] = Infinite,

            ["Vector3.Equals"] = ExactEquals,
            ["Vector3.ToString"] = FormatsText,
            ["Vector3.positiveInfinity"] = Infinite,
            ["Vector3.negativeInfinity"] = Infinite,

            ["Vector4.Equals"] = ExactEquals,
            ["Vector4.ToString"] = FormatsText,
            ["Vector4.positiveInfinity"] = Infinite,
            ["Vector4.negativeInfinity"] = Infinite,

            ["Vector2Int.ToString"] = FormatsText,
            ["Vector3Int.ToString"] = FormatsText,

            ["Quaternion.Equals"] = ExactEquals,
            ["Quaternion.ToString"] = FormatsText,

            ["Color.Equals"] = ExactEquals,
            ["Color.ToString"] = FormatsText,
            ["Color.linear"] = ForDrawing,
            ["Color.gamma"] = ForDrawing,
        };

        // `Mathf.Infinity`, `float.PositiveInfinity` and their negatives. Purr has no literal for an infinity, and
        // what game code does with one is compare: a search starts from it (`if (distance < best)`), a limit that is
        // none is given as it (`Mathf.Clamp(x, 0, Mathf.Infinity)`), a value is asked whether it is still it. The
        // largest float answers each of those as infinity does, for every number but itself. Arithmetic on the
        // constant is where the two part (`Mathf.Infinity - 1` is infinity, and the largest float less one is
        // itself), so that is refused where it is written.
        string Infinity(ExpressionSyntax at, string written, bool negative)
        {
            SyntaxNode whole = at;
            while (whole.Parent is ParenthesizedExpressionSyntax || whole.Parent is CastExpressionSyntax
                   || whole.Parent is PrefixUnaryExpressionSyntax sign && (sign.IsKind(SyntaxKind.UnaryMinusExpression) || sign.IsKind(SyntaxKind.UnaryPlusExpression)))
                whole = whole.Parent;
            bool worked = whole.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.AddExpression) || b.IsKind(SyntaxKind.SubtractExpression) || b.IsKind(SyntaxKind.MultiplyExpression)
                              || b.IsKind(SyntaxKind.DivideExpression) || b.IsKind(SyntaxKind.ModuloExpression))
                          || whole.Parent is AssignmentExpressionSyntax a && !a.IsKind(SyntaxKind.SimpleAssignmentExpression) && !a.IsKind(SyntaxKind.CoalesceAssignmentExpression);
            if (worked)
                return Refused(at, $"`{written}` is a finite number in simulated code ({(negative ? "float.MinValue" : "float.MaxValue")}). Compare with it, but don't do arithmetic on it.");
            // (`-Mathf.NegativeInfinity` would read `--3.4E+38`)
            return !negative ? LargestFloat : at.Parent is PrefixUnaryExpressionSyntax ? "(-" + LargestFloat + ")" : "-" + LargestFloat;
        }

        // Unity's SmoothDamp: the helper is Unity's own steps, handed every argument. Where the call leaves the
        // speed's limit out it is Unity's `Mathf.Infinity` (the largest float, above); where it leaves the step out,
        // Unity reads `Time.deltaTime`, which is the tick's length in what the simulation runs and the frame's in a
        // view (TimeMember), and the method is handed the clock as one that names it is (Facts.Call).
        string SmoothDamp(InvocationExpressionSyntax call, string type, string name)
        {
            var given = call.ArgumentList.Arguments;
            if (given.Any(a => a.NameColon != null))
                return Refused(call, $"`{type}.{name}` can't use argument names in simulated code. Write `{type}.{name}(current, target, ref velocity, smoothTime, maxSpeed, deltaTime)`.");
            var args = given.Select(a => Expression(a.Expression)).ToList();
            if (args.Count < 5)
                args.Add(LargestFloat);
            if (args.Count < 6)
            {
                if (code == null && !localCode)
                    return RefuseAt(call, "PCS0516", $"`{type}.{name}` needs a time step outside a method. Pass one: `{type}.{name}({string.Join(", ", given.Take(4).Select(a => a.ToString()))}, {(given.Count > 4 ? given[4].ToString() : "Mathf.Infinity")}, step)`.");
                if (code != null && code.Local && code.Match)
                    return RefuseAt(call, "PCS0516", $"`{code.Said}` runs in both simulated code and a [View], so `{type}.{name}` needs a time step. Add a `float dt` parameter and pass `Match.deltaTime` or `Time.deltaTime`.");
                bool localOnly = code == null ? localCode : code.Local && !code.Match;
                args.Add(localOnly ? "Frame.dt" : MatchClockMember(call, "deltaTime"));
            }
            return Unity("Unity" + type + name) + "(" + string.Join(", ", args) + ")";
        }

        // `rotation.eulerAngles = angles;`: the rotation made from the angles, as `Quaternion.Euler(angles)` is. Null
        // for any other assignment.
        string EulerAnglesSet(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || m.Name.Identifier.ValueText != "eulerAngles"
                || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol angles) || !IsUnity(angles.ContainingType) || angles.ContainingType.Name != "Quaternion")
                return null;
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return Refused(a, $"`eulerAngles {a.OperatorToken.Text}` isn't supported in simulated code. Keep the angles in a field, change that, then set `{m.Expression} = Quaternion.Euler(angles);`.");
            // The rotation is what is assigned (Identity.Shared)
            string rotation = Expression(m.Expression);
            Changes(m.Expression, rotation);
            return rotation + " = quaternion.Euler(" + Operand(a.Right, Expression(a.Right)) + " * 0.017453292)";
        }

        // A member of Unity's math refused: with its reason, or (a member no one decided, which the coverage test
        // fails on) with only that it isn't mapped.
        string UnityRefused(SyntaxNode at, string type, string name) =>
            Refused(at, UnityMathRefused.TryGetValue(type + "." + name, out var why) ? $"`{type}.{name}` {why}"
                : $"`{type}.{name}` has no simulated version. Use `PurrNet.Cheetah.Math` or write your own helper.");

        // Unity's formulas as Purr functions, by name, each with the ones it calls: `{T}` is the vector's Purr type
        // and `{V}` Unity's name of it, for the ones written for a vector.
        static readonly Dictionary<string, (string[] Needs, string Code)> UnityHelpers = new Dictionary<string, (string[], string)>(StringComparer.Ordinal)
        {
            ["UnityMathfSign"] = (new string[0],
                "// Unity's Mathf.Sign: 1 for zero too.\n" +
                "float UnityMathfSign(float value)\n" +
                "{\n" +
                "    return value >= 0 ? 1.0 : -1.0;\n" +
                "}\n"),
            ["UnityMathfClamp"] = (new string[0],
                "// Unity's Mathf.Clamp: min first, so a min above max gives min.\n" +
                "float UnityMathfClamp(float value, float min, float max)\n" +
                "{\n" +
                "    if (value < min) return min;\n" +
                "    if (value > max) return max;\n" +
                "    return value;\n" +
                "}\n"),
            ["UnityMathfClampInt"] = (new string[0],
                "// Unity's Mathf.Clamp of ints: min first, so a min above max gives min.\n" +
                "int UnityMathfClampInt(int value, int min, int max)\n" +
                "{\n" +
                "    if (value < min) return min;\n" +
                "    if (value > max) return max;\n" +
                "    return value;\n" +
                "}\n"),
            ["UnityMathfLerp"] = (new[] { "UnityMathfClamp" },
                "// Unity's Mathf.Lerp: t kept between 0 and 1.\n" +
                "float UnityMathfLerp(float a, float b, float t)\n" +
                "{\n" +
                "    return a + (b - a) * UnityMathfClamp(t, 0, 1);\n" +
                "}\n"),
            ["UnityMathfLerpUnclamped"] = (new string[0],
                "// Unity's Mathf.LerpUnclamped, for an `a` that is worked out: once.\n" +
                "float UnityMathfLerpUnclamped(float a, float b, float t)\n" +
                "{\n" +
                "    return a + (b - a) * t;\n" +
                "}\n"),
            ["UnityMathfInverseLerp"] = (new[] { "UnityMathfClamp" },
                "// Unity's Mathf.InverseLerp: where value is from a to b, kept between 0 and 1; 0 when a is b.\n" +
                "float UnityMathfInverseLerp(float a, float b, float value)\n" +
                "{\n" +
                "    if (a == b) return 0;\n" +
                "    return UnityMathfClamp((value - a) / (b - a), 0, 1);\n" +
                "}\n"),
            ["UnityMathfMoveTowards"] = (new[] { "UnityMathfSign" },
                "// Unity's Mathf.MoveTowards: current moved toward target by at most maxDelta.\n" +
                "float UnityMathfMoveTowards(float current, float target, float maxDelta)\n" +
                "{\n" +
                "    if (Math.Abs(target - current) <= maxDelta) return target;\n" +
                "    return current + UnityMathfSign(target - current) * maxDelta;\n" +
                "}\n"),
            ["UnityMathfRepeat"] = (new string[0],
                "// Unity's Mathf.Repeat: t wrapped into 0 to length.\n" +
                "float UnityMathfRepeat(float t, float length)\n" +
                "{\n" +
                "    var wrapped = t - Math.Floor(t / length) * length;\n" +
                "    if (wrapped < 0) return 0;\n" +
                "    if (wrapped > length) return length;\n" +
                "    return wrapped;\n" +
                "}\n"),
            ["UnityMathfApproximately"] = (new string[0],
                "// Unity's Mathf.Approximately: within a millionth of the larger, or 8 float epsilons.\n" +
                "bool UnityMathfApproximately(float a, float b)\n" +
                "{\n" +
                "    return Math.Abs(b - a) < Math.Max(0.000001 * Math.Max(Math.Abs(a), Math.Abs(b)), 1.121039E-44);\n" +
                "}\n"),
            ["UnityMathfDeltaAngle"] = (new[] { "UnityMathfRepeat" },
                "// Unity's Mathf.DeltaAngle: the shortest turn from current to target in degrees, over -180 and up to 180.\n" +
                "float UnityMathfDeltaAngle(float current, float target)\n" +
                "{\n" +
                "    var delta = UnityMathfRepeat(target - current, 360);\n" +
                "    return delta > 180 ? delta - 360 : delta;\n" +
                "}\n"),
            ["UnityMathfLerpAngle"] = (new[] { "UnityMathfDeltaAngle", "UnityMathfClamp" },
                "// Unity's Mathf.LerpAngle: from a toward b in degrees the short way around, t kept between 0 and 1.\n" +
                "float UnityMathfLerpAngle(float a, float b, float t)\n" +
                "{\n" +
                "    return a + UnityMathfDeltaAngle(a, b) * UnityMathfClamp(t, 0, 1);\n" +
                "}\n"),
            ["UnityMathfMoveTowardsAngle"] = (new[] { "UnityMathfDeltaAngle", "UnityMathfMoveTowards" },
                "// Unity's Mathf.MoveTowardsAngle: current turned toward target in degrees by at most maxDelta, the short way.\n" +
                "float UnityMathfMoveTowardsAngle(float current, float target, float maxDelta)\n" +
                "{\n" +
                "    var delta = UnityMathfDeltaAngle(current, target);\n" +
                "    if (-maxDelta < delta && delta < maxDelta) return target;\n" +
                "    return UnityMathfMoveTowards(current, current + delta, maxDelta);\n" +
                "}\n"),
            ["UnityMathfPingPong"] = (new[] { "UnityMathfRepeat" },
                "// Unity's Mathf.PingPong: t going from 0 up to length and back down.\n" +
                "float UnityMathfPingPong(float t, float length)\n" +
                "{\n" +
                "    return length - Math.Abs(UnityMathfRepeat(t, length * 2) - length);\n" +
                "}\n"),
            ["UnityMathfSmoothDamp"] = (new[] { "UnityMathfClamp" },
                "// Unity's Mathf.SmoothDamp, step for step as Unity 6000.3 on has it: current eased toward target, the speed\n" +
                "// it keeps between calls handed in and out, and never past the target. A step of nothing leaves the speed.\n" +
                "float UnityMathfSmoothDamp(float current, float target, mut float currentVelocity, float smoothTime, float maxSpeed, float deltaTime)\n" +
                "{\n" +
                "    var time = 0.0001 > smoothTime ? 0.0001 : smoothTime;\n" +
                "    var omega = 2.0 / time;\n" +
                "    var x = omega * deltaTime;\n" +
                "    var exp = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);\n" +
                "    var maxChange = maxSpeed * time;\n" +
                "    var change = UnityMathfClamp(current - target, -maxChange, maxChange);\n" +
                "    var goal = current - change;\n" +
                "    var temp = (currentVelocity + omega * change) * deltaTime;\n" +
                "    var before = currentVelocity;\n" +
                "    currentVelocity = (currentVelocity - omega * temp) * exp;\n" +
                "    mut float output = goal + (change + temp) * exp;\n" +
                "    if ((target - current > 0) == (output > target))\n" +
                "    {\n" +
                "        output = target;\n" +
                "        currentVelocity = deltaTime == 0 ? before : (output - target) / deltaTime;\n" +
                "    }\n" +
                "    return output;\n" +
                "}\n"),
            ["UnityMathfSmoothDampAngle"] = (new[] { "UnityMathfSmoothDamp", "UnityMathfDeltaAngle" },
                "// Unity's Mathf.SmoothDampAngle: SmoothDamp toward the target in degrees the short way around.\n" +
                "float UnityMathfSmoothDampAngle(float current, float target, mut float currentVelocity, float smoothTime, float maxSpeed, float deltaTime)\n" +
                "{\n" +
                "    return UnityMathfSmoothDamp(current, current + UnityMathfDeltaAngle(current, target), currentVelocity, smoothTime, maxSpeed, deltaTime);\n" +
                "}\n"),
            ["UnityVector2SmoothDamp"] = (new string[0],
                "// Unity's Vector2.SmoothDamp, step for step: as Mathf.SmoothDamp, the limit on the whole distance to the\n" +
                "// target, and stopped at the target where the step would carry it past (the two directions' dot). There a\n" +
                "// step of nothing leaves the speed, as Mathf's does: Unity's divides by it, and the speed is no number.\n" +
                "float2 UnityVector2SmoothDamp(float2 current, float2 target, mut float2 currentVelocity, float smoothTime, float maxSpeed, float deltaTime)\n" +
                "{\n" +
                "    var time = 0.0001 > smoothTime ? 0.0001 : smoothTime;\n" +
                "    var omega = 2.0 / time;\n" +
                "    var x = omega * deltaTime;\n" +
                "    var exp = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);\n" +
                "    mut float2 change = current - target;\n" +
                "    var maxChange = maxSpeed * time;\n" +
                "    var squared = change.x * change.x + change.y * change.y;\n" +
                "    if (squared > maxChange * maxChange) change = change / Math.Sqrt(squared) * maxChange;\n" +
                "    var goal = current - change;\n" +
                "    var temp = (currentVelocity + omega * change) * deltaTime;\n" +
                "    var before = currentVelocity;\n" +
                "    currentVelocity = (currentVelocity - omega * temp) * exp;\n" +
                "    var output = goal + (change + temp) * exp;\n" +
                "    var from = target - current;\n" +
                "    var past = output - target;\n" +
                "    if (from.x * past.x + from.y * past.y > 0)\n" +
                "    {\n" +
                "        currentVelocity = deltaTime == 0 ? before : (target - target) / deltaTime;\n" +
                "        return target;\n" +
                "    }\n" +
                "    return output;\n" +
                "}\n"),
            ["UnityVector3SmoothDamp"] = (new string[0],
                "// Unity's Vector3.SmoothDamp, step for step: as Mathf.SmoothDamp, the limit on the whole distance to the\n" +
                "// target, and stopped at the target where the step would carry it past (the two directions' dot). There a\n" +
                "// step of nothing leaves the speed, as Mathf's does: Unity's divides by it, and the speed is no number.\n" +
                "float3 UnityVector3SmoothDamp(float3 current, float3 target, mut float3 currentVelocity, float smoothTime, float maxSpeed, float deltaTime)\n" +
                "{\n" +
                "    var time = 0.0001 > smoothTime ? 0.0001 : smoothTime;\n" +
                "    var omega = 2.0 / time;\n" +
                "    var x = omega * deltaTime;\n" +
                "    var exp = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);\n" +
                "    mut float3 change = current - target;\n" +
                "    var maxChange = maxSpeed * time;\n" +
                "    var squared = change.x * change.x + change.y * change.y + change.z * change.z;\n" +
                "    if (squared > maxChange * maxChange) change = change / Math.Sqrt(squared) * maxChange;\n" +
                "    var goal = current - change;\n" +
                "    var temp = (currentVelocity + omega * change) * deltaTime;\n" +
                "    var before = currentVelocity;\n" +
                "    currentVelocity = (currentVelocity - omega * temp) * exp;\n" +
                "    var output = goal + (change + temp) * exp;\n" +
                "    var from = target - current;\n" +
                "    var past = output - target;\n" +
                "    if (from.x * past.x + from.y * past.y + from.z * past.z > 0)\n" +
                "    {\n" +
                "        currentVelocity = deltaTime == 0 ? before : (target - target) / deltaTime;\n" +
                "        return target;\n" +
                "    }\n" +
                "    return output;\n" +
                "}\n"),
            ["UnityMathfSmoothStep"] = (new[] { "UnityMathfClamp" },
                "// Unity's Mathf.SmoothStep: from a to b as t goes from 0 to 1, slow at both ends.\n" +
                "float UnityMathfSmoothStep(float a, float b, float t)\n" +
                "{\n" +
                "    var kept = UnityMathfClamp(t, 0, 1);\n" +
                "    var smooth = -2.0 * kept * kept * kept + 3.0 * kept * kept;\n" +
                "    return b * smooth + a * (1.0 - smooth);\n" +
                "}\n"),

            ["Unity{V}Normalized"] = (new string[0],
                "// Unity's {V}.normalized: the vector over its length, or zero when its length is 1e-5 or less.\n" +
                "{T} Unity{V}Normalized({T} value)\n" +
                "{\n" +
                "    var length = Math.Length(value);\n" +
                "    if (length > 0.00001) return value / length;\n" +
                "    return {T}(0);\n" +
                "}\n"),
            ["Unity{V}Equals"] = (new string[0],
                "// Unity's {V} ==: equal when less than 1e-5 apart.\n" +
                "bool Unity{V}Equals({T} a, {T} b)\n" +
                "{\n" +
                "    return Math.LengthSq(a - b) < 0.0000000001;\n" +
                "}\n"),
            ["Unity{V}LerpUnclamped"] = (new string[0],
                "// Unity's {V}.LerpUnclamped, for an `a` that is worked out: once.\n" +
                "{T} Unity{V}LerpUnclamped({T} a, {T} b, float t)\n" +
                "{\n" +
                "    return a + (b - a) * t;\n" +
                "}\n"),
            ["Unity{V}Angle"] = (new[] { "UnityMathfClamp" },
                "// Unity's {V}.Angle: the angle between two directions in degrees, 0 where either is too short.\n" +
                "float Unity{V}Angle({T} a, {T} b)\n" +
                "{\n" +
                "    var denominator = Math.Sqrt(Math.LengthSq(a) * Math.LengthSq(b));\n" +
                "    if (denominator < 1E-15) return 0;\n" +
                "    return Math.Acos(UnityMathfClamp(Math.Dot(a, b) / denominator, -1, 1)) * 57.29578;\n" +
                "}\n"),
            ["UnityVector2SignedAngle"] = (new[] { "UnityVector2Angle", "UnityMathfSign" },
                "// Unity's Vector2.SignedAngle: the angle from a to b in degrees, counter-clockwise positive.\n" +
                "float UnityVector2SignedAngle(float2 a, float2 b)\n" +
                "{\n" +
                "    return UnityVector2Angle(a, b) * UnityMathfSign(a.x * b.y - a.y * b.x);\n" +
                "}\n"),
            ["UnityVector3SignedAngle"] = (new[] { "UnityVector3Angle", "UnityMathfSign" },
                "// Unity's Vector3.SignedAngle: the angle from a to b in degrees, positive where the turn is about the axis.\n" +
                "float UnityVector3SignedAngle(float3 a, float3 b, float3 axis)\n" +
                "{\n" +
                "    return UnityVector3Angle(a, b) * UnityMathfSign(Math.Dot(axis, Math.Cross(a, b)));\n" +
                "}\n"),
            ["Unity{V}ClampMagnitude"] = (new string[0],
                "// Unity's {V}.ClampMagnitude: the vector, no longer than maxLength.\n" +
                "{T} Unity{V}ClampMagnitude({T} value, float maxLength)\n" +
                "{\n" +
                "    var squared = Math.LengthSq(value);\n" +
                "    if (squared > maxLength * maxLength) return value / Math.Sqrt(squared) * maxLength;\n" +
                "    return value;\n" +
                "}\n"),
            ["Unity{V}MoveTowards"] = (new string[0],
                "// Unity's {V}.MoveTowards: current moved straight toward target by at most maxDistanceDelta.\n" +
                "{T} Unity{V}MoveTowards({T} current, {T} target, float maxDistanceDelta)\n" +
                "{\n" +
                "    var toward = target - current;\n" +
                "    var squared = Math.LengthSq(toward);\n" +
                "    if (squared == 0 || maxDistanceDelta >= 0 && squared <= maxDistanceDelta * maxDistanceDelta) return target;\n" +
                "    return current + toward / Math.Sqrt(squared) * maxDistanceDelta;\n" +
                "}\n"),
            ["Unity{V}Reflect"] = (new string[0],
                "// Unity's {V}.Reflect: the direction bounced off a surface whose normal is given.\n" +
                "{T} Unity{V}Reflect({T} direction, {T} normal)\n" +
                "{\n" +
                "    return -2.0 * Math.Dot(normal, direction) * normal + direction;\n" +
                "}\n"),
            ["UnityVector2Perpendicular"] = (new string[0],
                "// Unity's Vector2.Perpendicular: the direction turned a quarter counter-clockwise.\n" +
                "float2 UnityVector2Perpendicular(float2 direction)\n" +
                "{\n" +
                "    return float2(-direction.y, direction.x);\n" +
                "}\n"),
            ["UnityVector3Project"] = (new string[0],
                "// Unity's Vector3.Project: the part of a vector along a direction, zero where the direction is.\n" +
                "float3 UnityVector3Project(float3 value, float3 normal)\n" +
                "{\n" +
                "    var squared = Math.Dot(normal, normal);\n" +
                "    if (squared < 1.401298E-45) return float3(0);\n" +
                "    return normal * Math.Dot(value, normal) / squared;\n" +
                "}\n"),
            ["UnityVector4Project"] = (new string[0],
                "// Unity's Vector4.Project: the part of a along b.\n" +
                "float4 UnityVector4Project(float4 a, float4 b)\n" +
                "{\n" +
                "    return b * (Math.Dot(a, b) / Math.Dot(b, b));\n" +
                "}\n"),
            ["UnityVector3ProjectOnPlane"] = (new string[0],
                "// Unity's Vector3.ProjectOnPlane: a vector without its part along a plane's normal.\n" +
                "float3 UnityVector3ProjectOnPlane(float3 value, float3 normal)\n" +
                "{\n" +
                "    var squared = Math.Dot(normal, normal);\n" +
                "    if (squared < 1.401298E-45) return value;\n" +
                "    return value - normal * Math.Dot(value, normal) / squared;\n" +
                "}\n"),
            ["UnityVector2IntSqrMagnitude"] = (new string[0],
                "// Unity's Vector2Int.sqrMagnitude: a whole number.\n" +
                "int UnityVector2IntSqrMagnitude(int2 value)\n" +
                "{\n" +
                "    return value.x * value.x + value.y * value.y;\n" +
                "}\n"),
            ["UnityVector3IntSqrMagnitude"] = (new string[0],
                "// Unity's Vector3Int.sqrMagnitude: a whole number.\n" +
                "int UnityVector3IntSqrMagnitude(int3 value)\n" +
                "{\n" +
                "    return value.x * value.x + value.y * value.y + value.z * value.z;\n" +
                "}\n"),

            ["UnityQuaternionEquals"] = (new string[0],
                "// Unity's Quaternion ==: the same rotation to a millionth.\n" +
                "bool UnityQuaternionEquals(quaternion a, quaternion b)\n" +
                "{\n" +
                "    return Math.Dot(a, b) > 0.999999;\n" +
                "}\n"),
            ["UnityQuaternionAngle"] = (new string[0],
                "// Unity's Quaternion.Angle: the turn from one rotation to another in degrees, 0 for the same to a millionth.\n" +
                "float UnityQuaternionAngle(quaternion a, quaternion b)\n" +
                "{\n" +
                "    var dot = Math.Min(Math.Abs(Math.Dot(a, b)), 1.0);\n" +
                "    if (dot > 0.999999) return 0;\n" +
                "    return Math.Acos(dot) * 2.0 * 57.29578;\n" +
                "}\n"),
            ["UnityQuaternionEulerAngles"] = (new[] { "UnityMathfClamp", "UnityEulerPositive" },
                "// Unity's Quaternion.eulerAngles: the angles in degrees about x, y and z that Quaternion.Euler makes the\n" +
                "// rotation from, each from 0 up to 360. Unity's own is native code, and this is its steps as its results\n" +
                "// show them: the rotation made a unit one (each part divided by the length, which is where its results say\n" +
                "// a pole begins; Math.Normalize multiplies), Unity.Mathematics' EulerZXY away from the poles, and within about\n" +
                "// a tenth of a degree of looking straight up or down no z, with y holding the whole turn about the up axis.\n" +
                "// Four zeros are no turn.\n" +
                "float3 UnityQuaternionEulerAngles(quaternion rotation)\n" +
                "{\n" +
                "    var raw = rotation.value;\n" +
                "    var squared = raw.x * raw.x + raw.y * raw.y + raw.z * raw.z + raw.w * raw.w;\n" +
                "    if (!(squared > 0)) return float3(0, 0, 0);\n" +
                "    var q = raw / Math.Sqrt(squared);\n" +
                "    var y1 = q.y * q.z * 2.0 - q.x * q.w * 2.0;\n" +
                "    mut float3 angles = float3(-Math.Asin(UnityMathfClamp(y1, -1, 1)), 2.0 * Math.Atan2(q.y, q.w), 0);\n" +
                "    if (y1 * y1 < 0.99999595)\n" +
                "    {\n" +
                "        var x1 = q.x * q.y * 2.0 + q.z * q.w * 2.0;\n" +
                "        var x2 = q.y * q.y + q.w * q.w - q.x * q.x - q.z * q.z;\n" +
                "        var z1 = q.z * q.x * 2.0 + q.y * q.w * 2.0;\n" +
                "        var z2 = q.z * q.z + q.w * q.w - q.x * q.x - q.y * q.y;\n" +
                "        angles = float3(-Math.Asin(y1), Math.Atan2(z1, z2), Math.Atan2(x1, x2));\n" +
                "    }\n" +
                "    angles = angles * 57.29578;\n" +
                "    return float3(UnityEulerPositive(angles.x), UnityEulerPositive(angles.y), UnityEulerPositive(angles.z));\n" +
                "}\n"),
            ["UnityEulerPositive"] = (new string[0],
                "// Unity's own step on each angle it gives: one a little under 0 is a turn more, one over 360 a turn less.\n" +
                "float UnityEulerPositive(float angle)\n" +
                "{\n" +
                "    if (angle < -0.005729578) return angle + 360.0;\n" +
                "    if (angle > 359.99426) return angle - 360.0;\n" +
                "    return angle;\n" +
                "}\n"),
            ["UnityRectMinMaxRect"] = (new string[0],
                "// Unity's Rect.MinMaxRect: the rect from its lower and upper corners.\n" +
                "Rect UnityRectMinMaxRect(float xmin, float ymin, float xmax, float ymax)\n" +
                "{\n" +
                "    return Rect(xmin, ymin, xmax - xmin, ymax - ymin);\n" +
                "}\n"),
            ["UnityQuaternionRotateTowards"] = (new[] { "UnityQuaternionAngle" },
                "// Unity's Quaternion.RotateTowards: one rotation turned toward another by at most maxDegreesDelta.\n" +
                "quaternion UnityQuaternionRotateTowards(quaternion current, quaternion target, float maxDegreesDelta)\n" +
                "{\n" +
                "    var angle = UnityQuaternionAngle(current, target);\n" +
                "    if (angle == 0) return target;\n" +
                "    return Math.Slerp(current, target, Math.Min(1.0, maxDegreesDelta / angle));\n" +
                "}\n"),

            ["UnityAside"] = (new string[0],
                "// A direction across another, for a turn to the opposite one, which has no axis of its own.\n" +
                "float3 UnityAside(float3 direction)\n" +
                "{\n" +
                "    if (Math.Abs(direction.z) > 0.70710678) return Math.Normalize(float3(0, -direction.z, direction.y));\n" +
                "    return Math.Normalize(float3(-direction.y, direction.x, 0));\n" +
                "}\n"),
            ["UnityVector3SlerpUnclamped"] = (new[] { "UnityAside" },
                "// Unity's Vector3.SlerpUnclamped: the direction turned from a's toward b's, the length between theirs. Straight where\n" +
                "// either has no direction or both have the same.\n" +
                "float3 UnityVector3SlerpUnclamped(float3 a, float3 b, float t)\n" +
                "{\n" +
                "    var from = Math.Length(a);\n" +
                "    var to = Math.Length(b);\n" +
                "    if (from < 0.00001 || to < 0.00001) return a + (b - a) * t;\n" +
                "    var dot = Math.Dot(a, b) / (from * to);\n" +
                "    if (dot > 0.99999) return a + (b - a) * t;\n" +
                "    var opposite = dot < -0.99999;\n" +
                "    var axis = opposite ? UnityAside(a / from) : Math.Normalize(Math.Cross(a, b));\n" +
                "    var turn = opposite ? 3.1415927 : Math.Acos(dot);\n" +
                "    return quaternion.AxisAngle(axis, turn * t) * (a / from) * (from + (to - from) * t);\n" +
                "}\n"),
            ["UnityVector3RotateTowards"] = (new[] { "UnityAside", "UnityMathfMoveTowards", "UnityVector3MoveTowards" },
                "// Unity's Vector3.RotateTowards: the direction turned toward target's by at most maxRadiansDelta, its length moved by at\n" +
                "// most maxMagnitudeDelta. As Unity's own does: a turn below zero is away from it with no end, and one between opposite\n" +
                "// directions is the whole turn given, past the target too.\n" +
                "float3 UnityVector3RotateTowards(float3 current, float3 target, float maxRadiansDelta, float maxMagnitudeDelta)\n" +
                "{\n" +
                "    var from = Math.Length(current);\n" +
                "    var to = Math.Length(target);\n" +
                "    if (from < 0.00001 || to < 0.00001) return UnityVector3MoveTowards(current, target, maxMagnitudeDelta);\n" +
                "    var dot = Math.Dot(current, target) / (from * to);\n" +
                "    if (dot > 0.99999) return UnityVector3MoveTowards(current, target, maxMagnitudeDelta);\n" +
                "    var opposite = dot < -0.99999;\n" +
                "    var axis = opposite ? UnityAside(current / from) : Math.Normalize(Math.Cross(current, target));\n" +
                "    var by = opposite ? maxRadiansDelta : Math.Min(maxRadiansDelta, Math.Acos(dot));\n" +
                "    return quaternion.AxisAngle(axis, by) * (current / from) * UnityMathfMoveTowards(from, to, maxMagnitudeDelta);\n" +
                "}\n"),
            ["UnityVector3OrthoNormalize"] = (new[] { "UnityAside" },
                "// Unity's Vector3.OrthoNormalize: both made a unit long, and tangent turned to be across normal.\n" +
                "void UnityVector3OrthoNormalize(mut float3 normal, mut float3 tangent)\n" +
                "{\n" +
                "    var length = Math.Length(normal);\n" +
                "    normal = length > 0.00001 ? normal / length : float3(1, 0, 0);\n" +
                "    var across = tangent - normal * Math.Dot(normal, tangent);\n" +
                "    var left = Math.Length(across);\n" +
                "    tangent = left > 0.00001 ? across / left : UnityAside(normal);\n" +
                "}\n"),
            ["UnityVector3OrthoNormalize3"] = (new[] { "UnityVector3OrthoNormalize" },
                "// ...and binormal turned to be across both.\n" +
                "void UnityVector3OrthoNormalize3(mut float3 normal, mut float3 tangent, mut float3 binormal)\n" +
                "{\n" +
                "    UnityVector3OrthoNormalize(normal, tangent);\n" +
                "    var across = binormal - normal * Math.Dot(normal, binormal) - tangent * Math.Dot(tangent, binormal);\n" +
                "    var left = Math.Length(across);\n" +
                "    binormal = left > 0.00001 ? across / left : Math.Cross(normal, tangent);\n" +
                "}\n"),
            ["UnityQuaternionToAngleAxis"] = (new[] { "UnityMathfClamp" },
                "// Unity's Quaternion.ToAngleAxis: the turn in degrees, from 0 to 360, and what it is about: x where there is none.\n" +
                "void UnityQuaternionToAngleAxis(quaternion rotation, out float angle, out float3 axis)\n" +
                "{\n" +
                "    var length = Math.Sqrt(Math.Dot(rotation, rotation));\n" +
                "    var w = length > 0 ? UnityMathfClamp(rotation.value.w / length, -1, 1) : 1.0;\n" +
                "    angle = Math.Acos(w) * 2.0 * 57.29578;\n" +
                "    var about = rotation.value.xyz;\n" +
                "    var wide = Math.Length(about);\n" +
                "    axis = wide > 0.00001 * length ? about / wide : float3(1, 0, 0);\n" +
                "}\n"),
            ["UnityColorHSVToRGB"] = (new[] { "UnityMathfClamp" },
                "// Unity's Color.HSVToRGB: hue once around from 0 to 1. Kept between 0 and 1 unless hdr.\n" +
                "Color UnityColorHSVToRGB(float hue, float saturation, float value, bool hdr)\n" +
                "{\n" +
                "    if (saturation == 0) return Color(value, value, value, 1);\n" +
                "    if (value == 0) return Color(0, 0, 0, 1);\n" +
                "    var sixth = int(Math.Floor(hue * 6.0));\n" +
                "    var into = hue * 6.0 - Math.Floor(hue * 6.0);\n" +
                "    var p = value * (1.0 - saturation);\n" +
                "    var q = value * (1.0 - saturation * into);\n" +
                "    var t = value * (1.0 - saturation * (1.0 - into));\n" +
                "    mut float3 made = float3(0, 0, 0);\n" +
                "    if (sixth == 0 || sixth == 6) made = float3(value, t, p);\n" +
                "    else if (sixth == 1) made = float3(q, value, p);\n" +
                "    else if (sixth == 2) made = float3(p, value, t);\n" +
                "    else if (sixth == 3) made = float3(p, q, value);\n" +
                "    else if (sixth == 4) made = float3(t, p, value);\n" +
                "    else if (sixth == 5 || sixth == -1) made = float3(value, p, q);\n" +
                "    if (!hdr) made = float3(UnityMathfClamp(made.x, 0, 1), UnityMathfClamp(made.y, 0, 1), UnityMathfClamp(made.z, 0, 1));\n" +
                "    return Color(made.x, made.y, made.z, 1);\n" +
                "}\n"),
            ["UnityColorRGBToHSV"] = (new string[0],
                "// Unity's Color.RGBToHSV: the hue from 0 to 1, 0 where the color is a gray.\n" +
                "void UnityColorRGBToHSV(Color color, out float hue, out float saturation, out float value)\n" +
                "{\n" +
                "    var most = Math.Max(color.r, Math.Max(color.g, color.b));\n" +
                "    var apart = most - Math.Min(color.r, Math.Min(color.g, color.b));\n" +
                "    value = most;\n" +
                "    saturation = most != 0 ? apart / most : 0.0;\n" +
                "    if (most == 0 || apart == 0)\n" +
                "    {\n" +
                "        hue = 0;\n" +
                "        return;\n" +
                "    }\n" +
                "    var around = color.b > color.g && color.b > color.r ? 4.0 + (color.r - color.g) / apart\n" +
                "        : color.g > color.r ? 2.0 + (color.b - color.r) / apart\n" +
                "        : (color.g - color.b) / apart;\n" +
                "    hue = around < 0 ? around / 6.0 + 1.0 : around / 6.0;\n" +
                "}\n"),
            ["UnityMathfNextPowerOfTwo"] = (new string[0],
                "// Unity's Mathf.NextPowerOfTwo: the value itself where it is one.\n" +
                "int UnityMathfNextPowerOfTwo(int value)\n" +
                "{\n" +
                "    mut int bits = value - 1;\n" +
                "    bits |= bits >> 16;\n" +
                "    bits |= bits >> 8;\n" +
                "    bits |= bits >> 4;\n" +
                "    bits |= bits >> 2;\n" +
                "    bits |= bits >> 1;\n" +
                "    return bits + 1;\n" +
                "}\n"),
            ["UnityMathfClosestPowerOfTwo"] = (new[] { "UnityMathfNextPowerOfTwo" },
                "// Unity's Mathf.ClosestPowerOfTwo: the larger where two are as close.\n" +
                "int UnityMathfClosestPowerOfTwo(int value)\n" +
                "{\n" +
                "    var next = UnityMathfNextPowerOfTwo(value);\n" +
                "    var before = next >> 1;\n" +
                "    return value - before < next - value ? before : next;\n" +
                "}\n"),
            ["UnityMathfIsPowerOfTwo"] = (new string[0],
                "// Unity's Mathf.IsPowerOfTwo: 0 is one too.\n" +
                "bool UnityMathfIsPowerOfTwo(int value)\n" +
                "{\n" +
                "    return (value & (value - 1)) == 0;\n" +
                "}\n"),
            ["UnityColorEquals"] = (new string[0],
                "// Unity's Color ==: equal when less than 1e-5 apart, its four numbers as a vector's.\n" +
                "bool UnityColorEquals(Color a, Color b)\n" +
                "{\n" +
                "    var apart = a - b;\n" +
                "    return apart.r * apart.r + apart.g * apart.g + apart.b * apart.b + apart.a * apart.a < 0.0000000001;\n" +
                "}\n"),
            ["UnityColorLerpUnclamped"] = (new string[0],
                "// Unity's Color.LerpUnclamped, for an `a` that is worked out: once.\n" +
                "Color UnityColorLerpUnclamped(Color a, Color b, float t)\n" +
                "{\n" +
                "    return a + (b - a) * t;\n" +
                "}\n"),
            ["UnityColorGrayscale"] = (new string[0],
                "// Unity's Color.grayscale: how bright the color looks.\n" +
                "float UnityColorGrayscale(Color color)\n" +
                "{\n" +
                "    return 0.299 * color.r + 0.587 * color.g + 0.114 * color.b;\n" +
                "}\n"),
            ["UnityVector4OfColor"] = (new string[0],
                "// Unity's Color as a Vector4: red, green, blue and alpha as x, y, z and w.\n" +
                "float4 UnityVector4OfColor(Color color)\n" +
                "{\n" +
                "    return float4(color.r, color.g, color.b, color.a);\n" +
                "}\n"),
            ["UnityColorOfVector4"] = (new string[0],
                "// Unity's Vector4 as a Color: x, y, z and w as red, green, blue and alpha.\n" +
                "Color UnityColorOfVector4(float4 vector)\n" +
                "{\n" +
                "    return Color(vector.x, vector.y, vector.z, vector.w);\n" +
                "}\n"),
            ["UnityColorMaxComponent"] = (new string[0],
                "// Unity's Color.maxColorComponent: the largest of red, green and blue.\n" +
                "float UnityColorMaxComponent(Color color)\n" +
                "{\n" +
                "    return Math.Max(Math.Max(color.r, color.g), color.b);\n" +
                "}\n"),
        };

        // A value of one of Unity's vector types where another is taken, as Unity's own conversions make it
        // (`Vector3 at = velocity2;`, `(Vector2)transform.position`, a Vector3 argument given a Vector2): the parts
        // past the smaller one's are dropped, or are zero; a whole-number vector becomes a float one; a Color and a
        // Vector4 are each other's four numbers. Null where the two are one Purr type, or no conversion of Unity's.
        string UnityConverted(string text, ITypeSymbol from, ITypeSymbol to)
        {
            string a = PurrVector(from), b = PurrVector(to);
            if (a == null || b == null || a == b)
                return null;
            switch (a + " to " + b)
            {
                case "float2 to float3": return "float3(" + text + ", 0)";
                case "float2 to float4": return "float4(" + text + ", 0, 0)";
                case "float3 to float4": return "float4(" + text + ", 0)";
                case "int2 to int3": return "int3(" + text + ", 0)";
                case "float3 to float2": case "float4 to float2": case "int3 to int2": return Primary(text) + ".xy";
                case "float4 to float3": return Primary(text) + ".xyz";
                case "int2 to float2": return "float2(" + text + ")";
                case "int3 to float3": return "float3(" + text + ")";
                case "Color to float4": return Unity("UnityVector4OfColor") + "(" + text + ")";
                case "float4 to Color": return Unity("UnityColorOfVector4") + "(" + text + ")";
            }
            return null;
        }

        // The Purr type of one of Unity's or Unity.Mathematics' vectors, or of a Color.
        static string PurrVector(ITypeSymbol type)
        {
            if (!(type is INamedTypeSymbol named))
                return null;
            string name = IsUnity(named) && UnityTypes.TryGetValue(named.Name, out var unity) ? unity : IsMathematics(named) ? named.Name : null;
            return name == "float2" || name == "float3" || name == "float4" || name == "int2" || name == "int3" || name == "Color" ? name : null;
        }

        // Lowered text as what a `.member` is taken of: in parentheses unless it is one name, member, call or
        // parenthesized whole already (told from the text, since a call may lower to an operator's two sides).
        static string Primary(string text)
        {
            int depth = 0;
            bool whole = text.Length > 0 && (char.IsLetter(text[0]) || text[0] == '_' || text[0] == '(');
            for (int i = 0; whole && i < text.Length; i++)
            {
                char c = text[i];
                if (c == '(' || c == '[' || c == '{')
                    depth++;
                else if (c == ')' || c == ']' || c == '}')
                    depth--;
                else if (depth == 0 && !(char.IsLetterOrDigit(c) || c == '_' || c == '.' || c == '<' || c == '>'))
                    whole = false;
            }
            return whole ? text : "(" + text + ")";
        }

        // The helper of that name, written into the output with the ones it calls: its name, to call it by.
        string Unity(string name)
        {
            if (helpers.ContainsKey(name))
                return name;
            // One written for a vector type, by its whole name: UnityVector3Angle is `Unity{V}Angle` for Vector3
            if (!UnityHelpers.ContainsKey(name) && VectorOf(name) is string vector)
                return Unity("{V}" + name.Substring(5 + vector.Length), vector);
            var (needs, code) = UnityHelpers[name];
            helpers[name] = code;
            foreach (var need in needs)
                Unity(need);
            return name;
        }

        static readonly string[] FloatVectors = { "Vector2", "Vector3", "Vector4" };

        static string VectorOf(string helper) =>
            FloatVectors.FirstOrDefault(v => helper.StartsWith("Unity" + v, StringComparison.Ordinal) && UnityHelpers.ContainsKey("Unity{V}" + helper.Substring(5 + v.Length)));

        // Every helper names the helpers its code calls, and each of those is one: a helper that called one it doesn't
        // name would be missing from an output that used nothing else of Unity's. Empty where the table is whole.
        public static IReadOnlyList<string> UnityHelperProblems()
        {
            var problems = new List<string>();
            foreach (var pair in UnityHelpers)
            {
                foreach (var vector in pair.Key.Contains("{V}") ? FloatVectors : new[] { "" })
                {
                    string name = pair.Key.Replace("{V}", vector), code = pair.Value.Code.Replace("{V}", vector);
                    foreach (System.Text.RegularExpressions.Match called in System.Text.RegularExpressions.Regex.Matches(code, @"\bUnity[A-Za-z0-9]+(?=\()"))
                    {
                        if (called.Value != name && !pair.Value.Needs.Contains(called.Value))
                            problems.Add($"the helper {name} calls {called.Value} and doesn't name it among the ones it needs");
                    }
                    foreach (var need in pair.Value.Needs.Where(n => !UnityHelpers.ContainsKey(n) && VectorOf(n) == null))
                        problems.Add($"the helper {name} needs {need}, which is no helper");
                    if (!code.Contains(" " + name + "("))
                        problems.Add($"the helper {name}'s code declares no function of that name");
                }
            }
            return problems;
        }

        // ...and one written for a vector type: `Unity("{V}Angle", "Vector3")` is UnityVector3Angle.
        string Unity(string what, string vector)
        {
            string name = "Unity" + what.Replace("{V}", vector);
            if (helpers.ContainsKey(name))
                return name;
            var (needs, code) = UnityHelpers["Unity" + what];
            helpers[name] = code.Replace("{V}", vector).Replace("{T}", UnityTypes[vector]);
            foreach (var need in needs)
                Unity(need);
            return name;
        }

        string UnityNormalized(string vector) => Unity("{V}Normalized", vector);

        string UnityVectorEquals(string vector) => Unity("{V}Equals", vector);

        // Whether an expression written twice could give two results, or cost twice: it calls something, changes
        // something, or reads a property (Unity's `Random.value` is a roll each time) or another entity's component
        // (a lookup each time). Fields, locals, numbers and arithmetic on them are the same written twice.
        bool RepeatsWork(ExpressionSyntax e) =>
            e.DescendantNodesAndSelf().Any(n => n is InvocationExpressionSyntax || n is AssignmentExpressionSyntax || n is PostfixUnaryExpressionSyntax
                || n is PrefixUnaryExpressionSyntax prefix && (prefix.OperatorToken.Text == "++" || prefix.OperatorToken.Text == "--")
                || (n is IdentifierNameSyntax || n is MemberAccessExpressionSyntax) && model.GetSymbolInfo(n).Symbol is ISymbol named
                    && (named is IPropertySymbol || named is IFieldSymbol && n is MemberAccessExpressionSyntax of && !(of.Expression is ThisExpressionSyntax) && IsIdentity(named.ContainingType)));
    }
}
