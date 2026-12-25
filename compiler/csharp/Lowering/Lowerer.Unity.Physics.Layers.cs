// Unity's layers in simulated code. A collider is on its GameObject's
// layer, which the build bakes into its filter with the project's Layer Collision Matrix (compiler/cli/unity_physics.inc,
// unity_layer_filter), so what the code says of layers is numbers:
//
// - A LayerMask is an int, its bits, as Unity's implicit conversions have it: a field of one the Inspector sets is read
//   from what Unity saved (its m_Bits), `mask.value` is the int, and a query takes it as its layers.
// - `LayerMask.NameToLayer("Ghost")` and `LayerMask.GetMask("Ghost", "Water")` are constants the build declares from the
//   project's Tags and Layers (UnityEngine.Layers.Ghost, UnityEngine.LayerMasks.Ghost), each name known when the code
//   is compiled, as a tag is; a name the project hasn't is -1 and no bit, as Unity's are, and the build says so.
// - `gameObject.layer` is read from UnityEngine.Layer, which the build gives an object on a layer other than Default,
//   where the code reads one. Setting it, whole and in a statement of its own, sets that component and the filter of
//   the object's colliders (UnitySetLayer, UnityEngine.LayerColliders), in the step of the tick that sets it.
// - `Physics.GetIgnoreLayerCollision(a, b)` reads the matrix the build declares (UnityEngine.LayerMatrix), and
//   `Physics2D.GetIgnoreLayerCollision(a, b)` and `GetLayerCollisionMask(layer)` Physics 2D's (UnityEngine.LayerMatrix2D).
//
// The declarations are the build's in a Unity project, from every assembly's facts; where the C# is a folder's, the
// lowering writes them, of Unity's built-in layers and the rest numbered from 8 in order. 2D's physics names the same
// layers, with a matrix of its own.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string LayerSpace = "UnityEngine.Layers", LayerMaskSpace = "UnityEngine.LayerMasks", LayerMatrixSpace = "UnityEngine.LayerMatrix";
        const string LayerComponent = "UnityEngine.Layer";

        // Each layer the code names, whether it reads an object's layer, and whether it reads the matrix
        readonly SortedSet<string> layerNames = new SortedSet<string>(StringComparer.Ordinal);
        bool objectLayers, layerMatrix;

        static bool IsLayerMask(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "LayerMask" && IsUnity(n);

        static bool IsLayerProperty(ISymbol symbol) =>
            symbol is IPropertySymbol p && p.Name == "layer" && p.ContainingType?.Name == "GameObject" && IsUnity(p.ContainingType);

        // A layer's name as an identifier, as a tag's is (Identity.Tags): "Ignore Raycast" is Ignore_00020Raycast
        string LayerName(string layer)
        {
            layerNames.Add(layer);
            return TagIdentifier(layer);
        }

        // ---- Members and calls ----

        // `mask.value`, the mask's bits. Null for what isn't a LayerMask's
        string LayerMaskMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (!IsLayerMask(symbol.ContainingType))
                return null;
            if (symbol.Name == "value" && !symbol.IsStatic)
                return Operand(m.Expression);
            return RefuseAt(m, "PCS0533", $"`LayerMask.{symbol.Name}` has no simulated version. Use the mask's int `value`.");
        }

        // LayerMask's static calls, and Physics.GetIgnoreLayerCollision. Null for any other call
        string LayerCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            var arguments = call.ArgumentList.Arguments;
            if (IsUnityPhysics(owner) && method.Name == "GetIgnoreLayerCollision" && arguments.Count == 2)
            {
                layerMatrix = true;
                return "((" + LayerMatrixSpace + ".COLLIDES[" + Expression(arguments[0].Expression) + "] & (1 << " + Expression(arguments[1].Expression) + ")) == 0)";
            }
            if (!IsLayerMask(owner))
                return null;
            switch (method.Name)
            {
                case "NameToLayer":
                    return arguments.Count == 1 && LayerNamed(arguments[0].Expression, "NameToLayer") is string layer ? LayerSpace + "." + LayerName(layer) : "-1";
                case "GetMask":
                {
                    // `GetMask("A", "B")`, each name said; an array handed whole is names worked out while it runs
                    if (arguments.Count == 1 && model.GetTypeInfo(arguments[0].Expression).Type is IArrayTypeSymbol)
                        return RefuseAt(arguments[0], "PCS0533", "`LayerMask.GetMask` can't take an array in simulated code. Write each layer name: `LayerMask.GetMask(\"Ground\", \"Water\")`.");
                    var bits = new List<string>();
                    foreach (var argument in arguments)
                        if (LayerNamed(argument.Expression, "GetMask") is string named)
                            bits.Add(LayerMaskSpace + "." + LayerName(named));
                    return bits.Count == 0 ? "0" : bits.Count == 1 ? bits[0] : "(" + string.Join(" | ", bits) + ")";
                }
                case "LayerToName":
                    return RefuseAt(call, "PCS0533", "`LayerMask.LayerToName` isn't supported in simulated code. Compare numbers: `layer == LayerMask.NameToLayer(\"Enemy\")`.");
            }
            return RefuseAt(call, "PCS0533", $"`LayerMask.{method.Name}` has no simulated version. Use the mask's int `value`.");
        }

        // The layer an argument names, known when the code is compiled; null, said, where it isn't
        string LayerNamed(ExpressionSyntax e, string method)
        {
            var value = model.GetConstantValue(e);
            if (value.HasValue && value.Value is string layer && layer.Length > 0)
                return layer;
            if (value.HasValue && value.Value is string)
            {
                Report(e, "PCS0538", $"`LayerMask.{method}` needs a layer name, like `\"Ground\"`.");
                return null;
            }
            string name = model.GetSymbolInfo(Strip(e)).Symbol is ISymbol named && (named is IFieldSymbol || named is IPropertySymbol || named is ILocalSymbol || named is IParameterSymbol) ? named.Name : "groundLayer";
            RefuseAt(e, "PCS0538", $"`{e}` must be a constant layer name in simulated code: `LayerMask.{method}(\"Ground\")` or `const string {name} = \"Ground\";`. To choose it in the Inspector, use a LayerMask field.");
            return null;
        }

        // `x.gameObject.layer`, read: the object's layer, as the build gave it (UnityEngine.Layer, none for Default).
        // Set, refused: the object's colliders were baked on its layer. Null for any other member
        string LayerProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsLayerProperty(symbol))
                return null;
            // (Set in a statement of its own, it's LayerAssignment's; any other write is said there)
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = LayerMask.NameToLayer(\"Ghost\");`");
            if (code == null)
                return RefuseAt(m, "PCS0521", "An object's layer can't be read here. Read it inside a method, not in a property, operator or constant.");
            objectLayers = true;
            return UnityLayer() + "(" + code.WorldName + ", " + EntityText(ReceiverOf(m)) + ")";
        }

        // `x.gameObject.layer = n;`: the object on layer n, and its colliders on it (UnitySetLayer), in the step of the
        // tick that sets it. Null for any other assignment
        bool layersSet;

        string LayerAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !IsLayerProperty(model.GetSymbolInfo(m).Symbol))
                return null;
            if (code == null)
                return RefuseAt(m, "PCS0521", "An object's layer can't be set here. Set it inside a method, not in a property, operator or constant.");
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = LayerMask.NameToLayer(\"Ghost\");`");
            objectLayers = layerMatrix = layersSet = true;
            return UnitySetLayer() + "(" + code.WorldName + ", " + EntityText(m.Expression) + ", " + Expression(a.Right) + ")";
        }

        string UnitySetLayer() => Use("UnitySetLayer",
            "// Unity's gameObject.layer, set: the object on the layer (UnityEngine.Layer), and its colliders meeting what the\n" +
            "// layer meets (UnityEngine.LayerColliders: the build's, by the physics it has). A layer outside 0 to 31 changes\n" +
            "// nothing, as Unity's refuses one.\n" +
            "void UnitySetLayer(mut World world, Entity entity, int layer)\n" +
            "{\n" +
            "    if (layer < 0 || layer > 31)\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    if (world.Has<" + LayerComponent + ">(entity))\n" +
            "    {\n" +
            "        world.Edit<" + LayerComponent + ">(entity, on)\n" +
            "        {\n" +
            "            on.value = layer;\n" +
            "        }\n" +
            "    }\n" +
            "    else\n" +
            "    {\n" +
            "        entity.Add(" + LayerComponent + " { value = layer });\n" +
            "    }\n" +
            "    UnityEngine.LayerColliders(world, entity, layer);\n" +
            "}\n");

        string UnityLayer() => Use("UnityLayer",
            "// An object's layer (`gameObject.layer`): the one the build gave it, where it isn't Default (UnityEngine.Layer).\n" +
            "int UnityLayer(World world, Entity entity)\n" +
            "{\n" +
            "    return world.TryGet<" + LayerComponent + ">(entity, out var layer) ? layer.value : 0;\n" +
            "}\n");

        // ---- What is declared ----

        // Unity's own layers, which every project has under these names (a folder's C# numbers the rest from 8)
        static readonly string[] BuiltinLayers = { "Default", "TransparentFX", "Ignore Raycast", null, "Water", "UI" };

        // The layers' constants, the layer's component and the matrix, as text: the game's own where the C# is a
        // folder's, whose matrix is Unity's default (every layer meets every other). In a Unity project the build
        // writes them from the project's settings (unity_physics.inc, layer_declarations).
        string LayerDeclarations()
        {
            var text = new StringBuilder();
            if (layerNames.Count > 0)
            {
                var numbers = new Dictionary<string, int>(StringComparer.Ordinal);
                int next = 8;
                foreach (var layer in layerNames)
                {
                    int builtin = Array.IndexOf(BuiltinLayers, layer);
                    numbers[layer] = builtin >= 0 ? builtin : next < 32 ? next++ : -1;
                }
                text.Append("\n// Unity's layers that the code names: each one's number (LayerMask.NameToLayer), its built-in one or the\n// next from 8\n");
                text.Append("namespace ").Append(LayerSpace).Append("\n{\n");
                foreach (var layer in layerNames)
                    text.Append("    const int ").Append(TagIdentifier(layer)).Append(" = ").Append(numbers[layer]).Append(";\n");
                text.Append("}\n\n// ...and each one's bit (LayerMask.GetMask)\nnamespace ").Append(LayerMaskSpace).Append("\n{\n");
                foreach (var layer in layerNames)
                    text.Append("    const int ").Append(TagIdentifier(layer)).Append(" = 0x").Append((numbers[layer] < 0 ? 0u : 1u << numbers[layer]).ToString("X", System.Globalization.CultureInfo.InvariantCulture)).Append(";\n");
                text.Append("}\n");
            }
            if (objectLayers)
                text.Append("\n// An object's layer (`gameObject.layer`), where it isn't Default\nnamespace UnityEngine\n{\n    component Layer\n    {\n        int value;\n    }\n}\n");
            if (layerMatrix)
                text.Append("\n// The Layer Collision Matrix: for each layer, a bit for each layer its colliders meet (Physics.GetIgnoreLayerCollision)\nnamespace ")
                    .Append(LayerMatrixSpace).Append("\n{\n    const int[32] COLLIDES = [").Append(string.Join(", ", Enumerable.Repeat("0xFFFFFFFF", 32))).Append("];\n}\n");
            // What a layer set from code does to an object's colliders, by the physics packages the game has, whose matrix
            // it reads (2D's here too, where the code reads none of it)
            bool box3d = layersSet && HasPackage("Box3D"), box2d = layersSet && HasPackage("Box2D");
            if (layersSet)
                text.Append(LayerColliders(box3d, box2d, layerMatrixLive2D));
            if (layerMatrix2D || box2d || layerMatrixLive2D)
                text.Append("\n// Physics 2D's Layer Collision Matrix: for each layer, a bit for each layer its 2D colliders meet\n// (Physics2D.GetIgnoreLayerCollision)\nnamespace ")
                    .Append(LayerMatrix2DSpace).Append("\n{\n    const int[32] COLLIDES = [").Append(string.Join(", ", Enumerable.Repeat("0xFFFFFFFF", 32))).Append("];\n}\n");
            return text.ToString();
        }

        // The facts file's layers: each layer the code names, and whether it reads an object's layer or the matrix
        string LayerFacts()
        {
            var json = new StringBuilder();
            if (layerNames.Count > 0)
                json.Append(",\n  \"layers\": [").Append(string.Join(",", layerNames.Select(l => "\n    { \"layer\": " + Json(l) + ", \"name\": " + Json(TagIdentifier(l)) + " }"))).Append("\n  ]");
            if (objectLayers)
                json.Append(",\n  \"objectLayers\": true");
            if (layerMatrix)
                json.Append(",\n  \"layerMatrix\": true");
            if (layerMatrix2D)
                json.Append(",\n  \"layerMatrix2D\": true");
            if (layersSet)
                json.Append(",\n  \"layersSet\": true");
            // ...and whether the text names the build's physics steps (Unity.Physics, PhysicsSteps), which the bake
            // declares then, whether or not code sets a layer
            if (physicsStepsNamed)
                json.Append(",\n  \"physicsSteps\": true");
            return json.ToString();
        }

        // UnityEngine.LayerColliders, by the physics packages the game has (`box3d`, `box2d`): the filter of the object's
        // own colliders, its category the layer's bit and its mask what the layer's row of the package's matrix meets and
        // bit 32, the queries', as the build bakes one (unity_physics.inc, unity_layer_filter). A 2D object on Default
        // whose row meets every layer is baked without a filter (physics2d_filter), so it's given one; that comes in at
        // the tick's end, and its colliders are on the layer from the next tick's step. A 3D filter of no category is a
        // collider code turned off (`collider.enabled = false`, Unity.Physics.Switch): it stays off, and comes back on on
        // the object's layer, the new one. A 2D one turned off is the filter's `off` (Unity.Physics2D.Colliders), which
        // the layer leaves as it is. Where the code changes Physics 2D's matrix (`live2D`: Unity.Physics2D.LayerMatrix), a
        // 2D filter meets every layer and is `layered`, as the build bakes every one there: the match's rows say which
        // layers meet. One of a PlatformEffector2D's Collider Mask, whose category has bit 32 too, keeps that mask on every
        // layer (Unity.Physics2D.Platform). The build writes the same text in a Unity
        // project (unity_physics.inc, layer_colliders): change both together.
        static string LayerColliders(bool box3d, bool box2d, bool live2D)
        {
            var text = new StringBuilder();
            text.Append("\n// An object's colliders on the layer code set (UnitySetLayer): the filter of its own entity's, as the build\n" +
                        "// bakes one on its object's layer\nnamespace UnityEngine\n{\n" +
                        "    void LayerColliders(mut World world, Entity entity, int layer)\n    {\n");
            if (box3d)
                text.Append("        if (world.TryGet<Box3D.CollisionFilter>(entity, out var had) && had.category != 0)\n" +
                            "        {\n" +
                            "            world.Edit<Box3D.CollisionFilter>(entity, filter)\n" +
                            "            {\n" +
                            "                filter.category = 1L << layer;\n" +
                            "                filter.mask = (long(UnityEngine.LayerMatrix.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L;\n" +
                            "            }\n" +
                            "        }\n");
            if (box2d && !live2D)
                text.Append("        long mask2D = (long(UnityEngine.LayerMatrix2D.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L;\n" +
                            "        if (world.Has<Box2D.CollisionFilter>(entity))\n" +
                            "        {\n" +
                            "            world.Edit<Box2D.CollisionFilter>(entity, filter)\n" +
                            "            {\n" +
                            "                filter.mask = (filter.category & 0x100000000L) != 0 ? filter.mask : mask2D;\n" +
                            "                filter.category = 1L << layer | (filter.category & 0x100000000L);\n" +
                            "            }\n" +
                            "        }\n" +
                            "        else if (world.Has<Box2D.Body>(entity) || world.Has<Box2D.Part>(entity))\n" +
                            "        {\n" +
                            "            entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = mask2D });\n" +
                            "        }\n");
            if (box2d && live2D)
                text.Append("        if (world.Has<Box2D.CollisionFilter>(entity))\n" +
                            "        {\n" +
                            "            world.Edit<Box2D.CollisionFilter>(entity, filter)\n" +
                            "            {\n" +
                            "                filter.layered = (filter.category & 0x100000000L) == 0;\n" +
                            "                filter.mask = filter.layered ? 0x1FFFFFFFFL : filter.mask;\n" +
                            "                filter.category = 1L << layer | (filter.category & 0x100000000L);\n" +
                            "            }\n" +
                            "        }\n" +
                            "        else if (world.Has<Box2D.Body>(entity) || world.Has<Box2D.Part>(entity))\n" +
                            "        {\n" +
                            "            entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = 0x1FFFFFFFFL, layered = true });\n" +
                            "        }\n");
            return text.Append("    }\n}\n").ToString();
        }

        // Whether the game has a physics package, by the components the build gives its C# (PurrNet.Cheetah.Game.*)
        bool HasPackage(string package) => compilation.GetTypeByMetadataName("PurrNet.Cheetah.Game." + package + ".CollisionFilter") != null;
    }
}
