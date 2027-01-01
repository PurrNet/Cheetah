// Unity's AnimationCurve and Gradient in the simulation's code.
// Each is a value of the simulation's, a struct of its keys as Unity keeps them: in a field of a
// simulated class, of a ScriptableObject's row or of a struct of the game's, the bake writes the keys the Inspector
// set (the shapes below say which of Unity's keys each field reads), and `Evaluate` is worked out by the simulation's
// own math, written here, so every machine gets the same bits. A curve's or a gradient's keys never change in the
// match (PCS0567); what the simulation doesn't read of them is PCS0568.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Unity's AnimationCurve or Gradient: a value of the simulation's, no object of Unity's (IsUnityOwn)
        static bool IsCurveValue(INamedTypeSymbol type) => type != null && IsUnity(type) && (type.Name == "AnimationCurve" || type.Name == "Gradient");

        static bool IsCurveType(ITypeSymbol type, string name) => type is INamedTypeSymbol named && IsUnity(named) && named.Name == name;

        // The Purr type of a curve, a key of one, or a gradient; null for any other of Unity's types
        string CurveTypeName(INamedTypeSymbol type)
        {
            switch (type.Name)
            {
                case "AnimationCurve": return UnityCurveType();
                case "Keyframe": return UnityKeyframeType();
                case "Gradient": return UnityGradientType();
            }
            return null;
        }

        // ---- Reads, calls and new values ----

        string CurveMember(ExpressionSyntax m, ISymbol symbol, string bound)
        {
            var type = symbol.ContainingType;
            if (!(IsCurveValue(type) || IsCurveType(type, "Keyframe") || IsCurveType(type, "GradientColorKey") || IsCurveType(type, "GradientAlphaKey")))
                return null;
            string receiver() => bound ?? Expression(((MemberAccessExpressionSyntax)m).Expression);
            bool written = m.Parent is AssignmentExpressionSyntax set && set.Left == m || m.Parent is PostfixUnaryExpressionSyntax || m.Parent is PrefixUnaryExpressionSyntax p && (p.IsKind(SyntaxKind.PreIncrementExpression) || p.IsKind(SyntaxKind.PreDecrementExpression));
            if (type.Name == "AnimationCurve")
            {
                if (written)
                    return CurveChanged(m, $"`{symbol.Name}` set");
                switch (symbol.Name)
                {
                    case "length": return Primary(receiver()) + ".keys.count";
                    // (Unity's `keys` is a copy, so a key set through it changes nothing; the simulation's would change
                    // the curve)
                    case "keys": return Through(m) ? CurveChanged(m, "A key set through `keys`") : CopiedWhereKept(Primary(receiver()) + ".keys", m);
                }
                return CurveUnread(m, $"`AnimationCurve.{symbol.Name}` can't be read in simulated code. Store what you need in a field, like `public bool loops;`.");
            }
            if (type.Name == "Keyframe")
            {
                switch (symbol.Name)
                {
                    case "time": case "value": case "inWeight": case "outWeight": return Primary(receiver()) + "." + symbol.Name;
                    case "inTangent": return Primary(receiver()) + ".inSlope";
                    case "outTangent": return Primary(receiver()) + ".outSlope";
                }
                return CurveUnread(m, $"`Keyframe.{symbol.Name}` can't be used in simulated code. Use `time`, `value`, `inTangent`, `outTangent`, `inWeight` or `outWeight`.");
            }
            if (type.Name == "Gradient" && written)
                return CurveChanged(m, $"`{symbol.Name}` set");
            return CurveUnread(m, $"`{type.Name}.{symbol.Name}` can't be read in simulated code. Use the gradient's `Evaluate(time)`, or store what you need in a field, like `public Color start;`.");
        }

        string CurveCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var type = method.ContainingType;
            if (!IsCurveValue(type))
                return null;
            var args = call.ArgumentList.Arguments;
            string self() => Expression(((MemberAccessExpressionSyntax)call.Expression).Expression);
            if (type.Name == "Gradient")
                return method.Name == "Evaluate" && args.Count == 1 ? UnityGradientEvaluate() + "(" + self() + ", " + Expression(args[0].Expression) + ")" : CurveChanged(call, $"`{method.Name}`");
            switch (method.Name)
            {
                case "Evaluate" when args.Count == 1:
                    return UnityCurveEvaluate() + "(" + self() + ", " + Expression(args[0].Expression) + ")";
                case "Linear" when args.Count == 4:
                    return CurveMade(args, true) ?? UnityCurveFactory("UnityCurveLinear") + "(" + string.Join(", ", args.Select(a => Expression(a.Expression))) + ")";
                case "EaseInOut" when args.Count == 4:
                    return CurveMade(args, false) ?? UnityCurveFactory("UnityCurveEaseInOut") + "(" + string.Join(", ", args.Select(a => Expression(a.Expression))) + ")";
                case "Constant" when args.Count == 3:
                {
                    // Unity's Constant is its Linear from the value to the same value
                    var linear = new[] { args[0], args[2], args[1], args[2] };
                    return CurveMade(linear, true) ?? UnityCurveFactory("UnityCurveLinear") + "(" + string.Join(", ", linear.Select(a => Expression(a.Expression))) + ")";
                }
            }
            return CurveChanged(call, $"`{method.Name}`");
        }

        string CurveCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!(IsCurveValue(type) || IsCurveType(type, "Keyframe") || IsCurveType(type, "GradientColorKey") || IsCurveType(type, "GradientAlphaKey")))
                return null;
            var args = creation.ArgumentList?.Arguments ?? default;
            bool initialized = creation.Initializer != null && creation.Initializer.Expressions.Count > 0;
            if (initialized && type.Name != "Keyframe")
                return CurveUnread(creation.Initializer, $"`new {type.Name} {{ ... }}` isn't supported in simulated code. " + (type.Name == "AnimationCurve"
                    ? "Use `new AnimationCurve(keys)`, and set Pre Infinity and Post Infinity in the Inspector."
                    : "Set the gradient's keys and mode in the Inspector."));
            switch (type.Name)
            {
                case "Keyframe" when args.Count == 2 || args.Count == 4 || args.Count == 0:
                    return initialized || args.Count == 0 ? KeySet(creation, args) : Key(args.Select(a => Expression(a.Expression)).ToList());
                case "Keyframe":
                    return CurveUnread(creation, "A `Keyframe` can't be created with weights in simulated code. Use `new Keyframe(time, value, inTangent, outTangent)`, or set weights in the Curve Editor.");
                case "AnimationCurve" when args.Count == 0:
                    return UnityCurveType() + " { }";
                case "AnimationCurve" when args.Count == 1 && model.GetTypeInfo(args[0].Expression).Type is IArrayTypeSymbol:
                    return UnityCurveFactory("UnityCurveOf") + "(" + Expression(args[0].Expression) + ")";
                case "AnimationCurve":
                {
                    // Keys each made of numbers as written are sorted here, as Unity sorts them, into a value that is
                    // a constant (a field's default); any other key, as the curve is made
                    var keys = args.Select(a => ConstantKey(a.Expression)).ToList();
                    if (keys.All(k => k != null))
                        return UnityCurveType() + " { keys = [" + string.Join(", ", keys.Select((k, i) => (k, i)).OrderBy(p => p.k.Value.time).ThenBy(p => p.i).Select(p => Key(p.k.Value.parts))) + "] }";
                    return UnityCurveFactory("UnityCurveOf") + "([" + string.Join(", ", args.Select(a => Expression(a.Expression))) + "])";
                }
                case "Gradient" when args.Count == 0:
                    return UnityGradientType() + " { }";
            }
            return CurveUnread(creation, $"`new {type.Name}(...)` isn't supported in simulated code. Set the gradient in the Inspector and read it with `Evaluate(time)`.");
        }

        // `curve[i]`: a key of the curve
        bool IsCurveIndexed(ElementAccessExpressionSyntax el) => IsCurveType(model.GetTypeInfo(el.Expression).Type, "AnimationCurve");

        string CurveElement(ElementAccessExpressionSyntax el) =>
            Primary(Expression(el.Expression)) + ".keys[" + string.Join(", ", el.ArgumentList.Arguments.Select(a => Expression(a.Expression))) + "]";

        // A key as Purr writes it, of its time, value and tangents where it has them
        string Key(IReadOnlyList<string> parts) =>
            UnityKeyframeType() + " { time = " + parts[0] + ", value = " + parts[1] + (parts.Count > 2 ? ", inSlope = " + parts[2] + ", outSlope = " + parts[3] : "") + " }";

        // `new Keyframe(...)` of numbers as written: its time, to sort by, and its parts as Purr writes them
        (float time, List<string> parts)? ConstantKey(ExpressionSyntax e)
        {
            if (!(Strip(e) is BaseObjectCreationExpressionSyntax made) || !IsCurveType(model.GetTypeInfo(made).Type, "Keyframe")
                || !(made.ArgumentList?.Arguments.Count is int n && (n == 2 || n == 4)) || made.Initializer != null)
                return null;
            var numbers = made.ArgumentList.Arguments.Select(a => ConstantFloat(a.Expression)).ToList();
            if (numbers.Any(v => v == null))
                return null;
            return (numbers[0].Value, made.ArgumentList.Arguments.Select(a => Expression(a.Expression)).ToList());
        }

        float? ConstantFloat(ExpressionSyntax e) =>
            model.GetConstantValue(e) is { HasValue: true } v && (v.Value is float || v.Value is double || v.Value is int || v.Value is long)
                ? (float?)Convert.ToSingle(v.Value, CultureInfo.InvariantCulture) : null;

        // Linear's or EaseInOut's curve where each argument is a number as written: its keys worked out here, in
        // floats as the helper would (the slope is `(valueEnd - valueStart) / (timeEnd - timeStart)`, two roundings),
        // so a field's default is a constant. Null where an argument is worked out as the game runs.
        string CurveMade(IReadOnlyList<ArgumentSyntax> args, bool linear)
        {
            var n = args.Select(a => ConstantFloat(a.Expression)).ToList();
            if (n.Any(v => v == null))
                return null;
            float timeStart = n[0].Value, valueStart = n[1].Value, timeEnd = n[2].Value, valueEnd = n[3].Value;
            string number(float f) => Number(f, true);
            if (timeStart == timeEnd)
                return UnityCurveType() + " { keys = [" + Key(new[] { number(timeStart), number(valueStart) }) + "] }";
            float valueGone = valueEnd - valueStart, timeGone = timeEnd - timeStart;
            float tangent = linear ? valueGone / timeGone : 0;
            return UnityCurveType() + " { keys = [" + Key(new[] { number(timeStart), number(valueStart), "0", number(tangent) }) + ", "
                + Key(new[] { number(timeEnd), number(valueEnd), number(tangent), "0" }) + "] }";
        }

        // Whether what is read is written through: a part of it, or an element of a part, set or stepped
        static bool Through(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ElementAccessExpressionSyntax el && el.Expression == at || at.Parent is MemberAccessExpressionSyntax part && part.Expression == at)
                at = at.Parent;
            return at != e && (at.Parent is AssignmentExpressionSyntax set && set.Left == at || at.Parent is PostfixUnaryExpressionSyntax
                || at.Parent is PrefixUnaryExpressionSyntax p && (p.IsKind(SyntaxKind.PreIncrementExpression) || p.IsKind(SyntaxKind.PreDecrementExpression))
                || at.Parent is ArgumentSyntax argument && !argument.RefKindKeyword.IsKind(SyntaxKind.None));
        }

        // `steerBySpeed = ...` in a simulated class's code: its curve is the Inspector's, which plain C# reads too
        // (the weaver: the object Unity made of the keys is the match's), so no code of the match sets it
        string CurveFieldSet(AssignmentExpressionSyntax a)
        {
            if (!(model.GetSymbolInfo(a.Left).Symbol is ISymbol field) || !(field is IFieldSymbol || field is IPropertySymbol) || field.IsStatic
                || !(field.ContainingType is INamedTypeSymbol owner && IsIdentity(owner)))
                return null;
            var type = (field as IFieldSymbol)?.Type ?? ((IPropertySymbol)field).Type;
            return IsCurveValue(type as INamedTypeSymbol) ? CurveChanged(a, $"Setting `{field.Name}`") : null;
        }

        string CurveChanged(SyntaxNode at, string what) =>
            RefuseAt(at, "PCS0567", $"{what} isn't allowed: curves and gradients can't change during a match. Make a second one in the Inspector and choose: `(boosted ? boostCurve : speedCurve).Evaluate(t)`.");

        string CurveUnread(SyntaxNode at, string message) => RefuseAt(at, "PCS0568", message);

        // `new Keyframe { time = 1, value = 2 }`, after its constructor's parts where it has any: a key of the parts set,
        // by the simulation's names (a tangent is a slope), the others 0. A weight is the Curve Editor's (PCS0568).
        string KeySet(BaseObjectCreationExpressionSyntax creation, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            var parts = new List<KeyValuePair<string, string>>();
            void set(string name, string value)
            {
                parts.RemoveAll(p => p.Key == name);
                parts.Add(new KeyValuePair<string, string>(name, value));
            }
            string[] made = { "time", "value", "inSlope", "outSlope" };
            for (int i = 0; i < args.Count; i++)
                set(made[i], Expression(args[i].Expression));
            foreach (var each in creation.Initializer?.Expressions ?? default)
            {
                if (!(each is AssignmentExpressionSyntax a) || !(a.Left is IdentifierNameSyntax name))
                    continue;
                switch (name.Identifier.ValueText)
                {
                    case "time": case "value": set(name.Identifier.ValueText, Expression(a.Right)); break;
                    case "inTangent": set("inSlope", Expression(a.Right)); break;
                    case "outTangent": set("outSlope", Expression(a.Right)); break;
                    default:
                        return CurveUnread(a, $"`{name.Identifier.ValueText}` can't be set in simulated code. Set `time`, `value`, `inTangent` and `outTangent`, or set weights in the Curve Editor.");
                }
            }
            return UnityKeyframeType() + (parts.Count == 0 ? " { }" : " { " + string.Join(", ", parts.Select(p => p.Key + " = " + p.Value)) + " }");
        }

        // ---- What the bake reads: each field's Unity key ----

        // The shape of a curve, a key or a gradient, as Unity saves it; null for any other type
        int? CurveShape(ITypeSymbol type, List<Shape> shapes)
        {
            if (!(type is INamedTypeSymbol named) || !IsUnity(named))
                return null;
            int number(string purr) => AddShape(new Shape { Form = "number", Type = purr }, shapes);
            int key() => AddStruct(UnityKeyframeType(), shapes,
                ("time", "time", number("float")), ("value", "value", number("float")), ("inSlope", "inSlope", number("float")), ("outSlope", "outSlope", number("float")),
                ("weightedMode", "weightedMode", number("int")), ("inWeight", "inWeight", number("float")), ("outWeight", "outWeight", number("float")));
            switch (named.Name)
            {
                case "Keyframe":
                    return key();
                case "AnimationCurve":
                {
                    int keys = AddShape(new Shape { Form = "list", Type = "List<" + UnityKeyframeType() + ">", Element = key() }, shapes);
                    return AddStruct(UnityCurveType(), shapes, ("keys", "m_Curve", keys), ("before", "m_PreInfinity", number("int")), ("after", "m_PostInfinity", number("int")));
                }
                case "Gradient":
                {
                    // (as ShapeOf has a Color: the same shape)
                    int color = AddShape(new Shape { Form = "color", Type = "Color", Cs = "UnityEngine.Color" }, shapes);
                    var fields = new List<(string, string, int)>();
                    for (int i = 0; i < 8; i++)
                        fields.Add(("key" + i, "key" + i, color));
                    for (int i = 0; i < 8; i++)
                        fields.Add(("ctime" + i, "ctime" + i, number("int")));
                    for (int i = 0; i < 8; i++)
                        fields.Add(("atime" + i, "atime" + i, number("int")));
                    fields.Add(("mode", "m_Mode", number("int")));
                    fields.Add(("colors", "m_NumColorKeys", number("int")));
                    fields.Add(("alphas", "m_NumAlphaKeys", number("int")));
                    return AddStruct(UnityGradientType(), shapes, fields.ToArray());
                }
            }
            return null;
        }

        static int AddShape(Shape shape, List<Shape> shapes)
        {
            int found = shapes.FindIndex(s => s.Form == shape.Form && s.Type == shape.Type && s.Cs == shape.Cs && s.Of == shape.Of && s.Element == shape.Element);
            if (found >= 0)
                return found;
            shapes.Add(shape);
            return shapes.Count - 1;
        }

        static int AddStruct(string purr, List<Shape> shapes, params (string name, string key, int shape)[] fields)
        {
            int found = shapes.FindIndex(s => s.Form == "struct" && s.Type == purr);
            if (found >= 0)
                return found;
            var shape = new Shape
            {
                Form = "struct", Type = purr,
                Fields = fields.Select(f => new KeyValuePair<string, int>(f.name, f.shape)).ToList(),
                Keys = fields.Select(f => f.key).ToList(),
                Formerly = fields.Select(_ => new List<string>()).ToList(),
            };
            shapes.Add(shape);
            return shapes.Count - 1;
        }

        // ---- The simulation's own: the types and Evaluate, written once into the game ----

        string UnityKeyframeType() => Use("UnityKeyframe",
            "// Unity's Keyframe: a key of an AnimationCurve, its tangents as slopes (value per unit of the curve's time),\n" +
            "// and their weights where its weightedMode says (1 the in tangent's, 2 the out's, 3 both). A slope Unity saved as\n" +
            "// Infinity (a stepped key) is the largest float, as Mathf.Infinity is in the simulation's code.\n" +
            "struct UnityKeyframe\n" +
            "{\n" +
            "    float time;\n" +
            "    float value;\n" +
            "    float inSlope;\n" +
            "    float outSlope;\n" +
            "    int weightedMode;\n" +
            "    float inWeight;\n" +
            "    float outWeight;\n" +
            "}\n");

        string UnityCurveType()
        {
            UnityKeyframeType();
            return Use("UnityAnimationCurve",
                "// Unity's AnimationCurve: its keys in the order of their times, and what it gives before the first key and\n" +
                "// after the last, as Unity numbers them: 0 back and forth over the keys, 1 over them again, 2 the end key's value.\n" +
                "struct UnityAnimationCurve\n" +
                "{\n" +
                "    List<UnityKeyframe> keys;\n" +
                "    int before = 2;\n" +
                "    int after = 2;\n" +
                "}\n");
        }

        string UnityCurveEvaluate()
        {
            UnityCurveType();
            Unity("UnityMathfPingPong");
            Use("UnityCurveBezier",
                "// A cubic Bezier curve's value at u (0 to 1) of its four points.\n" +
                "float UnityCurveBezier(float p0, float p1, float p2, float p3, float u)\n" +
                "{\n" +
                "    var v = 1 - u;\n" +
                "    return v * v * v * p0 + 3.0 * v * v * u * p1 + 3.0 * v * u * u * p2 + u * u * u * p3;\n" +
                "}\n");
            Use("UnityCurveBetween",
                "// An AnimationCurve's value at `time` between two of its keys, as Unity works it out: a stepped key (a slope of\n" +
                "// infinity on either side) holds its value to the next; else the cubic of their values and slopes (Hermite's),\n" +
                "// written as Unity's runtime writes it, a polynomial in the time since the first key; or, where a weight of\n" +
                "// theirs is said, Unity's Bezier curve of those weights (an unweighted side's is a third), whose parameter for\n" +
                "// `time` is found by halving, to a float's precision, where Unity solves the cubic.\n" +
                "float UnityCurveBetween(UnityKeyframe from, UnityKeyframe to, float time)\n" +
                "{\n" +
                "    if (Math.Abs(from.outSlope) >= 3.4028235E+38 || Math.Abs(to.inSlope) >= 3.4028235E+38) return from.value;\n" +
                "    if ((from.weightedMode & 2) != 0 || (to.weightedMode & 1) != 0)\n" +
                "    {\n" +
                "        var span = to.time - from.time;\n" +
                "        if (span <= 0) return from.value;\n" +
                "        var x = (time - from.time) / span;\n" +
                "        var w1 = (from.weightedMode & 2) != 0 ? from.outWeight : 0.33333334;\n" +
                "        var w2 = (to.weightedMode & 1) != 0 ? to.inWeight : 0.33333334;\n" +
                "        mut float low = 0;\n" +
                "        mut float high = 1;\n" +
                "        for (int i = 0; i < 24; i++)\n" +
                "        {\n" +
                "            var middle = (low + high) * 0.5;\n" +
                "            if (UnityCurveBezier(0, w1, 1 - w2, 1, middle) < x) low = middle;\n" +
                "            else high = middle;\n" +
                "        }\n" +
                "        return UnityCurveBezier(from.value, from.value + w1 * from.outSlope * span, to.value - w2 * to.inSlope * span, to.value, (low + high) * 0.5);\n" +
                "    }\n" +
                "    var dx = Math.Max(to.time - from.time, 0.0001);\n" +
                "    var dy = to.value - from.value;\n" +
                "    var length = 1 / (dx * dx);\n" +
                "    var d1 = from.outSlope * dx;\n" +
                "    var d2 = to.inSlope * dx;\n" +
                "    var cubed = (d1 + d2 - dy - dy) * length / dx;\n" +
                "    var squared = (dy + dy + dy - d1 - d1 - d2) * length;\n" +
                "    var t = time - from.time;\n" +
                "    return t * (t * (t * cubed + squared) + from.outSlope) + from.value;\n" +
                "}\n");
            return Use("UnityCurveEvaluate",
                "// Unity's AnimationCurve.Evaluate, by the simulation's own math: no key gives 0 and one its value; a time\n" +
                "// before the first key, or at the last or after it, is the end key's value, or brought in over the keys again\n" +
                "// or back and forth as the curve's end says (so a curve that loops is its first key's value at its last key's\n" +
                "// time, as Unity's); then the value between the last key at or before it, found by halving, and the next; at\n" +
                "// the last key's time, that key's value, as Unity's (which takes the last key for both).\n" +
                "float UnityCurveEvaluate(UnityAnimationCurve curve, float time)\n" +
                "{\n" +
                "    var n = curve.keys.count;\n" +
                "    if (n == 0) return 0;\n" +
                "    if (n == 1) return curve.keys[0].value;\n" +
                "    var first = curve.keys[0].time;\n" +
                "    var last = curve.keys[n - 1].time;\n" +
                "    mut float t = time;\n" +
                "    if (t < first || t >= last)\n" +
                "    {\n" +
                "        var end = t < first ? curve.before : curve.after;\n" +
                "        if ((end != 0 && end != 1) || last <= first) return t < first ? curve.keys[0].value : curve.keys[n - 1].value;\n" +
                "        t = (end == 0 ? UnityMathfPingPong(t - first, last - first) : UnityMathfRepeat(t - first, last - first)) + first;\n" +
                "    }\n" +
                "    mut int low = 0;\n" +
                "    mut int high = n - 1;\n" +
                "    while (low < high)\n" +
                "    {\n" +
                "        var middle = (low + high + 1) / 2;\n" +
                "        if (curve.keys[middle].time <= t) low = middle;\n" +
                "        else high = middle - 1;\n" +
                "    }\n" +
                "    if (low == n - 1) return curve.keys[low].value;\n" +
                "    return UnityCurveBetween(curve.keys[low], curve.keys[low + 1], t);\n" +
                "}\n");
        }

        // Linear's, EaseInOut's and a curve of keys handed in, made as the game runs (CurveMade has the ones of numbers
        // as written)
        string UnityCurveFactory(string name)
        {
            UnityCurveType();
            switch (name)
            {
                case "UnityCurveLinear":
                    return Use(name,
                        "// Unity's AnimationCurve.Linear: a straight line from the first key to the second, its slope both keys'\n" +
                        "// tangents between them; one key where the two times are the same.\n" +
                        "UnityAnimationCurve UnityCurveLinear(float timeStart, float valueStart, float timeEnd, float valueEnd)\n" +
                        "{\n" +
                        "    if (timeStart == timeEnd) return UnityAnimationCurve { keys = [UnityKeyframe { time = timeStart, value = valueStart }] };\n" +
                        "    var tangent = (valueEnd - valueStart) / (timeEnd - timeStart);\n" +
                        "    return UnityAnimationCurve { keys = [UnityKeyframe { time = timeStart, value = valueStart, outSlope = tangent }, UnityKeyframe { time = timeEnd, value = valueEnd, inSlope = tangent }] };\n" +
                        "}\n");
                case "UnityCurveEaseInOut":
                    return Use(name,
                        "// Unity's AnimationCurve.EaseInOut: from the first key to the second, flat at both; one key where the two\n" +
                        "// times are the same.\n" +
                        "UnityAnimationCurve UnityCurveEaseInOut(float timeStart, float valueStart, float timeEnd, float valueEnd)\n" +
                        "{\n" +
                        "    if (timeStart == timeEnd) return UnityAnimationCurve { keys = [UnityKeyframe { time = timeStart, value = valueStart }] };\n" +
                        "    return UnityAnimationCurve { keys = [UnityKeyframe { time = timeStart, value = valueStart }, UnityKeyframe { time = timeEnd, value = valueEnd }] };\n" +
                        "}\n");
                default:
                    return Use("UnityCurveOf",
                        "// Unity's `new AnimationCurve(keys)`: the keys in the order of their times, as Unity sorts them (keys of one\n" +
                        "// time in the order given), each end its end key's value.\n" +
                        "UnityAnimationCurve UnityCurveOf(List<UnityKeyframe> keys)\n" +
                        "{\n" +
                        "    mut List<UnityKeyframe> sorted = keys;\n" +
                        "    sorted.Sort(a, b) { return a.time < b.time; }\n" +
                        "    return UnityAnimationCurve { keys = sorted };\n" +
                        "}\n");
            }
        }

        string UnityGradientType()
        {
            var fields = new System.Text.StringBuilder();
            for (int i = 0; i < 8; i++)
                fields.Append("    Color key").Append(i).Append(i < 2 ? " = Color(1, 1, 1, 1);\n" : ";\n");
            for (int i = 0; i < 8; i++)
                fields.Append("    int ctime").Append(i).Append(i == 1 ? " = 65535;\n" : ";\n");
            for (int i = 0; i < 8; i++)
                fields.Append("    int atime").Append(i).Append(i == 1 ? " = 65535;\n" : ";\n");
            return Use("UnityGradient",
                "// Unity's Gradient as Unity keeps it: eight colors, whose red, green and blue are its color keys' and whose\n" +
                "// alpha is its alpha keys', each key's time in 65535ths, how many keys of each it has, and how it goes from one\n" +
                "// key to the next (0 blended, 1 fixed). A new one is white from end to end, as Unity's.\n" +
                "struct UnityGradient\n" +
                "{\n" +
                fields +
                "    int mode;\n" +
                "    int colors = 2;\n" +
                "    int alphas = 2;\n" +
                "}\n");
        }

        string UnityGradientEvaluate()
        {
            UnityGradientType();
            string pick(string returns, string name, string of) =>
                returns + " " + name + "(UnityGradient g, int i)\n{\n    switch (i)\n    {\n"
                + string.Concat(Enumerable.Range(0, 7).Select(i => "        case " + i + ": return " + of.Replace("#", i.ToString(CultureInfo.InvariantCulture)) + ";\n"))
                + "    }\n    return " + of.Replace("#", "7") + ";\n}\n";
            Use("UnityGradientKey", "// One of a gradient's eight colors, by its place.\n" + pick("Color", "UnityGradientKey", "g.key#"));
            Use("UnityGradientColorTime", "// The time of a gradient's color key, by its place: 0 to 1.\n" + pick("float", "UnityGradientColorTime", "float(g.ctime#) / 65535.0"));
            Use("UnityGradientAlphaTime", "// The time of a gradient's alpha key, by its place: 0 to 1.\n" + pick("float", "UnityGradientAlphaTime", "float(g.atime#) / 65535.0"));
            Use("UnityGradientColor",
                "// A gradient's color keys at `time`, as Unity finds them: before the first key that key's color, after the\n" +
                "// last the last's, and between two, blended by how far along `time` is, or, fixed, the later key's.\n" +
                "Color UnityGradientColor(UnityGradient g, float time)\n" +
                "{\n" +
                "    var n = Math.Clamp(g.colors, 1, 8);\n" +
                "    if (n == 1 || time <= UnityGradientColorTime(g, 0)) return UnityGradientKey(g, 0);\n" +
                "    if (time >= UnityGradientColorTime(g, n - 1)) return UnityGradientKey(g, n - 1);\n" +
                "    mut int i = 1;\n" +
                "    while (i < n - 1 && UnityGradientColorTime(g, i) < time) i++;\n" +
                "    if (g.mode == 1) return UnityGradientKey(g, i);\n" +
                "    var from = UnityGradientColorTime(g, i - 1);\n" +
                "    var to = UnityGradientColorTime(g, i);\n" +
                "    var t = to > from ? (time - from) / (to - from) : 1.0;\n" +
                "    var a = UnityGradientKey(g, i - 1);\n" +
                "    return a + (UnityGradientKey(g, i) - a) * t;\n" +
                "}\n");
            Use("UnityGradientAlpha",
                "// ...and its alpha keys, the same way.\n" +
                "float UnityGradientAlpha(UnityGradient g, float time)\n" +
                "{\n" +
                "    var n = Math.Clamp(g.alphas, 1, 8);\n" +
                "    if (n == 1 || time <= UnityGradientAlphaTime(g, 0)) return UnityGradientKey(g, 0).a;\n" +
                "    if (time >= UnityGradientAlphaTime(g, n - 1)) return UnityGradientKey(g, n - 1).a;\n" +
                "    mut int i = 1;\n" +
                "    while (i < n - 1 && UnityGradientAlphaTime(g, i) < time) i++;\n" +
                "    if (g.mode == 1) return UnityGradientKey(g, i).a;\n" +
                "    var from = UnityGradientAlphaTime(g, i - 1);\n" +
                "    var to = UnityGradientAlphaTime(g, i);\n" +
                "    var t = to > from ? (time - from) / (to - from) : 1.0;\n" +
                "    var a = UnityGradientKey(g, i - 1).a;\n" +
                "    return a + (UnityGradientKey(g, i).a - a) * t;\n" +
                "}\n");
            return Use("UnityGradientEvaluate",
                "// Unity's Gradient.Evaluate, by the simulation's own math: the color of its color keys at `time` (0 to 1),\n" +
                "// with the alpha of its alpha keys.\n" +
                "Color UnityGradientEvaluate(UnityGradient g, float time)\n" +
                "{\n" +
                "    var color = UnityGradientColor(g, time);\n" +
                "    return Color(color.r, color.g, color.b, UnityGradientAlpha(g, time));\n" +
                "}\n");
        }
    }
}
