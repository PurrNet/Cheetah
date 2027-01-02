// C#'s types as Purr's.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        string TypeName(ITypeSymbol type, SyntaxNode at)
        {
            if (type == null)
                return "int";
            switch (type.SpecialType)
            {
                case SpecialType.System_Void: return "void";
                case SpecialType.System_Single: return "float";
                case SpecialType.System_Double: return "double";
                case SpecialType.System_Int32: return "int";
                case SpecialType.System_Int64: return "long";
                case SpecialType.System_Byte: return "byte";
                case SpecialType.System_Boolean: return "bool";
                case SpecialType.System_Char: return "char";
                case SpecialType.System_String: return "string";
                case SpecialType.System_UInt16:
                case SpecialType.System_UInt32:
                case SpecialType.System_UInt64:
                case SpecialType.System_Int16:
                case SpecialType.System_SByte:
                    return TypeRefused(type, at, $"Use `{(type.SpecialType == SpecialType.System_UInt64 ? "long" : "int")}`.");
            }
            if (type is ITypeParameterSymbol parameter)
                return parameter.Name;
            // Code kept in a collection (`List<Action>`, `Action[]`): which method an element holds can't be known
            // when the game is compiled (Identity.Events.Code)
            if (CodeInCollection(type))
                return CodeCollectionRefused(type, at);
            // An array with no length said is a list (Lowerer.Arrays.cs): what a query of Unity's Physics gives too
            // (`List<UnityRaycastHit>`, Unity.Physics.Queries)
            if (IsUnityBuffer(type) && at.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax entry &&
                model.GetDeclaredSymbol(entry) is IMethodSymbol method && IsNativeEntry(method))
                return "List<" + TypeName(NativeElement(type), at) + ">";
            if (HoldsNull(type) is string held)
                return TypeRefused(type, at, held);
            if (type is IArrayTypeSymbol array)
                return array.Rank == 1
                    ? "List<" + TypeName(array.ElementType, at) + ">"
                    : ArrayOfManyType(array, at); // (Lowerer.Arrays.Many.cs)
            if (!(type is INamedTypeSymbol named))
                return TypeRefused(type, at, null);

            if (named.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T)
                return TypeName(named.TypeArguments[0], at) + "?";
            // A tuple is a generic struct of the simulation's (Lowerer.Forms.Tuples.cs)
            if (named.IsTupleType)
                return TupleType(named, at);
            if (named.IsRecord && named.IsValueType)
                return TypeRefused(type, at, $"Declare it as `public struct {named.Name}` with its fields.");
            // ...and SimulatedIdentity itself any entity (Identity.Objects)
            if (IsIdentityBase(named))
                return "Entity";
            // A value of an identity's type names an entity: a reference (the component itself is named where code
            // is handed one: ComponentName)
            if (IsIdentity(named))
                return "Entity<" + ComponentName(named) + ">";
            // ...and one of an interface that classes of the simulation implement names an entity of any of them
            // (Identity.Interfaces)
            if (IsSimulatedInterface(named))
                return "Entity";
            // A class of a closed hierarchy of the game's data, or its interface: the root's struct (Lowerer.Values.Hierarchy.cs)
            if (FamilyOf(named) is Family family)
            {
                if (family.Why != null)
                {
                    Report(at?.GetLocation() ?? Location.None, "PCS0300", ClassRefused(named));
                    return "int";
                }
                Reach(family.Root);
                return Reference(family.Root);
            }
            // One of the package's own physics components kept as a value (TwinOf), as Unity's of its name is: a
            // PurrRigidbody a reference to the entity that has the body (Unity.Physics.Kept), a joint its entity
            if (Joint2DTypeName(named) is string joint2D)
                return joint2D;
            if (TwinOf(named) != null || IsKeptBody(named))
                return JointTypeName(named) ?? "Entity<" + ComponentName(named) + ">";
            // A tile asset, and the values Unity's tilemaps are set with (Unity.Tilemaps)
            if (TileTypeName(named) is string tiles)
                return tiles;
            // A Unity Scene is one more than the asset number of the scene it names, 0 for none (Identity.Scenes)
            if (IsSceneValue(named))
                return "int";
            if (IsUnity(named))
                return UnityTypeName(named, at);
            if (IsGodot(named))
                return GodotTypeName(named, at);
            // A touch's phase as the Input System numbers it (Identity.Touch)
            if (IsTouchPhase(named))
                return "int";
            // A vector of bools is a vector of 1s and 0s in code (Lowerer.Unity.Masks.cs); as a field it is refused
            if (MaskSize(named) is int parts && parts > 0 && !namingField)
                return "int" + parts;
            if (IsMathematics(named))
                return PurrMathematics.Contains(named.Name) ? named.Name : TypeRefused(type, at, named.Name.StartsWith("bool", StringComparison.Ordinal)
                    ? $"It can be a local or a parameter, but not a field. Use a `bool` for each part: `public bool x, y{(named.Name == "bool2" ? "" : named.Name == "bool3" ? ", z" : ", z, w")};`"
                    : "Use float2 to float4, int2 to int4, double2 to double4, quaternion, or a square matrix like float4x4.");
            if (IsCollection(named, "List"))
                return "List<" + TypeName(named.TypeArguments[0], at) + ">";
            // A map's key and a set's element are found by what they are, and a class of the game's data by which
            // object it is (Lowerer.Data.cs)
            if ((IsCollection(named, "Dictionary") || IsCollection(named, "HashSet")) && named.TypeArguments[0] is INamedTypeSymbol key && IsDataClass(key))
                return TypeRefused(type, at, $"A `{key.Name}` can't be a {(IsCollection(named, "HashSet") ? "HashSet item" : "Dictionary key")}. Use a field like its `id` instead: `{(IsCollection(named, "HashSet") ? "HashSet<int>" : "Dictionary<int, ...>")}`.");
            // A map's key and a set's element are the handle alone, compared and kept as an Entity is: a reference
            // there is a plain `Entity` (Purr refuses `Entity<Enemy>` as a key), said to be its class where it is read out
            if (IsCollection(named, "Dictionary"))
                return "Map<" + KeyName(named.TypeArguments[0], at) + ", " + TypeName(named.TypeArguments[1], at) + ">";
            if (IsCollection(named, "HashSet"))
                return "Set<" + KeyName(named.TypeArguments[0], at) + ">";
            // A list in a struct of the simulation's, written into the game where one is used (Lowerer.Collections.cs)
            if (IsQueue(named) || IsStack(named))
                return QueueOrStackType(named, at);
            // .NET's other collections, and their interfaces: what to write (Lowerer.Collections.Methods.cs)
            if (CollectionTypeRefused(named) is string collection)
            {
                if (named.ContainingType == null)
                    return TypeRefused(type, at, collection);
                Report(at?.GetLocation() ?? Location.None, "PCS0300", collection);
                return "int";
            }
            // Text that grows (Lowerer.Text.cs)
            if (IsBuilder(named) && SayCopies)
                return BuilderType();
            if (IsBuilder(named))
                return at?.Parent is Microsoft.CodeAnalysis.CSharp.Syntax.ParameterSyntax || at is Microsoft.CodeAnalysis.CSharp.Syntax.ParameterSyntax
                    ? TypeRefused(type, at, "A StringBuilder parameter is a copy here. Return a `string` and append it in the caller.")
                    : "string";
            // (Purr's Action takes nothing: one with a value is a Func there, which gives none)
            if (named.ContainingNamespace?.ToDisplayString() == "System" && (named.Name == "Action" || named.Name == "Func"))
                return named.TypeArguments.Length == 0 ? named.Name
                    : "Func<" + string.Join(", ", named.TypeArguments.Select(t => TypeName(t, at)).Concat(named.Name == "Action" ? new[] { "void" } : new string[0])) + ">";
            // A delegate of the game's (one with a `ref` parameter, which C#'s Func can't say): Purr's Func, `mut` there
            if (named.TypeKind == TypeKind.Delegate && named.DelegateInvokeMethod is IMethodSymbol invoke)
                return "Func<" + string.Join(", ", invoke.Parameters.Select(p => (p.RefKind == RefKind.Ref ? "mut " : "") + TypeName(p.Type, at))
                    .Concat(new[] { invoke.ReturnsVoid ? "void" : TypeName(invoke.ReturnType, at) })) + ">";
            if (IsPurr(named, "PurrTask") && KeptTask(named, at) is string kept)
                return kept;
            if (IsPurr(named, "Query") || IsResultType(named) || IsPurr(named, "PurrTask"))
                return TypeRefused(type, at, $"Use a {named.Name} only where it belongs: a Query as a parameter, a Result or a PurrTask as a return type.");
            // A touch in Unity's words is a physics package's event (Lowerer.Touches.cs)
            if (TouchHeard(named) is string heard)
                return heard;
            if (GeometryTypeName(named) is string geomType)
                return geomType;
            if (NavigationTypeName(named) is string navType)
                return navType;
            if (ChunksTypeName(named) is string chunkType)
                return chunkType;
            if (BehaviorTreeTypeName(named) is string btType)
                return btType;
            // A player's camera, as every input of a game in Unity carries it: the simulation's own name, so a game's
            // PlayerCamera class keeps its name
            if (IsPurr(named, "PlayerCamera"))
                return "PurrPlayerCamera";
            if (IsCarDrive(named)) // (Unity.Physics.Cars)
                return CarDriveEnum;
            if (IsPurrApi(named))
                return named.Name + Generic(named, at);
            if (named.TypeKind == TypeKind.Enum || named.TypeKind == TypeKind.Struct)
            {
                if (named.DeclaringSyntaxReferences.Length == 0 && !IsGenerated(named))
                    return TypeRefused(type, at, null);
                if (IsRow(named))
                    return TypeRefused(type, at, $"`{named.Name}` is a query row. Use `Query<{named.Name}>` as a parameter and loop over it with `foreach`.");
                Reach(named);
                ReachCompared(named.TypeParameters, named.TypeArguments); // (Lowerer.Parts.cs)
                return Reference(named) + Generic(named, at);
            }
            // A ScriptableObject of the game's names one of its assets, a row of the build's data (ScriptableObjects)
            if (IsAssetClass(named))
            {
                Reach(named);
                return Reference(named);
            }
            if (named.TypeKind == TypeKind.Class && named.DeclaringSyntaxReferences.Length > 0)
            {
                // The game's own data, kept as a value (Lowerer.Data.cs)
                if (IsDataClass(named))
                {
                    Reach(named);
                    return Reference(named);
                }
                {
                    Report(at?.GetLocation() ?? Location.None, "PCS0300", ClassRefused(named));
                    return "int";
                }
            }
            if (IsEnumerator(named))
                return TypeRefused(type, at, "Store the started coroutine instead: `Coroutine routine = StartCoroutine(M());`.");
            return TypeRefused(type, at, null);
        }

        // The types of Unity.Mathematics that Purr has, by the same names (compiler/src/types.c).
        static readonly HashSet<string> PurrMathematics = new HashSet<string>
        {
            "float2", "float3", "float4", "int2", "int3", "int4", "double2", "double3", "double4", "quaternion",
            "float2x2", "float3x3", "float4x4", "double2x2", "double3x3", "double4x4",
        };

        string KeyName(ITypeSymbol type, SyntaxNode at)
        {
            if (IsIdentity(type))
                return "Entity";
            string name = TypeName(type, at);
            // What Purr finds a key by: a whole number, an enum, a reference, text
            if (type.IsValueType && type.TypeKind != TypeKind.Enum && !(type is ITypeParameterSymbol) && !(name is "int" or "long" or "char" or "int2" or "int3" or "int4" or "PlayerID" or "string") && !name.StartsWith("Entity", System.StringComparison.Ordinal))
                Report(at?.GetLocation() ?? Location.None, "PCS0300", $"A `{type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}` can't be a dictionary's key or in a set in simulated code. "
                    + "Use an int, long, char, Vector2Int, Vector3Int, enum, string or a reference" + (type.TypeKind == TypeKind.Struct && type.SpecialType == SpecialType.None ? ", made of its fields: `x * 1000 + y`." : "."));
            return name;
        }

        string Generic(INamedTypeSymbol type, SyntaxNode at) =>
            type.TypeArguments.Length == 0 ? "" : "<" + string.Join(", ", type.TypeArguments.Select(t => TypeName(t, at))) + ">";

        // Said once at the name declared with it (a local, a parameter, what a method gives, a struct's field)
        string CodeCollectionRefused(ITypeSymbol type, SyntaxNode at)
        {
            var named = (at is Microsoft.CodeAnalysis.CSharp.Syntax.TypeSyntax ? at.Parent : at) switch
            {
                Microsoft.CodeAnalysis.CSharp.Syntax.ParameterSyntax p => $"`{p.Identifier.ValueText}`",
                Microsoft.CodeAnalysis.CSharp.Syntax.VariableDeclarationSyntax v when v.Variables.Count > 0 => $"`{v.Variables[0].Identifier.ValueText}`",
                Microsoft.CodeAnalysis.CSharp.Syntax.MethodDeclarationSyntax m => $"What `{m.Identifier.ValueText}` gives",
                _ => "This",
            };
            if (at == null)
                Report(Location.None, "PCS0583", CodeCollectionSaid(named, type, ""));
            else if (codeCollectionsSaid.Add(at.GetLocation()))
                Report(at, "PCS0583", CodeCollectionSaid(named, type, ""));
            return "int";
        }

        readonly HashSet<Location> codeCollectionsSaid = new HashSet<Location>();

        // A dictionary's entry where a value goes (`scores.MaxBy(e => e.Value)`, `ToList()`): what goes through the keys
        string EntryRefused(ITypeSymbol type, SyntaxNode at)
        {
            if (!(type is INamedTypeSymbol { Name: "KeyValuePair" }) || type.ContainingNamespace?.ToDisplayString() != "System.Collections.Generic") return null;
            string map = "scores"; // ...or the chain's own
            for (var e = at as Microsoft.CodeAnalysis.CSharp.Syntax.ExpressionSyntax; e != null;)
            {
                if (model.GetTypeInfo(e).Type is INamedTypeSymbol { Name: "Dictionary" } && IsPlace(e))
                {
                    map = e.ToString();
                    break;
                }
                e = e switch
                {
                    Microsoft.CodeAnalysis.CSharp.Syntax.InvocationExpressionSyntax call => call.Expression,
                    Microsoft.CodeAnalysis.CSharp.Syntax.MemberAccessExpressionSyntax member => member.Expression,
                    _ => null,
                };
            }
            return $"A dictionary's entry can't be kept in simulated code. Go through the keys: `{map}.Keys.OrderByDescending(key => {map}[key])`, then `First()`, `Take(3)` or `ToList()`.";
        }

        // What to write instead of a collection whose items may be null (`List<int?>`, `float?[]`), which none of the
        // simulation's hold: null for any other type
        static string HoldsNull(ITypeSymbol type)
        {
            var held = type is IArrayTypeSymbol array ? array.ElementType
                : type is INamedTypeSymbol { TypeArguments: { Length: > 0 } of } named
                    && (IsCollection(named, "List") || IsCollection(named, "Dictionary") || IsQueue(named) || IsStack(named)) ? of[of.Length - 1] : null;
            if (!(held is INamedTypeSymbol one) || one.OriginalDefinition.SpecialType != SpecialType.System_Nullable_T)
                return null;
            string value = one.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            string kind = type is IArrayTypeSymbol ? "An array" : "A " + type.Name;
            string instead = type is IArrayTypeSymbol many ? "Slot[" + new string(',', many.Rank - 1) + "]"
                : type.Name == "Dictionary" ? $"Dictionary<{((INamedTypeSymbol)type).TypeArguments[0].ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}, Slot>" : type.Name + "<Slot>";
            return $"{kind} can't hold null. Put the value in a struct, `public struct Slot {{ public {value} value; }}`, and use `{instead}`.";
        }

        string TypeRefused(ITypeSymbol type, SyntaxNode at, string why)
        {
            // An array of several dimensions as C# writes it (`int[,]`), where Roslyn shows `int[*,*]`
            var message = NavigationWords(type, $"`{type.Name}`") ?? EntryRefused(type, at)
                ?? $"`{type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat).Replace("*", "")}` isn't supported in simulated code. " + (why ?? "Use numbers, bool, char, string, vectors, List<T>, Dictionary<K, V>, HashSet<T>, or your own structs and enums.");
            Report(at?.GetLocation() ?? Location.None, "PCS0300", message);
            return "int";
        }
    }
}
