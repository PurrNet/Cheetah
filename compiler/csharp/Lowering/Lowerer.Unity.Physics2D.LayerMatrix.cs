// Unity's Physics2D.IgnoreLayerCollision and SetLayerCollisionMask in simulated code: Physics 2D's Layer Collision Matrix
// changed as the game runs. Only a game whose code changes it has it live: there the match keeps the matrix's rows as
// Physics2D's statics (`UnityEngine.Physics2DStatics`, as IgnoreCollision's pairs are: Unity.Physics2D.Ignored), which a
// method that changes or reads the matrix is handed as it is a simulated class's statics (Identity.Statics), and which a
// system of the build's hands Box2D before each step (Box2D.UseLayerMatrix, the package's `layers.inc`); every 2D
// collider is baked `layered`, with a mask of every layer, so the rows alone say which layers meet. Everywhere else the
// matrix is the project's, a constant (UnityEngine.LayerMatrix2D) baked into each collider's mask, and a read of it is
// that constant (Unity.Physics.Layers).

using System;
using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whether the code changes the matrix (a method it learns calls IgnoreLayerCollision or SetLayerCollisionMask):
        // the statics' rows and their system are declared (the build's in a Unity project, from the facts'
        // "layerMatrix2DSet"; the lowering's where the C# is a folder's), and the code's reads of the matrix read them
        bool layerMatrixLive2D;
        // ...and Physics2D, whose statics they are
        INamedTypeSymbol layerMatrixOwner2D;
        // A read lowered as the project's constant, which a change learned after it would leave reading the project's
        // (LayerMatrixFacts2D)
        bool layerMatrixReadAsConstant2D;
        // A change learned once a read was lowered so: refused where it's lowered
        readonly HashSet<IMethodSymbol> layerMatrixLate2D = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        static bool IsLayerMatrixSet2D(ISymbol symbol) =>
            symbol is IMethodSymbol method && IsUnityPhysics2D(method.ContainingType) && (method.Name == "IgnoreLayerCollision" || method.Name == "SetLayerCollisionMask");

        static bool IsLayerMatrixRead2D(ISymbol symbol) =>
            symbol is IMethodSymbol method && IsUnityPhysics2D(method.ContainingType) && (method.Name == "GetIgnoreLayerCollision" || method.Name == "GetLayerCollisionMask");

        // ---- What a method's facts take of it ----

        // A change of the matrix changes Physics2D's statics, and makes the game's matrix live; a read is marked, and
        // handed the statics once the code is known to change it (SettleLayerReads2D), which is known once every method
        // the simulation runs is learned. True where the symbol is one of the four
        bool LayerMatrixFacts2D(Facts f, ISymbol symbol)
        {
            if (IsLayerMatrixRead2D(symbol))
            {
                layerMatrixOwner2D = symbol.ContainingType;
                f.LayerReads2D = true;
                return true;
            }
            if (!IsLayerMatrixSet2D(symbol))
                return false;
            var owner = layerMatrixOwner2D = symbol.ContainingType;
            f.Statics[owner] = Access.Write;
            if (!layerMatrixLive2D && layerMatrixReadAsConstant2D)
                layerMatrixLate2D.Add(f.Method);
            layerMatrixLive2D = true;
            return true;
        }

        bool layerMatrixSettled2D;

        // ...those learned before the one that changes it too
        void LayerMatrixLate2D()
        {
            if (layerMatrixSettled2D || !layerMatrixLive2D)
                return;
            layerMatrixSettled2D = true;
            foreach (var f in learned)
                if (f.LayerReads2D)
                    Unsettle(f);
        }

        // A method that reads the matrix of a game whose code changes it is handed the statics, as one that changes it is
        void SettleLayerReads2D(Facts f)
        {
            if (!layerMatrixLive2D || !f.LayerReads2D || layerMatrixOwner2D == null)
                return;
            if (!f.Statics.ContainsKey(layerMatrixOwner2D))
                f.Statics[layerMatrixOwner2D] = Access.Read;
        }

        // ---- Calls ----

        // `Physics2D.IgnoreLayerCollision(a, b)`, `(a, b, ignore)`, `SetLayerCollisionMask(layer, mask)`,
        // `GetIgnoreLayerCollision(a, b)` and `GetLayerCollisionMask(layer)`. Null for any other
        string LayerMatrixCall2D(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            bool set = IsLayerMatrixSet2D(method);
            if (!set && !IsLayerMatrixRead2D(method))
                return null;
            string key = "Physics2D." + method.Name;
            var given = new Dictionary<string, ArgumentSyntax>(StringComparer.Ordinal);
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument, method) is IParameterSymbol p)
                    given[p.Name] = argument;
            // A layer the code says as a constant is one of Unity's 32, which Unity's throws for otherwise; one worked out
            // as the game runs changes nothing, and a read of it is as an index past the rows is
            foreach (var name in new[] { "layer1", "layer2", "layer" })
            {
                if (given.TryGetValue(name, out var said) && model.GetConstantValue(said.Expression) is { HasValue: true } value
                    && value.Value is int layer && (layer < 0 || layer > 31))
                    return RefuseAt(said, "PCS0533", $"`{key}` needs a layer from 0 to 31, not {layer}. Use a layer's number or `LayerMask.NameToLayer(\"Name\")`.");
            }
            string arg(string name) => given.TryGetValue(name, out var said) ? Expression(said.Expression) : null;
            if (!layerMatrixLive2D)
            {
                // The project's matrix, a constant: no code of the game's changes it (Unity.Physics.Layers)
                layerMatrix2D = layerMatrixReadAsConstant2D = true;
                if (method.Name == "GetIgnoreLayerCollision")
                    return "((" + LayerMatrix2DSpace + ".COLLIDES[" + arg("layer1") + "] & (1 << " + arg("layer2") + ")) == 0)";
                if (method.Name == "GetLayerCollisionMask")
                    return LayerMatrix2DSpace + ".COLLIDES[" + arg("layer") + "]";
            }
            if (set && code != null && layerMatrixLate2D.Contains(code.Method))
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called from a method that's only used as a delegate. Call it from a method the simulation runs directly.");
            if (code == null || !code.StaticsNames.TryGetValue(method.ContainingType, out var statics))
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            switch (method.Name)
            {
                case "IgnoreLayerCollision":
                    return IgnoreLayerHelper2D() + "(" + statics + ", " + arg("layer1") + ", " + arg("layer2") + ", " + (arg("ignore") ?? "true") + ")";
                case "SetLayerCollisionMask":
                    return SetLayerMaskHelper2D() + "(" + statics + ", " + arg("layer") + ", " + arg("layerMask") + ")";
                case "GetIgnoreLayerCollision":
                    return "((" + LayerRowHelper2D() + "(" + statics + ", " + arg("layer1") + ") & (1 << " + arg("layer2") + ")) == 0)";
                default:
                    return LayerRowHelper2D() + "(" + statics + ", " + arg("layer") + ")";
            }
        }

        string LayerRowHelper2D() => Use("UnityLayerRow2D",
            "// Unity's Physics2D.GetLayerCollisionMask where the code changes the matrix: the layer's row as the match keeps it\n" +
            "// (UnityEngine.Physics2DStatics), which is the project's (UnityEngine.LayerMatrix2D) until the first tick's step or the\n" +
            "// code's first change\n" +
            "int UnityLayerRow2D(UnityEngine.Physics2DStatics statics, int layer)\n" +
            "{\n" +
            "    return statics.layerRows.count == 32 ? statics.layerRows[layer] : UnityEngine.LayerMatrix2D.COLLIDES[layer];\n" +
            "}\n");

        string IgnoreLayerHelper2D() => Use("UnityIgnoreLayerCollision2D",
            "// Unity's Physics2D.IgnoreLayerCollision: two layers set to meet or not in the matrix the match keeps\n" +
            "// (UnityEngine.Physics2DStatics), each in the other's row. Box2D has it from this tick's step (Box2D.UseLayerMatrix). A\n" +
            "// layer out of 0 to 31 changes nothing (Unity's throws)\n" +
            "void UnityIgnoreLayerCollision2D(mut UnityEngine.Physics2DStatics statics, int a, int b, bool ignore)\n" +
            "{\n" +
            "    if (a < 0 || a > 31 || b < 0 || b > 31)\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    UnityEngine.ReadyLayerRows2D(statics);\n" +
            "    if (ignore)\n" +
            "    {\n" +
            "        statics.layerRows[a] = statics.layerRows[a] & ~(1 << b);\n" +
            "        statics.layerRows[b] = statics.layerRows[b] & ~(1 << a);\n" +
            "    }\n" +
            "    else\n" +
            "    {\n" +
            "        statics.layerRows[a] = statics.layerRows[a] | (1 << b);\n" +
            "        statics.layerRows[b] = statics.layerRows[b] | (1 << a);\n" +
            "    }\n" +
            "}\n");

        string SetLayerMaskHelper2D() => Use("UnitySetLayerCollisionMask2D",
            "// Unity's Physics2D.SetLayerCollisionMask: the layer's row of the matrix the match keeps (UnityEngine.Physics2DStatics),\n" +
            "// and its bit in every other layer's row as the mask has that layer's, as Unity's keeps the matrix the same both ways.\n" +
            "// Box2D has it from this tick's step (Box2D.UseLayerMatrix). A layer out of 0 to 31 changes nothing (Unity's throws)\n" +
            "void UnitySetLayerCollisionMask2D(mut UnityEngine.Physics2DStatics statics, int layer, int mask)\n" +
            "{\n" +
            "    if (layer < 0 || layer > 31)\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    UnityEngine.ReadyLayerRows2D(statics);\n" +
            "    statics.layerRows[layer] = mask;\n" +
            "    for (int other = 0; other < 32; other++)\n" +
            "    {\n" +
            "        if (other == layer)\n" +
            "        {\n" +
            "            continue;\n" +
            "        }\n" +
            "        if ((mask & (1 << other)) != 0)\n" +
            "        {\n" +
            "            statics.layerRows[other] = statics.layerRows[other] | (1 << layer);\n" +
            "        }\n" +
            "        else\n" +
            "        {\n" +
            "            statics.layerRows[other] = statics.layerRows[other] & ~(1 << layer);\n" +
            "        }\n" +
            "    }\n" +
            "}\n");

        // ---- Declarations ----

        // Physics2D's statics, and the systems that tell Box2D of them, by what the code does: ignores pairs of colliders
        // or asks of them (Unity.Physics2D.Ignored), changes the matrix. The build writes the same text in a Unity project,
        // from every assembly's facts (unity_physics2d.inc, physics2d_statics): change both together. Written above the
        // game's own systems, as the build's is (Lowerer.Text)
        static string Physics2DStaticsText(bool ignores, bool live)
        {
            if (!ignores && !live)
                return "";
            var text = new System.Text.StringBuilder();
            text.Append(ignores && live
                ? "\n// Physics2D's statics that the match keeps, as a simulated class's are: the pairs of colliders the code said never\n" +
                  "// touch (Physics2D.IgnoreCollision), Physics 2D's Layer Collision Matrix as the code changes it\n" +
                  "// (Physics2D.IgnoreLayerCollision, SetLayerCollisionMask), and each as the last step had it\n"
                : ignores
                    ? "\n// Physics2D's statics that the match keeps, as a simulated class's are: the pairs of colliders the code said never\n" +
                      "// touch (Physics2D.IgnoreCollision), and those the last step had\n"
                    : "\n// Physics2D's statics that the match keeps, as a simulated class's are: Physics 2D's Layer Collision Matrix as the\n" +
                      "// code changes it (Physics2D.IgnoreLayerCollision, SetLayerCollisionMask), and as the last step had it\n");
            text.Append("namespace UnityEngine\n{\n    singleton Physics2DStatics\n    {\n");
            if (ignores)
                text.Append("        List<Box2D.IgnoredPair> ignored;\n        List<Box2D.IgnoredPair> applied;\n");
            if (live)
                text.Append("        List<int> layerRows;\n        List<int> layerRowsApplied;\n");
            text.Append("    }\n");
            if (ignores)
                text.Append("\n" +
                            "    // ...which Box2D is told before each step (Box2D.IgnorePairs)\n" +
                            "    [Stage(Box2D.PhysicsStages.Step, 19)]\n" +
                            "    system IgnoredPairs2D(mut Physics2DStatics statics, mut Box2D.Physics physics, World world)\n" +
                            "    {\n" +
                            "        Box2D.IgnorePairs(physics, world, statics.ignored, statics.applied);\n" +
                            "    }\n");
            if (live)
                text.Append("\n" +
                            "    // The matrix's rows, each a bit for each layer that layer's 2D colliders meet: the project's\n" +
                            "    // (UnityEngine.LayerMatrix2D) until the code first changes them\n" +
                            "    void ReadyLayerRows2D(mut Physics2DStatics statics)\n" +
                            "    {\n" +
                            "        if (statics.layerRows.count == 32)\n" +
                            "        {\n" +
                            "            return;\n" +
                            "        }\n" +
                            "        statics.layerRows.Clear();\n" +
                            "        statics.layerRowsApplied.Clear();\n" +
                            "        for (int i = 0; i < 32; i++)\n" +
                            "        {\n" +
                            "            statics.layerRows.Add(UnityEngine.LayerMatrix2D.COLLIDES[i]);\n" +
                            "            statics.layerRowsApplied.Add(UnityEngine.LayerMatrix2D.COLLIDES[i]);\n" +
                            "        }\n" +
                            "    }\n" +
                            "\n" +
                            "    // ...which Box2D is told before each step (Box2D.UseLayerMatrix)\n" +
                            "    [Stage(Box2D.PhysicsStages.Step, 19)]\n" +
                            "    system LayerRows2D(mut Physics2DStatics statics, mut Box2D.Physics physics)\n" +
                            "    {\n" +
                            "        ReadyLayerRows2D(statics);\n" +
                            "        Box2D.UseLayerMatrix(physics, statics.layerRows, statics.layerRowsApplied);\n" +
                            "    }\n");
            return text.Append("}\n").ToString();
        }
    }
}
