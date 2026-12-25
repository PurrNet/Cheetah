// Unity's Physics2D.IgnoreCollision and GetIgnoreCollision in simulated code: the pairs of colliders that never touch,
// kept by the match as Physics2D's statics (`UnityEngine.Physics2DStatics`), which a method that ignores a pair or asks
// of one is handed as it is a simulated class's statics (Identity.Statics), and which a system of the build's tells
// Box2D before each step (Box2D.IgnorePairs, the package's `ignored.inc`). A Collider2D is the entity whose shapes it is:
// a pair is two entities' own shapes.

using System;
using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whether the code ignores pairs or asks of them: the singleton and its system are declared (the build's in a
        // Unity project, from the facts' "ignoresCollisions2D"; the lowering's where the C# is a folder's)
        bool ignoresCollisions2D;

        static bool IsIgnoreCollision2D(ISymbol symbol) =>
            symbol is IMethodSymbol method && IsUnityPhysics2D(method.ContainingType) && (method.Name == "IgnoreCollision" || method.Name == "GetIgnoreCollision");

        // ---- What a method's facts take of it ----

        // IgnoreCollision changes Physics2D's statics and GetIgnoreCollision reads them: the singleton is the method's,
        // as a simulated class's statics are, with nothing the lowering declares of it (Physics2DStaticsDeclarations).
        // True where the symbol is one of the two
        bool IgnoredFacts2D(Facts f, ISymbol symbol)
        {
            if (!IsIgnoreCollision2D(symbol))
                return false;
            var owner = symbol.ContainingType;
            var use = symbol.Name == "IgnoreCollision" ? Access.Write : Access.Read;
            f.Statics[owner] = f.Statics.TryGetValue(owner, out var known) ? Max(known, use) : use;
            ignoresCollisions2D = true;
            return true;
        }

        // ---- Calls ----

        // `Physics2D.IgnoreCollision(a, b)`, `(a, b, ignore)` and `Physics2D.GetIgnoreCollision(a, b)`. Null for any other
        string IgnoredCall2D(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsIgnoreCollision2D(method))
                return null;
            string key = "Physics2D." + method.Name;
            if (code == null || !code.StaticsNames.TryGetValue(method.ContainingType, out var statics))
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            var given = new Dictionary<string, ArgumentSyntax>(StringComparer.Ordinal);
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument, method) is IParameterSymbol p)
                    given[p.Name] = argument;
            if (!given.TryGetValue("collider1", out var first) || !given.TryGetValue("collider2", out var second))
                return RefuseAt(call, "PCS0533", $"`{key}` needs two colliders.");
            string a = Expression(first.Expression), b = Expression(second.Expression);
            if (method.Name == "GetIgnoreCollision")
                return "Box2D.HasIgnoredPair(" + statics + ".ignored, " + a + ", " + b + ")";
            string ignore = given.TryGetValue("ignore", out var said) ? Expression(said.Expression) : "true";
            return IgnoreCollisionHelper2D() + "(" + statics + ", " + a + ", " + b + ", " + ignore + ")";
        }

        string IgnoreCollisionHelper2D() => Use("UnityIgnoreCollision2D",
            "// Unity's Physics2D.IgnoreCollision: the pair of two colliders, the entities whose shapes they are, put in the list\n" +
            "// the match keeps (UnityEngine.Physics2DStatics), or taken out of it, either way round. Box2D ignores the pairs the\n" +
            "// list has from this tick's step (Box2D.IgnorePairs). A collider with itself, or none, is no pair\n" +
            "void UnityIgnoreCollision2D(mut UnityEngine.Physics2DStatics statics, Entity a, Entity b, bool ignore)\n" +
            "{\n" +
            "    if (a == b || a == default || b == default)\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    if (ignore)\n" +
            "    {\n" +
            "        if (!Box2D.HasIgnoredPair(statics.ignored, a, b))\n" +
            "        {\n" +
            "            statics.ignored.Add(Box2D.IgnoredPair { a = a, b = b });\n" +
            "        }\n" +
            "        return;\n" +
            "    }\n" +
            "    for (int i = statics.ignored.count - 1; i >= 0; i--)\n" +
            "    {\n" +
            "        var pair = statics.ignored[i];\n" +
            "        if ((pair.a == a && pair.b == b) || (pair.a == b && pair.b == a))\n" +
            "        {\n" +
            "            statics.ignored.RemoveAt(i);\n" +
            "        }\n" +
            "    }\n" +
            "}\n");

        // ---- Declarations ----

        // Physics2D's statics and the systems that tell Box2D of them, where the code ignores pairs or asks of them or
        // changes the layer matrix (Unity.Physics2D.LayerMatrix) and the C# is a folder's. The build writes the same text
        // in a Unity project, from every assembly's facts (unity_physics2d.inc, physics2d_statics): change both together.
        string Physics2DStaticsDeclarations() => Physics2DStaticsText(ignoresCollisions2D, layerMatrixLive2D);

        // The facts file's: whether the code ignores pairs or asks of them, and whether it changes the layer matrix
        string Physics2DStaticsFacts() =>
            (ignoresCollisions2D ? ",\n  \"ignoresCollisions2D\": true" : "") + (layerMatrixLive2D ? ",\n  \"layerMatrix2DSet\": true" : "");
    }
}
