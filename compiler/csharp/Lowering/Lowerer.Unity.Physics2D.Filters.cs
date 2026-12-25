// Unity's ContactFilter2D in simulated code: a value (UnityContactFilter2D) by which a cast or a touch question of a
// body or a collider keeps what it finds: whether it is a trigger's (`useTriggers`), its layer (`useLayerMask`,
// `layerMask`, `SetLayerMask`), and which way the normal there points (`useNormalAngle`, `minNormalAngle`,
// `maxNormalAngle`, `useOutsideNormalAngle`, `SetNormalAngle`), as Unity's keeps it (measured on 6000.0.85f2:
// SetNormalAngle orders its two angles and brings them within a turn, or makes them 0 and 360 where they are a turn
// apart or more; a normal's angle is its atan2 in degrees, which is in the range where it, or it a turn more or less, is
// between the two, the larger held to 0 up to 359.9999). A depth is refused: the simulation's 2D bodies have none. A
// field of one is baked from the Inspector (its shape, ContactFilterShape). The forms of Cast (Unity.Physics2D.Casts),
// IsTouching and GetContacts (.Touches) with one keep what it lets through.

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
        // A filter's parts the simulation keeps, each by its own name
        static readonly HashSet<string> ContactFilterFields = new HashSet<string>(StringComparer.Ordinal)
        {
            "useTriggers", "useLayerMask", "layerMask", "useNormalAngle", "useOutsideNormalAngle", "minNormalAngle", "maxNormalAngle",
        };

        // ...and what chooses by depth, which it doesn't
        static readonly HashSet<string> ContactFilterDepth = new HashSet<string>(StringComparer.Ordinal)
        {
            "useDepth", "useOutsideDepth", "minDepth", "maxDepth", "SetDepth", "ClearDepth", "IsFilteringDepth",
        };

        const string ContactFilterDepthRefused = "isn't supported in simulated code, because 2D bodies have no depth there. Remove it.";

        // The methods that change the filter they are called on (Code, ChangesReceiver)
        static bool ChangesContactFilter2D(IMethodSymbol method) =>
            IsContactFilter2D(method.ContainingType) && method.Name is "SetLayerMask" or "ClearLayerMask" or "SetNormalAngle" or "ClearNormalAngle" or "NoFilter";

        // ---- Values ----

        // `new ContactFilter2D()`, `new ContactFilter2D { useTriggers = true }`. Null for any other type
        string ContactFilter2DCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsContactFilter2D(type))
                return null;
            var parts = new List<string>();
            if (creation.Initializer != null)
                foreach (var each in creation.Initializer.Expressions)
                {
                    if (!(each is AssignmentExpressionSyntax set) || !(set.Left is IdentifierNameSyntax name))
                        return RefuseAt(each, "PCS0141", "Set a ContactFilter2D's fields by name: `new ContactFilter2D { useTriggers = false }`.");
                    string field = name.Identifier.ValueText;
                    if (ContactFilterDepth.Contains(field))
                        return RefuseAt(set, "PCS0533", $"`ContactFilter2D.{field}` {ContactFilterDepthRefused}");
                    if (!ContactFilterFields.Contains(field))
                        return RefuseAt(set, "PCS0533", $"`ContactFilter2D.{field}` has no simulated version.");
                    parts.Add(field + " = " + Expression(set.Right));
                }
            return UnityContactFilter2D() + (parts.Count == 0 ? " { }" : " { " + string.Join(", ", parts) + " }");
        }

        // `filter.useTriggers`, read or set, `filter.isFiltering`, `ContactFilter2D.NormalAngleUpperLimit`. Null for a
        // member of any other type
        string ContactFilter2DMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (!IsContactFilter2D(symbol.ContainingType))
                return null;
            string key = "ContactFilter2D." + symbol.Name;
            if (symbol is IFieldSymbol constant && constant.HasConstantValue)
                return Convert.ToString(constant.ConstantValue, System.Globalization.CultureInfo.InvariantCulture);
            if (ContactFilterDepth.Contains(symbol.Name))
                return RefuseAt(m, "PCS0533", $"`{key}` {ContactFilterDepthRefused}");
            if (ContactFilterFields.Contains(symbol.Name))
                return Operand(m.Expression) + "." + symbol.Name;
            if (symbol.Name == "isFiltering")
                return UnityFilterOn2D() + "(" + Expression(m.Expression) + ")";
            // Unity 6's `ContactFilter2D.noFilter`: a filter that keeps everything
            if (symbol.Name == "noFilter" && symbol.IsStatic)
                return UnityNoFilter2D() + "()";
            return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
        }

        // `filter.SetLayerMask(ground)`, `filter.SetNormalAngle(45, 135)`, `new ContactFilter2D().NoFilter()`,
        // `filter.IsFilteringNormalAngle(normal)`. Null for a call of any other type's
        string ContactFilter2DCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsContactFilter2D(method.ContainingType))
                return null;
            string key = "ContactFilter2D." + method.Name;
            if (ContactFilterDepth.Contains(method.Name))
                return RefuseAt(call, "PCS0533", $"`{key}` {ContactFilterDepthRefused}");
            var receiver = ReceiverOf(call);
            var arguments = call.ArgumentList.Arguments;
            string argument(int at) => Expression(arguments[at].Expression);
            string self() => Expression(receiver);
            switch (method.Name)
            {
                case "SetLayerMask":
                    return self() + " = " + UnityFilterLayers2D() + "(" + self() + ", " + argument(0) + ")";
                case "ClearLayerMask":
                    return Operand(receiver) + ".useLayerMask = false";
                case "SetNormalAngle":
                    return self() + " = " + UnityFilterNormalAngle2D() + "(" + self() + ", " + argument(0) + ", " + argument(1) + ")";
                case "ClearNormalAngle":
                    return Operand(receiver) + ".useNormalAngle = false";
                case "NoFilter":
                    // A filter made where it's asked of (`new ContactFilter2D().NoFilter()`) is the one it gives; a line of
                    // its own makes the variable that; one asked of a variable for its value would be two things at once
                    if (receiver is BaseObjectCreationExpressionSyntax || receiver is DefaultExpressionSyntax || receiver is LiteralExpressionSyntax)
                        return UnityNoFilter2D() + "()";
                    if (call.Parent is ExpressionStatementSyntax)
                        return self() + " = " + UnityNoFilter2D() + "()";
                    return RefuseAt(call, "PCS0533", $"Write `{receiver}.NoFilter();` in its own statement, or use `new ContactFilter2D().NoFilter()`.");
                case "IsFilteringNormalAngle":
                    return (method.Parameters[0].Type.SpecialType == SpecialType.System_Single ? UnityFiltersAngle2D() : UnityFiltersNormal2D())
                        + "(" + self() + ", " + argument(0) + ")";
                case "IsFilteringTrigger":
                    return RefuseAt(call, "PCS0533", $"`{key}` isn't supported in simulated code yet. Use `!filter.useTriggers && collider.isTrigger`.");
                case "IsFilteringLayerMask":
                    return RefuseAt(call, "PCS0533", $"`{key}` isn't supported in simulated code yet. Use `filter.useLayerMask && (filter.layerMask & (1 << obj.layer)) == 0`.");
            }
            return RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
        }

        // The filter a ContactFilter2D argument gives, for a query's helper
        string ContactFilter2DArgument(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var parameter = method.Parameters.FirstOrDefault(p => IsContactFilter2D(p.Type));
            if (parameter == null)
                return null;
            var given = call.ArgumentList.Arguments.FirstOrDefault(a => SymbolEqualityComparer.Default.Equals(ParameterOf(a, method), parameter));
            return given == null ? UnityContactFilter2D() + " { }" : Expression(given.Expression);
        }

        // ---- What the bake reads ----

        // A field of one, as Unity saves it: its parts by their names, the layers as a LayerMask's bits. Null for any
        // other type
        int? ContactFilterShape(ITypeSymbol type, List<Shape> shapes)
        {
            if (!IsContactFilter2D(type))
                return null;
            int flag = AddShape(new Shape { Form = "bool", Type = "bool" }, shapes);
            int angle = AddShape(new Shape { Form = "number", Type = "float" }, shapes);
            int layers = AddShape(new Shape { Form = "layers", Type = "int", Cs = "UnityEngine.LayerMask" }, shapes);
            return AddStruct(UnityContactFilter2D(), shapes, ("useTriggers", "useTriggers", flag), ("useLayerMask", "useLayerMask", flag), ("layerMask", "layerMask", layers),
                ("useNormalAngle", "useNormalAngle", flag), ("useOutsideNormalAngle", "useOutsideNormalAngle", flag), ("minNormalAngle", "minNormalAngle", angle),
                ("maxNormalAngle", "maxNormalAngle", angle));
        }

        // ---- Helpers, written once into the output ----

        string UnityContactFilter2D() => Use("UnityContactFilter2D",
            "// Unity's ContactFilter2D: what a cast or a touch question keeps of what it finds. All off, it keeps no trigger's.\n" +
            "struct UnityContactFilter2D\n" +
            "{\n" +
            "    bool useTriggers;\n" +
            "    bool useLayerMask;\n" +
            "    int layerMask;\n" +
            "    bool useNormalAngle;\n" +
            "    bool useOutsideNormalAngle;\n" +
            "    float minNormalAngle;\n" +
            "    float maxNormalAngle;\n" +
            "}\n");

        string UnityNoFilter2D()
        {
            UnityContactFilter2D();
            return Use("UnityNoFilter2D",
                "// Unity's ContactFilter2D.NoFilter: a filter that keeps everything, triggers' too.\n" +
                "UnityContactFilter2D UnityNoFilter2D()\n" +
                "{\n" +
                "    return UnityContactFilter2D { useTriggers = true, layerMask = -1, maxNormalAngle = 359.9999 };\n" +
                "}\n");
        }

        string UnityFilterOn2D()
        {
            UnityContactFilter2D();
            return Use("UnityFilterOn2D",
                "// Unity's ContactFilter2D.isFiltering: whether it keeps anything out.\n" +
                "bool UnityFilterOn2D(UnityContactFilter2D filter)\n" +
                "{\n" +
                "    return !filter.useTriggers || filter.useLayerMask || filter.useNormalAngle;\n" +
                "}\n");
        }

        string UnityFilterLayers2D()
        {
            UnityContactFilter2D();
            return Use("UnityFilterLayers2D",
                "// Unity's ContactFilter2D.SetLayerMask: the filter keeping only what is on the layers.\n" +
                "UnityContactFilter2D UnityFilterLayers2D(UnityContactFilter2D filter, int layers)\n" +
                "{\n" +
                "    mut var set = filter;\n" +
                "    set.layerMask = layers;\n" +
                "    set.useLayerMask = true;\n" +
                "    return set;\n" +
                "}\n");
        }

        string UnityFilterNormalAngle2D()
        {
            UnityContactFilter2D();
            return Use("UnityFilterNormalAngle2D",
                "// Unity's ContactFilter2D.SetNormalAngle: the filter keeping only what has a normal between the two angles, in\n" +
                "// degrees, which it keeps in order and within a turn, as Unity's (measured): 0 and 360 where they are a turn\n" +
                "// apart or more, else as many turns more as bring the larger to 0 or over, or as many less as bring it to 360 or\n" +
                "// under.\n" +
                "UnityContactFilter2D UnityFilterNormalAngle2D(UnityContactFilter2D filter, float first, float second)\n" +
                "{\n" +
                "    mut float low = Math.Min(first, second);\n" +
                "    mut float high = Math.Max(first, second);\n" +
                "    if (high - low >= 360)\n" +
                "    {\n" +
                "        low = 0;\n" +
                "        high = 360;\n" +
                "    }\n" +
                "    else if (high < 0)\n" +
                "    {\n" +
                "        float turns = Math.Ceil(-high / 360) * 360;\n" +
                "        low += turns;\n" +
                "        high += turns;\n" +
                "    }\n" +
                "    else if (high > 360)\n" +
                "    {\n" +
                "        float turns = Math.Ceil((high - 360) / 360) * 360;\n" +
                "        low -= turns;\n" +
                "        high -= turns;\n" +
                "    }\n" +
                "    mut var set = filter;\n" +
                "    set.minNormalAngle = low;\n" +
                "    set.maxNormalAngle = high;\n" +
                "    set.useNormalAngle = true;\n" +
                "    return set;\n" +
                "}\n");
        }

        string UnityFiltersNormal2D()
        {
            UnityContactFilter2D();
            return Use("UnityFiltersNormal2D",
                "// Unity's ContactFilter2D.IsFilteringNormalAngle: whether the filter keeps out what has this normal, as Unity's\n" +
                "// (measured): its angle is its atan2 in degrees, in the range where it, or it a turn more or less, is between\n" +
                "// the filter's two angles, the larger held to 0 up to 359.9999; out of the range, or in it where the filter says\n" +
                "// outside.\n" +
                "bool UnityFiltersNormal2D(UnityContactFilter2D filter, float2 normal)\n" +
                "{\n" +
                "    if (!filter.useNormalAngle) return false;\n" +
                "    float angle = Math.Degrees(Math.Atan2(normal.y, normal.x));\n" +
                "    float low = Math.Min(filter.minNormalAngle, filter.maxNormalAngle);\n" +
                "    float high = Math.Clamp(Math.Max(filter.minNormalAngle, filter.maxNormalAngle), 0, 359.9999);\n" +
                "    bool inside = angle >= low && angle <= high || angle + 360 >= low && angle + 360 <= high || angle - 360 >= low && angle - 360 <= high;\n" +
                "    return inside == filter.useOutsideNormalAngle;\n" +
                "}\n");
        }

        string UnityFiltersAngle2D()
        {
            UnityFiltersNormal2D();
            return Use("UnityFiltersAngle2D",
                "// The same of an angle in degrees, which Unity's takes as the normal that way.\n" +
                "bool UnityFiltersAngle2D(UnityContactFilter2D filter, float angle)\n" +
                "{\n" +
                "    float turned = Math.Radians(angle);\n" +
                "    return UnityFiltersNormal2D(filter, float2(Math.Cos(turned), Math.Sin(turned)));\n" +
                "}\n");
        }

        string UnityFilterKeepsHit2D()
        {
            UnityFiltersNormal2D();
            UnityRaycastHit2D();
            return Use("UnityFilterKeepsHit2D",
                "// Whether a filter keeps a cast's hit by its normal (the cast itself left out the triggers and the layers it\n" +
                "// keeps out).\n" +
                "bool UnityFilterKeepsHit2D(UnityContactFilter2D filter, UnityRaycastHit2D hit)\n" +
                "{\n" +
                "    return !UnityFiltersNormal2D(filter, hit.normal);\n" +
                "}\n");
        }

        string UnityFilterKeepsTouch2D()
        {
            UnityFiltersNormal2D();
            return Use("UnityFilterKeepsTouch2D",
                "// Whether a filter keeps a touch: a trigger's where it keeps triggers, on its layers where it says them, and\n" +
                "// where it says which way, with a point whose normal is in its range; a trigger's touch, which has no points,\n" +
                "// whichever way it says (Unity's, measured).\n" +
                "bool UnityFilterKeepsTouch2D(UnityContactFilter2D filter, Box2D.Touch touch, List<Box2D.TouchPoint> points)\n" +
                "{\n" +
                "    if (touch.sensor && !filter.useTriggers) return false;\n" +
                "    if (filter.useLayerMask && (touch.layers & long(filter.layerMask)) == 0) return false;\n" +
                "    if (!filter.useNormalAngle || touch.sensor) return true;\n" +
                "    foreach (var point in points)\n" +
                "    {\n" +
                "        if (point.part == touch.part && point.otherPart == touch.otherPart && !UnityFiltersNormal2D(filter, point.normal)) return true;\n" +
                "    }\n" +
                "    return false;\n" +
                "}\n");
        }

        string UnityFilterKeepsOverlap2D() => Use("UnityFilterKeepsOverlap2D",
            "// Whether a filter keeps a collider an overlap found: a trigger where it keeps triggers, on its layers where it\n" +
            "// says them. Unity's overlaps ask no normal (measured), and a trigger asking finds solid colliders whatever it says.\n" +
            "bool UnityFilterKeepsOverlap2D(UnityContactFilter2D filter, Box2D.Touch found)\n" +
            "{\n" +
            "    if (found.sensor && !filter.useTriggers) return false;\n" +
            "    return !filter.useLayerMask || (found.layers & long(filter.layerMask)) != 0;\n" +
            "}\n");

        string UnityFilterKeepsPoint2D()
        {
            UnityFiltersNormal2D();
            return Use("UnityFilterKeepsPoint2D",
                "// Whether a filter keeps a point of a touch: the touch on its layers where it says them, and the point's\n" +
                "// normal in its range where it says which way (a point is where solids touch, so no trigger's).\n" +
                "bool UnityFilterKeepsPoint2D(UnityContactFilter2D filter, Box2D.TouchPoint point, List<Box2D.Touch> touches)\n" +
                "{\n" +
                "    if (UnityFiltersNormal2D(filter, point.normal)) return false;\n" +
                "    if (!filter.useLayerMask) return true;\n" +
                "    foreach (var touch in touches)\n" +
                "    {\n" +
                "        if (touch.part == point.part && touch.otherPart == point.otherPart) return (touch.layers & long(filter.layerMask)) != 0;\n" +
                "    }\n" +
                "    return false;\n" +
                "}\n");
        }
    }
}
