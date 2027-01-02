// .NET's types Purr has too (text, lists, maps, sets, nullables), Purr's own API's special forms (Spawn, Local.Spawn,
// Remove<T>, results, commands), and the tasks and results the C# spelling uses.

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
        static readonly HashSet<string> TextMethods = new HashSet<string>(StringComparer.Ordinal)
        {
            "Contains", "EndsWith", "IndexOf", "Replace", "StartsWith", "Substring", "Split", "ToBytes", "ToUpper", "ToLower", "Trim",
            "TrimStart", "TrimEnd", "PadLeft", "PadRight", "Insert", "LastIndexOf",
        };

        static readonly HashSet<string> ListMethods = new HashSet<string>(StringComparer.Ordinal)
        {
            "Add", "Insert", "RemoveAt", "Clear", "Contains", "IndexOf", "Remove",
        };

        // A member of .NET's or Purr's own that Purr writes its own way, or null for the plain `receiver.name`.
        string LibraryMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            string name = symbol.Name;
            string receiver() => Expression(m.Expression);

            if (owner?.Name == "PurrCommands")
                return symbol is IMethodSymbol handed ? CommandReference(handed) : name;
            if (IsPurr(owner, "Visibility") && name == "Group")
                return receiver() + ".group";
            // Godot's PlayerCamera says the simulation's PurrPlayerCamera by Godot's names (Unity's are its own), and
            // by Godot's meanings: the input's camera is Unity's convention, so Godot's looks
            // along its -z and its Size is the whole height
            if (IsPurr(owner, "PlayerCamera") && GodotPlayerCamera.TryGetValue(name, out var cameraField))
                return name == "Rotation" ? "PurrCameraLookingBack(" + receiver() + ".rotation)"
                    : name == "Size" ? "(" + receiver() + ".orthographicSize * 2.0)"
                    : receiver() + "." + cameraField;
            // Godot's TrackedTransform names the simulation's fields as C# does (Unity's are its own)
            if (IsPurr(owner, "TrackedTransform") && name is "Position" or "Rotation")
                return receiver() + "." + name.ToLowerInvariant();
            if (IsPurr(owner, "Random") && symbol.IsStatic)
                return Roll(name, null, m);
            if (owner?.SpecialType == SpecialType.System_String)
            {
                if (name == "Length")
                    return receiver() + ".length";
                if (name == "Empty")
                    return "\"\"";
            }
            if (owner?.SpecialType == SpecialType.System_Array && ManyMember(m, name) is string many)
                return many;
            // A dictionary's Keys.Count, a list's Capacity (Lowerer.Collections.Methods.cs)
            if (CollectionMember(m, symbol) is string collection)
                return collection;
            if (owner != null && (IsCollection(owner, "List") || IsCollection(owner, "Dictionary") || IsCollection(owner, "HashSet")) && name == "Count")
                return receiver() + ".count";
            if (owner != null && (IsQueue(owner) || IsStack(owner)) && name == "Count")
                return receiver() + ".Count()";
            if (IsBuilder(owner) && name == "Length")
                return receiver() + BuilderText + ".length";
            if ((owner?.SpecialType == SpecialType.System_Array || IsUnityBuffer(owner)) && name == "Length")
                return receiver() + ".count";
            if (owner != null && owner.Name == "KeyValuePair" && owner.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic")
                return receiver() + "." + name.ToLowerInvariant();
            if (owner?.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T)
            {
                if (name == "HasValue")
                    return "(" + receiver() + " != null)";
                if (name == "Value")
                    return receiver() + "!";
            }
            if (owner != null && (owner.SpecialType == SpecialType.System_Int32 || owner.SpecialType == SpecialType.System_Single) && symbol is IFieldSymbol constant && constant.HasConstantValue)
            {
                return constant.ConstantValue switch
                {
                    // The least int has no decimal literal of its own (2147483648 is a long, and so is its negative):
                    // `0x80000000`, its bits (WholeNumber, Lowerer.Forms.cs)
                    int i => WholeNumber(i),
                    float f when !float.IsInfinity(f) && !float.IsNaN(f) => Number(f, true),
                    float f when float.IsInfinity(f) => Infinity(m, "float." + name, f < 0),
                    _ => Refused(m, $"`{owner.Name}.{name}` isn't supported in simulated code, which has no infinity or NaN."),
                };
            }
            // `Math.PI`, `Math.E` (Lowerer.SystemMath.cs)
            if (IsSystemMath(owner) && symbol is IFieldSymbol { HasConstantValue: true } number)
                return number.ConstantValue is double d ? Number(d, false) + "d" : Number((float)number.ConstantValue, true);
            if (owner != null && IsDotNet(owner))
                return Refused(m, $"`{owner.Name}.{name}` is a .NET API and isn't available in simulated code.");
            return null;
        }

        // The command a method of the generated PurrCommands sends (Generator.cs, Write), as code here names it: the
        // [Command] of its namespace with its name that passes what it takes. Its own name where there is none (C#'s
        // error, or one written in Purr).
        string CommandReference(IMethodSymbol sends)
        {
            sends = (sends.ReducedFrom ?? sends).OriginalDefinition;
            if (!commandsSent.TryGetValue(sends, out var command))
            {
                var passed = sends.Parameters.Skip(sends.IsExtensionMethod ? 1 : 0).ToList();
                IEnumerable<INamedTypeSymbol> within(INamespaceOrTypeSymbol of) => of.GetTypeMembers().SelectMany(t => new[] { t }.Concat(within(t)));
                commandsSent[sends] = command = within(sends.ContainingType.ContainingNamespace)
                    .Where(t => Same(t.ContainingAssembly, sends.ContainingAssembly))
                    .SelectMany(t => t.GetMembers(sends.Name)).OfType<IMethodSymbol>()
                    .FirstOrDefault(m => m.IsStatic && Generator.IsCommand(m) && m.Parameters.Where(Generator.IsPayload).Select(p => p.Type)
                        .SequenceEqual(passed.Select(p => p.Type), SymbolEqualityComparer.Default));
            }
            return command == null ? sends.Name : Reference(command);
        }

        readonly Dictionary<IMethodSymbol, IMethodSymbol> commandsSent = new Dictionary<IMethodSymbol, IMethodSymbol>(SymbolEqualityComparer.Default);

        // A call of .NET's or Purr's own that Purr writes its own way, or null for the plain call.
        string LibraryCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            string name = method.Name;
            var args = call.ArgumentList.Arguments;
            var receiver = (call.Expression as MemberAccessExpressionSyntax)?.Expression;
            string target() => receiver != null ? Expression(receiver) : "";
            // .NET's own for an array, which is a list here (Lowerer.Arrays.cs)
            if (ArrayCall(call, method) is string array)
                return array;
            // `Enum.GetValues(typeof(Kind))` (Lowerer.Arrays.Whole.cs)
            if (EveryValue(call, model) is INamedTypeSymbol every)
                return EveryValueText(call, every);
            // ...and an enum's names (Lowerer.Enums.cs)
            if (EnumCall(call, method) is string named)
                return named;

            if (owner?.Name == "PurrCommands")
            {
                // `entity.Fire(2)`, and the same written `PurrCommands.Fire(entity, 2)`
                if (method.ReducedFrom != null && receiver != null)
                    return target() + "." + CommandReference(method) + "(" + Arguments(call) + ")";
                if (method.IsExtensionMethod && args.Count > 0 && args[0].NameColon == null)
                    return Operand(args[0].Expression) + "." + CommandReference(method) + "(" + string.Join(", ", args.Skip(1).Select(Argument)) + ")";
                return CommandReference(method) + "(" + Arguments(call) + ")";
            }

            if (IsResultType(owner))
            {
                switch (name)
                {
                    case "Try": return "try " + target();
                    case "Or": return target() + " ?? " + Expression(args[0].Expression);
                    case "OrDefault": return target() + "!";
                    case "TryGet": return target() + " is " + TypeName(owner.TypeArguments[0], call) + " " + OutName(args[0]);
                    case "Failed" when args.Count == 1: return target() + " is " + TypeName(owner.TypeArguments.Last(), call) + " " + OutName(args[0]);
                    case "Is": return target() + " is " + Expression(args[0].Expression);
                    case "Succeeded": return "!(" + target() + " is " + TypeName(owner.TypeArguments.Last(), call) + ")";
                }
            }
            if (IsPurr(owner, "Random") && method.IsStatic)
                return Roll(name, method, call);
            if (IsPurrApi(method))
            {
                if (name == "Spawn" && (owner.Name == "Match" || IsIdentityBase(owner)) && args.Any(a => IsChunkStruct(model.GetTypeInfo(a.Expression).Type)))
                {
                    var parts = new List<string>();
                    foreach (var a in args)
                    {
                        if (IsChunkStruct(model.GetTypeInfo(a.Expression).Type))
                            parts.Add("Visibility { group = " + Expression(a.Expression) + ".group }");
                        else
                            parts.Add(Expression(a.Expression));
                    }
                    return "Spawn(" + string.Join(", ", parts) + ")";
                }
                switch (owner.Name)
                {
                    // input.jump.Down() is Purr's input.jump.down: the bool against the previous tick
                    case "InputEdges":
                        return Expression(receiver ?? call.ArgumentList.Arguments[0].Expression) + "." + name.ToLowerInvariant();
                    case "Results" when name == "Fail":
                        return Refused(call, "`Fail(...)` must be returned: `return Fail(error);`");
                    case "Colors" when name == "Of":
                        return "Color(" + Arguments(call) + ")";
                    case "Local" when name == "Spawn":
                        return "local Spawn(" + Arguments(call) + ")";
                    case "EntityOperations" when name == "Remove":
                        return target() + ".Remove(" + TypeName(method.TypeArguments[0], call) + ")";
                    case "Query" when name == "Indexed":
                        return Refused(call, "`Indexed()` only works in a loop: `foreach (var o in others.Indexed())`.");
                }
                return null;
            }

            if (owner?.SpecialType == SpecialType.System_String || method.ReducedFrom?.ContainingType.SpecialType == SpecialType.System_String)
            {
                if (method.IsStatic && name == "IsNullOrEmpty")
                    return "(" + OperandText(Expression(args[0].Expression)) + ".length == 0)";
                if (method.IsStatic && name == "IsNullOrWhiteSpace")
                    return "(" + OperandText(Expression(args[0].Expression)) + ".Trim().length == 0)";
                // A format with its values in their places (Lowerer.Text.cs)
                if (method.IsStatic && name == "Format" && args.Count >= 1 && model.GetTypeInfo(args[0].Expression).Type?.SpecialType == SpecialType.System_String)
                {
                    var parts = new TextParts();
                    return !Formatted(parts, call, 0) ? "\"\"" : parts.Unheld ? Unheld(call) : parts.ToString();
                }
                // The simulation's text has one case rule on every machine: ASCII's letters
                if (!method.IsStatic && args.Count == 0 && (name == "ToUpperInvariant" || name == "ToLowerInvariant"))
                    return target() + "." + name.Substring(0, 7) + "()";
                // (What Purr's text has by another name or in other words, Lowerer.Text.Methods.cs)
                if (TextCall(call, method, target) is string worded)
                    return worded;
                if (!method.IsStatic && TextMethods.Contains(name))
                    return target() + "." + name + "(" + Arguments(call) + ")";
                // `a.CompareTo(b)`, `string.Compare(a, b)`, `string.CompareOrdinal(a, b)`: ordinal (Lowerer.Linq.Order.cs)
                if (TextOrder(call, method, target) is string ordered)
                    return ordered;
                return Refused(call, $"`string.{name}` has no simulated version. Use methods like Contains, IndexOf, Substring, Replace, Split, Trim, ToUpper or `$\"...\"`.");
            }
            // C#'s three-way comparison, of numbers and of `comparable` type parameters: Purr compares with < and >.
            // (One the game wrote is a method like any other)
            if (name == "CompareTo" && args.Count == 1 && receiver != null && !IsGames(method))
            {
                string a = target(), b = Expression(args[0].Expression);
                return "(" + a + " < " + b + " ? -1 : " + a + " > " + b + " ? 1 : 0)";
            }
            // (Lowerer.Chars.cs, Lowerer.SystemMath.cs)
            if (method.IsStatic && (CharCall(call, method) ?? SystemMathCall(call, method)) is string worked)
                return worked;
            if (IsBuilder(owner))
                return BuilderCall(call, method, target);
            // (One that is no override hides C#'s, and is called as any method of the value's is)
            if (name == "ToString" && args.Count == 0 && receiver != null && !(IsGames(method) && !method.IsOverride && (owner.TypeKind == TypeKind.Struct || IsDataClass(owner))))
            {
                var says = OwnToString(owner, call);
                if (inDefault && ItsToString(owner) != null) // (a constant, which runs no method and takes no `$"..."`)
                {
                    if (says != null)
                        SaysItsFields(says, call);
                    return "(\"\" + " + target() + ")";
                }
                if (says == null)
                    return MissingText(receiver) != null ? TextPart(receiver) : "$\"{" + target() + "}\"";
            }
            // `x.ToString("F1")`: the simulation's own format, the same characters on every machine (Lowerer.Text.cs)
            if (receiver != null && FormattedNumber(call, method, target) is string formatted)
                return formatted;
            if ((owner?.SpecialType == SpecialType.System_Int32 || owner?.SpecialType == SpecialType.System_Single) && method.IsStatic)
            {
                // `float.IsInfinity(best)`: whether a float is at or past the largest one (Lowerer.Small.cs)
                if (owner.SpecialType == SpecialType.System_Single && args.Count == 1 && InfinityTest(call, name) is string asked)
                    return asked;
                if (name == "TryParse" && args.Count == 2 && IsText(model.GetTypeInfo(args[0].Expression).Type))
                    return NumberParse(TypeName(owner, call)) + "(" + Arguments(call) + ")"; // (Lowerer.Enums.cs)
                return Refused(call, $"`{owner.Name}.{name}` has no simulated version. Read numbers with `{owner.Name}.TryParse(text, out var value)`.");
            }
            // Ranges, TryDequeue, a set's comparisons, a dictionary's Remove with the value (Lowerer.Collections.Methods.cs)
            if (owner != null && CollectionCall(call, method, target) is string collection)
                return collection;
            if (owner != null && IsCollection(owner, "List"))
            {
                if (ListMethods.Contains(name))
                    return target() + "." + name + "(" + Arguments(call) + ")";
                // A list as an array is a copy of it: the simulation's lists are values
                if (name == "ToArray" && args.Count == 0)
                    return Copied(target());
                // The loops a statement is (Lowerer.Collections.cs), where they are no statement of their own
                if (LoopsAsStatement(method, call) || name == "Sort" || name == "Reverse")
                    return LoopRefused(call, method);
                return Refused(call, $"`List.{name}` has no simulated version. Use a loop.");
            }
            // (GetValueOrDefault is .NET's extension of every dictionary)
            if (owner != null && IsCollection(owner, "Dictionary")
                || method.ReducedFrom != null && owner?.Name == "CollectionExtensions" && receiver != null && IsCollection(model.GetTypeInfo(receiver).Type, "Dictionary"))
            {
                switch (name)
                {
                    case "ContainsKey": return target() + ".Has(" + Arguments(call) + ")";
                    // A list it hands out that the code changes after is the map's own slot (Lowerer.Collections.Slots.cs)
                    case "TryGetValue" when MapSlot(call) is string slot: return slot;
                    // (Into an element, or a part of one: a function of the simulation's own writes those where they are)
                    case "TryGetValue" when args.Count == 2 && !(args[1].Expression is DeclarationExpressionSyntax) && Chain(args[1].Expression).Any(part => part is ElementAccessExpressionSyntax):
                        return Use("MapTryGet", MapTryGetCode) + "(" + target() + ", " + Arguments(call) + ")";
                    case "TryGetValue": return target() + ".TryGet(" + Arguments(call) + ")";
                    case "Remove" when args.Count == 1: return target() + ".Remove(" + Arguments(call) + ")";
                    case "Clear": return target() + ".Clear()";
                    case "Add": return Refused(call, "Use `map[key] = value;` instead of `Add` here.");
                    // A key that is not there reads as the type's zero in the simulation: what .NET's default is
                    case "GetValueOrDefault" when args.Count == 1: return target() + "[" + Arguments(call) + "]";
                    // (what is given where there is none is worked out either way in C#)
                    case "GetValueOrDefault" when args.Count == 2 && args.All(argument => IsKept(argument.Expression)) && receiver != null && IsKept(receiver):
                        return "(" + target() + ".Has(" + Expression(args[0].Expression) + ") ? " + target() + "[" + Expression(args[0].Expression) + "] : " + Expression(args[1].Expression) + ")";
                    case "GetValueOrDefault" when args.Count == 2:
                        // (Read, so that what it calls is known to be called)
                        Arguments(call);
                        return RefuseAt(call, "PCS0551", $"Store `{Short(!IsKept(args[0].Expression) ? args[0].Expression : receiver != null && !IsKept(receiver) ? receiver : args[1].Expression)}` in a local before calling `GetValueOrDefault`.");
                    // (Of values `==` compares, Lowerer.Collections.Methods.cs writes it)
                    case "ContainsValue": return RefuseAt(call, "PCS0551", $"`ContainsValue` can't compare `{((INamedTypeSymbol)owner).TypeArguments[1].ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}` values. Loop and compare a field: `foreach (var entry in map) if (entry.Value.id == wanted.id) ...`");
                }
                return Refused(call, $"`Dictionary.{name}` has no simulated version. Use `map[key]`, ContainsKey, TryGetValue, Remove, Clear or `foreach`.");
            }
            if (owner != null && IsCollection(owner, "HashSet"))
            {
                switch (name)
                {
                    case "Add": case "Remove": case "Clear": return target() + "." + name + "(" + Arguments(call) + ")";
                    case "Contains": return target() + ".Has(" + Arguments(call) + ")";
                }
                if (LoopsAsStatement(method, call))
                    return LoopRefused(call, method);
                return Refused(call, $"`HashSet.{name}` has no simulated version. Use Add, Contains, Remove, Clear, UnionWith, ExceptWith or `foreach`.");
            }
            if (owner != null && (IsQueue(owner) || IsStack(owner)))
                return QueueOrStackCall(call, method, target);
            if (owner?.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T && name == "GetValueOrDefault" && args.Count == 0)
                return target() + "!";
            // The value, or the one given where there is none: Purr's `??`, which works the other out only where
            // it is needed, so the other is one that is the same worked out or not
            if (owner?.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T && name == "GetValueOrDefault" && args.Count == 1)
                return IsKept(args[0].Expression) ? "(" + target() + " ?? " + Arguments(call) + ")"
                    : Refused(call, $"Store `{args[0].Expression}` in a local before calling `GetValueOrDefault`, or use `x ?? {args[0].Expression}`.");
            if (owner != null && IsDotNet(owner) && InPlaceOf(call, owner, name) is string instead)
                return Refused(call, $"`{owner.Name}.{name}` isn't available in simulated code. {instead}");
            if (owner != null && IsDotNet(owner))
                return Refused(call, $"`{owner.Name}.{name}` is a .NET API and isn't available in simulated code. Use `math`, `Mathf` or another `PurrNet.Cheetah` API.");
            return null;
        }

        // What to write in place of .NET's `Convert` and `HashCode`, by what they are handed. Null for any other.
        string InPlaceOf(InvocationExpressionSyntax call, INamedTypeSymbol owner, string name)
        {
            var args = call.ArgumentList.Arguments;
            if (owner.Name == "HashCode")
                return "It gives another number each time the game starts. Write your own: `" + (args.Count > 1 ? HashesTogether(args.Select(a => a.Expression)) : "a * 31 + b") + "`.";
            if (owner.Name != "Convert" || args.Count != 1)
                return null;
            var given = args[0].Expression;
            var type = model.GetTypeInfo(given).Type;
            string value = given is BinaryExpressionSyntax || given is ConditionalExpressionSyntax ? "(" + given + ")" : given.ToString();
            if (name == "ToString")
                return $"Write `$\"{{{value}}}\"`.";
            string to = name switch { "ToInt32" => "int", "ToInt64" => "long", "ToByte" => "byte", "ToSingle" => "float", "ToDouble" => "double", _ => null };
            if (to == null || type == null)
                return null;
            if (IsText(type))
                return $"Read the number with `{(to is "float" or "double" ? "float" : "int")}.TryParse({given}, out var value)`.";
            if (type.SpecialType == SpecialType.System_Boolean)
                return $"Write `{value} ? 1 : 0`.";
            return type.SpecialType is SpecialType.System_Single or SpecialType.System_Double && to is "int" or "long" or "byte"
                ? $"Write `({to})Math.Round({given})` for the nearest whole number, or `({to}){value}` to drop the decimals." : $"Write `({to}){value}`.";
        }

        // Rolls on the type, written with Unity's names (Purr's own can't sit beside the generator's on one C# struct):
        // Range(int, int) leaves its max out as NextInt does, Range(float, float) is NextFloat's.
        string Roll(string name, IMethodSymbol method, SyntaxNode at)
        {
            var args = at is InvocationExpressionSyntax call ? string.Join(", ", call.ArgumentList.Arguments.Select(a => Expression(a.Expression))) : "";
            // Unity's names, and Godot's of the same members (PurrNet.Cheetah.Random.Value), each lowered here
            switch (char.ToLowerInvariant(name[0]) + name.Substring(1))
            {
                case "range" when method != null:
                    return (method.Parameters[0].Type.SpecialType == SpecialType.System_Int32 ? "Random.NextInt(" : "Random.NextFloat(") + args + ")";
                case "nextInt" when method?.Parameters.Length == 0: return "Random.NextInt()";
                case "nextFloat" when method?.Parameters.Length == 0:
                case "value": return "Random.NextFloat()";
                case "onUnitSphere": return "Random.NextFloat3Direction()";
                // A point anywhere inside, each as likely as any other: a direction, and how far along it by the root
                // (the cube root, in a sphere) of a roll, which is what spreads points evenly over an area (a volume)
                case "insideUnitCircle": return "(Random.NextFloat2Direction() * Math.Sqrt(Random.NextFloat()))";
                case "insideUnitSphere": return "(Random.NextFloat3Direction() * Math.Pow(Random.NextFloat(), 0.33333334))";
                case "rotation":
                case "rotationUniform": return "Random.NextQuaternionRotation()";
            }
            return Refused(at, $"`Random.{name}` isn't supported in simulated code. Use Range, value, insideUnitCircle, insideUnitSphere, onUnitSphere or rotation, or create a generator with `new Random(seed)`.");
        }

        string OutName(ArgumentSyntax a) =>
            a.Expression is DeclarationExpressionSyntax d && d.Designation is SingleVariableDesignationSyntax single ? single.Identifier.ValueText
                : Refused(a, "Declare the output here: `out var value`.");

        string Refused(SyntaxNode at, string message, string summary = null)
        {
            Report(at, "PCS0200", message, summary);
            return "default";
        }

        static bool IsDotNet(INamedTypeSymbol type)
        {
            var ns = type.ContainingNamespace?.ToDisplayString() ?? "";
            return ns == "System" || ns.StartsWith("System.", StringComparison.Ordinal) || ns.StartsWith("Microsoft", StringComparison.Ordinal);
        }

        // ---- Results and tasks ----

        static bool IsResultType(INamedTypeSymbol type) => type != null && type.Name == "Result" && type.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah";

        // Result<T, E> is a T that fails with E; Result<E> fails with E and has no value.
        static bool IsResult(ITypeSymbol type, out ITypeSymbol value, out ITypeSymbol error)
        {
            value = error = null;
            if (!(type is INamedTypeSymbol n) || !IsResultType(n))
                return false;
            if (n.TypeArguments.Length == 2)
            {
                value = n.TypeArguments[0];
                error = n.TypeArguments[1];
            }
            else
            {
                error = n.TypeArguments[0];
            }
            return true;
        }

        // PurrTask is an async void; PurrTask<T> an async T. Unity's coroutine (a method that returns IEnumerator and
        // waits where it yields) is an async void too: Lowerer.Identity.Clock.cs.
        static bool IsTask(ITypeSymbol type, out ITypeSymbol value)
        {
            value = null;
            if (IsEnumerator(type))
                return true;
            if (!(type is INamedTypeSymbol n) || n.Name != "PurrTask" || n.ContainingNamespace?.ToDisplayString() != "PurrNet.Cheetah")
                return false;
            if (n.TypeArguments.Length == 1)
                value = n.TypeArguments[0];
            return true;
        }
    }
}
