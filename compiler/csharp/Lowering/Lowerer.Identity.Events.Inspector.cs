// The Inspector's listeners of a simulated script's UnityEvent (`Health.onDeath` wired to `GameManager.GameOver` in a
// scene or a prefab): the build reads them from the scenes and the prefabs and writes each pair in a file beside the
// publisher's script (`PurrListeners.g.cs`, comments alone, which Unity compiles into the publisher's assembly and no
// other); the lowering makes each pair a case of the event's raise, numbered after the code's, and the bake writes
// each object's listeners into its list, before what code adds. So the raise calls them in the match, once, in Unity's
// order (the Inspector's, then code's), and the runner switches Unity's own persistent call off.
//
// - **A pair**: `// Health.onDeath -> GameManager.GameOver void`: the publisher's class and its field, the class and the
//   method the listener names, and how it is called: `void` (nothing handed), `dynamic` (what the raise is handed),
//   `int`, `float`, `string`, `bool` (the value the Inspector keeps, per object) or `object <Type>` (an object set in the
//   Inspector, the simulation's when it is an entity).
// - **What can't be compiled is said by the bake**, at the object: a method the class lacks, a [Command] (every machine
//   would send it), a method the simulation runs itself, an event the simulation never raises. The facts list each
//   pair the lowering read, with its case or why not (`"listeners"`), and the bake holds the scenes to them.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The file the build writes the pairs of a folder's publishers in, which Unity compiles into their assembly
        internal const string ListenersFile = "PurrListeners.g.cs";

        // A listener the Inspector wires to a simulated script's UnityEvent, as its pair says it
        sealed class Wired
        {
            public string Pair;                     // The line, without its `// `: `Health.onDeath -> GameManager.GameOver void`
            public string Publisher, Event, Target, Method, Mode, Argument;
            public IFieldSymbol Field;              // The publisher's UnityEvent
            public INamedTypeSymbol TargetType;     // The class the listener names, whose objects Unity calls it on
            public IMethodSymbol Symbol;            // The method the listener calls
            public int Which;                       // Its case of the event's raise, 0 where it has none
            public string Kept;                     // The field of the subscription's struct that keeps a static argument
            public string Refused;                  // Why the simulation doesn't call it, with what to do
        }

        List<Wired> wiredPairs;
        // The UnityEvents of simulated classes that the simulation's code raises: the build reads their listeners
        readonly HashSet<ISymbol> inspectorRaised = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        static readonly Regex PairLine = new Regex(@"^//\s*(?<publisher>[^\s>]+)\.(?<event>[A-Za-z_][A-Za-z0-9_]*) -> (?<target>[^\s]+)\.(?<method>[A-Za-z_][A-Za-z0-9_]*) (?<mode>void|dynamic|int|float|string|bool|object)(?: (?<argument>[^\s]+))?\s*$");

        static bool IsListenersTree(SyntaxTree tree) =>
            string.Equals(System.IO.Path.GetFileName(tree.FilePath), ListenersFile, StringComparison.OrdinalIgnoreCase);

        // The pairs of every listeners file of the assembly, sorted, each resolved to its field and its method or said
        // why not. Read before anything is reached, as the methods they name are the simulation's to reach (Reached).
        List<Wired> WiredPairs()
        {
            if (wiredPairs != null)
                return wiredPairs;
            wiredPairs = new List<Wired>();
            var seen = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in trees.Where(IsListenersTree))
                foreach (var line in tree.GetText().Lines)
                {
                    var match = PairLine.Match(line.ToString().Trim());
                    if (!match.Success)
                        continue;
                    var w = new Wired
                    {
                        Publisher = match.Groups["publisher"].Value, Event = match.Groups["event"].Value, Target = match.Groups["target"].Value,
                        Method = match.Groups["method"].Value, Mode = match.Groups["mode"].Value,
                        Argument = match.Groups["argument"].Success ? match.Groups["argument"].Value : null,
                    };
                    w.Pair = $"{w.Publisher}.{w.Event} -> {w.Target}.{w.Method} {w.Mode}{(w.Argument != null ? " " + w.Argument : "")}";
                    if (!seen.Add(w.Pair))
                        continue;
                    Resolve(w);
                    wiredPairs.Add(w);
                }
            wiredPairs.Sort((a, b) => string.CompareOrdinal(a.Pair, b.Pair));
            return wiredPairs;
        }

        // The pair's field and method, by Unity's rules for a persistent call: the method of that name on the class (or
        // one above it) that returns nothing and takes what the mode hands
        void Resolve(Wired w)
        {
            string listener = $"`{w.Publisher}.{w.Event}`'s listener `{w.Target}.{w.Method}`";
            var owner = compilation.GetTypeByMetadataName(w.Publisher);
            if (owner == null || owner.DeclaringSyntaxReferences.Length == 0 || !IsIdentity(owner))
            {
                w.Refused = $"`{w.Publisher}` isn't a simulated class of {compilation.AssemblyName}, so its listeners aren't compiled there.";
                return;
            }
            w.Field = owner.GetMembers(w.Event).OfType<IFieldSymbol>().FirstOrDefault(f => !f.IsStatic && IsUnityEvent(f.Type));
            if (w.Field == null)
            {
                w.Refused = $"`{owner.Name}` has no UnityEvent `{w.Event}`. Save the scene or the prefab again to update its listeners.";
                return;
            }
            var target = compilation.GetTypeByMetadataName(w.Target);
            if (target == null)
            {
                w.Refused = $"{listener} isn't in {compilation.AssemblyName}. Pick the method again in the Inspector.";
                return;
            }
            w.TargetType = target;
            if (target.DeclaringSyntaxReferences.Length == 0 || !IsIdentity(target))
            {
                w.Refused = $"{listener} isn't a method of a simulated class in {compilation.AssemblyName}, so Unity calls it on each machine.";
                return;
            }
            var types = ((INamedTypeSymbol)w.Field.Type).TypeArguments;
            IMethodSymbol found = null;
            for (var type = target; type != null && found == null && type.DeclaringSyntaxReferences.Length > 0; type = type.BaseType)
                found = type.GetMembers(w.Method).OfType<IMethodSymbol>().FirstOrDefault(m => m.MethodKind == MethodKind.Ordinary && !m.IsGenericMethod && m.ReturnsVoid && Takes(m, w.Mode, w.Argument, types));
            if (found == null)
            {
                w.Refused = $"`{target.Name}` has no method `{w.Method}` that returns nothing and takes {ModeSaid(w.Mode, w.Argument, types)}. Pick the method again in the Inspector, or add it to `{target.Name}`.";
                return;
            }
            w.Symbol = found.OriginalDefinition;
            if (Has(found, "Command"))
                w.Refused = $"{listener} is a [Command], so every machine would send it. Remove [Command] from `{w.Method}`, and the simulation calls it once.";
            else if (Entries.Any(k => Has(found, k)))
                w.Refused = $"{listener} is a [{Entries.First(k => Has(found, k))}] method, which Unity can't call. Wire an unmarked method of `{target.Name}` instead.";
            else if (!IsCaseMethod(found))
                w.Refused = $"{listener} can't be called for an object. Wire one of `{target.Name}`'s own methods.";
        }

        // Whether a method takes what a listener's mode hands it: nothing; the event's values; one value the Inspector
        // keeps; an object of the type it names (or one under it)
        static bool Takes(IMethodSymbol m, string mode, string argument, IReadOnlyList<ITypeSymbol> types)
        {
            if (m.Parameters.Any(p => p.RefKind != RefKind.None))
                return false;
            switch (mode)
            {
                case "void":
                    return m.Parameters.Length == 0;
                case "dynamic":
                    return m.Parameters.Length == types.Count && m.Parameters.Select((p, i) => SymbolEqualityComparer.Default.Equals(p.Type, types[i])).All(x => x);
                case "object":
                    // (the type the Inspector keeps is the parameter's: Unity lists the method under it)
                    return m.Parameters.Length == 1 && argument != null && m.Parameters[0].Type is INamedTypeSymbol named && MetadataName(named) == argument;
                default:
                    return m.Parameters.Length == 1 && m.Parameters[0].Type.SpecialType == KeptType(mode);
            }
        }

        static SpecialType KeptType(string mode) => mode switch
        {
            "int" => SpecialType.System_Int32,
            "float" => SpecialType.System_Single,
            "string" => SpecialType.System_String,
            "bool" => SpecialType.System_Boolean,
            _ => SpecialType.None,
        };

        static string ModeSaid(string mode, string argument, IReadOnlyList<ITypeSymbol> types) => mode switch
        {
            "void" => "nothing",
            "dynamic" => types.Count == 0 ? "nothing" : "what the event hands (" + string.Join(", ", types.Select(t => t.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat))) + ")",
            "object" => $"an object of the type the Inspector keeps (`{argument}`)",
            "int" => "an `int`",
            _ => $"a `{mode}`",
        };

        // Whether a listener's mode hands it a value the Inspector keeps, per object
        static bool KeepsArgument(string mode) => mode != "void" && mode != "dynamic";

        // Right after the code's subscriptions (Events): each pair the lowering can compile is a case of its event's
        // raise, numbered after every case the code subscribes, where the simulation's code raises the event
        void InspectorHeard()
        {
            var pairs = WiredPairs();
            RaisedUnityEvents();
            foreach (var w in pairs)
            {
                if (w.Refused != null)
                    continue;
                if (!inspectorRaised.Contains(w.Field))
                {
                    w.Refused = $"`{w.Publisher}.{w.Event}` is never raised in the simulation, so Unity calls its Inspector listeners.";
                    continue;
                }
                var h = HeardFor(w.Field, w.Field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax());
                h.Cases.Add(w.Symbol);
                w.Which = h.Cases.Count;
                h.Inspector[w.Which] = w;
                // ...for whichever object the Inspector named, which may be another's
                h.ForOthers.Add(w.Symbol);
                if (KeepsArgument(w.Mode))
                {
                    w.Kept = w.Symbol.Parameters[0].Name + w.Which.ToString(CultureInfo.InvariantCulture);
                    h.Struct ??= "PurrHeard_" + h.Owner.Name + "_" + h.Event.Name;
                }
            }
        }

        // The UnityEvent fields of simulated classes that a method the simulation runs raises (`onDeath.Invoke()`,
        // `onHit?.Invoke(3)`), which no view and no local handler is
        void RaisedUnityEvents()
        {
            if (inspectorRaised.Count > 0)
                return;
            var reached = ReachedOnce();
            foreach (var tree in GameTrees("Invoke"))
            {
                var m = ModelOf(tree);
                foreach (var name in m.Named("Invoke"))
                {
                    if (!(name.Parent is MemberAccessExpressionSyntax || name.Parent is MemberBindingExpressionSyntax) || !SimulationSubscribes(name, m, reached))
                        continue;
                    var on = name.Parent is MemberAccessExpressionSyntax access ? access.Expression : (name.Parent.Parent?.Parent as ConditionalAccessExpressionSyntax)?.Expression;
                    if (on == null || !(m.GetSymbolInfo(Strip(on)).Symbol is IFieldSymbol f) || f.IsStatic || !IsIdentity(f.ContainingType) || !IsUnityEvent(f.Type))
                        continue;
                    inspectorRaised.Add(f.OriginalDefinition);
                }
            }
        }

        // PCS0506's advice for a method nothing the simulation calls, where the Inspector may wire it to a UnityEvent the
        // simulation raises: no [Command] there, which every machine would send as the raise plays (shown with a run,
        // `shown_command_hazard`); the build compiles the listener once the scene is saved, and the method is then the
        // simulation's, with nothing to say
        string InspectorCaution(IMethodSymbol method)
        {
            if (inspectorRaised.Count == 0 || !method.ReturnsVoid || method.Parameters.Length > 1 || method.IsStatic)
                return "";
            var e = inspectorRaised.OrderBy(x => x.ContainingType.Name + "." + x.Name, StringComparer.Ordinal).First();
            return $" If `{name(method)}` is wired in the Inspector to a simulated UnityEvent (`{e.ContainingType.Name}.{e.Name}`), don't make it a command. Save the scene, and the match calls it.";
            static string name(IMethodSymbol m) => m.Name;
        }

        // Each publisher's part (the generator's, Shown) switches Unity's own call of the listeners the match calls off,
        // as an object first shows its entity (IShownWired): else the raise's shown line, which calls what stays Unity's,
        // would call them again on every machine. A publisher that isn't `partial` is told to be.
        readonly HashSet<INamedTypeSymbol> quietRefused = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);

        void QuietParts()
        {
            foreach (var w in WiredPairs())
            {
                if (w.Which == 0 || w.Refused != null || w.Field == null || w.TargetType == null)
                    continue;
                var type = w.Field.ContainingType;
                var declared = type.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<TypeDeclarationSyntax>().Where(t => !IsShownTree(t.SyntaxTree))
                    .OrderBy(t => t.SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(t => t.SpanStart).ToList();
                if (declared.Count == 0)
                    continue;
                var open = declared.SelectMany(t => t.AncestorsAndSelf().OfType<TypeDeclarationSyntax>())
                    .Where(t => !t.Modifiers.Any(Microsoft.CodeAnalysis.CSharp.SyntaxKind.PartialKeyword)).Distinct().ToList();
                if (open.Count > 0)
                {
                    if (quietRefused.Add(type))
                    {
                        var at = declared[0];
                        string nested = open.Any(t => t != at) ? " (and to " + string.Join(", ", open.Where(t => t != at).Select(t => "`" + t.Identifier.ValueText + "`")) + ")" : "";
                        Report(at.Identifier, "PCS0540", $"Add `partial` to `{at.Identifier.ValueText}`: `{Head(at)}`{nested}. The simulation calls `{w.TargetType.Name}.{w.Method}`, which the Inspector wires to its `{w.Event}`, and Unity's own call must be turned off.");
                    }
                    continue;
                }
                if (!shownOf.TryGetValue(type, out var part))
                {
                    shownOf[type] = part = new ShownPart { Class = type };
                    shownParts.Add(part);
                }
                if (!part.Quiet.Any(q => SymbolEqualityComparer.Default.Equals(q.Field, w.Field) && SymbolEqualityComparer.Default.Equals(q.Target, w.TargetType) && q.Method == w.Method))
                    part.Quiet.Add(new ShownQuiet { Field = w.Field, Target = w.TargetType, Method = w.Method });
            }
        }

        // A method the Inspector may wire to a UnityEvent the simulation raises, which nothing calls yet: Unity's Inspector
        // lists only what compiled, so it is a hint (PCS0937), where PCS0506 would stop the compile and the method could
        // never be wired. Public (what the Inspector lists), of a simulated class, returning nothing, taking what a
        // listener is handed (nothing, a value the Inspector keeps, an object, or a raised event's values), and named by
        // no code of the game's (a call from plain C# keeps PCS0506).
        readonly HashSet<IMethodSymbol> inspectorPending = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        bool InspectorMayWire(IMethodSymbol method)
        {
            if (inspectorRaised.Count == 0 || !method.ReturnsVoid || method.IsStatic || method.IsGenericMethod || method.MethodKind != MethodKind.Ordinary
                || method.DeclaredAccessibility != Accessibility.Public || !IsIdentity(method.ContainingType) || method.Parameters.Any(p => p.RefKind != RefKind.None))
                return false;
            bool fits = method.Parameters.Length == 0
                || method.Parameters.Length == 1 && (KeptType(KeptMode(method.Parameters[0].Type)) != SpecialType.None || AnyUnityObject(method.Parameters[0].Type))
                || inspectorRaised.Any(e => e is IFieldSymbol f && f.Type is INamedTypeSymbol t && t.TypeArguments.Length == method.Parameters.Length
                    && t.TypeArguments.Select((a, i) => SymbolEqualityComparer.Default.Equals(a, method.Parameters[i].Type)).All(x => x));
            return fits && !NamedInCode(method);
        }

        static string KeptMode(ITypeSymbol type) => type.SpecialType switch
        {
            SpecialType.System_Int32 => "int",
            SpecialType.System_Single => "float",
            SpecialType.System_String => "string",
            SpecialType.System_Boolean => "bool",
            _ => "",
        };

        static bool AnyUnityObject(ITypeSymbol type)
        {
            for (var b = type as INamedTypeSymbol; b != null; b = b.BaseType)
                if (b.Name == "Object" && b.ContainingNamespace?.ToDisplayString() == "UnityEngine")
                    return true;
            return false;
        }

        // Whether any code of the game's names the method (a call, a delegate made of it)
        bool NamedInCode(IMethodSymbol method)
        {
            var target = method.OriginalDefinition;
            return GameTreesOf(method).Select(ModelOf).Any(m => m.Named(method.Name).Any(name => m.GetSymbolInfo(name).Symbol is IMethodSymbol named && SymbolEqualityComparer.Default.Equals(named.OriginalDefinition, target)));
        }

        // PCS0937's words, said once at the method
        void InspectorPending(IMethodSymbol method, string field)
        {
            if (!inspectorPending.Add(method.OriginalDefinition) || !(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax declared))
                return;
            // (an event whose values the method takes, where one is: the Inspector lists it under that event's Dynamic calls)
            var raised = inspectorRaised.OfType<IFieldSymbol>().OrderBy(x => x.ContainingType.Name + "." + x.Name, StringComparer.Ordinal).ToList();
            var e = raised.FirstOrDefault(f => f.Type is INamedTypeSymbol t && t.TypeArguments.Length == method.Parameters.Length
                && t.TypeArguments.Select((a, i) => SymbolEqualityComparer.Default.Equals(a, method.Parameters[i].Type)).All(x => x)) ?? raised[0];
            Report(declared.Identifier, "PCS0937", $"`{method.Name}` changes simulation state (`{field}`), but nothing calls it yet. Wire it in the Inspector to a simulated UnityEvent (`{e.ContainingType.Name}.{e.Name}`) and save the scene, or make it a command: `[Command] void {method.Name}(..., [Sender] PlayerID sender = default)`.");
        }

        // The methods the pairs name, which the simulation reaches as a raise calls them (Reached)
        IEnumerable<IMethodSymbol> WiredMethods() => WiredPairs().Where(w => w.Symbol != null && w.Refused == null).Select(w => w.Symbol);

        // What a raise hands an Inspector's listener for its values, where it is one: nothing (`void`), the event's
        // values (`dynamic`: null, as a method subscribed is), or the value its subscription keeps
        List<string> InspectorHanded(Subscribers h, IMethodSymbol c, int which, Func<INamedTypeSymbol, Access, string, string> handed)
        {
            if (!h.Inspector.TryGetValue(which, out var w) || w.Mode == "dynamic")
                return null;
            if (w.Mode == "void")
                return new List<string>();
            var p = c.Parameters[0];
            string value = "heard." + w.Kept;
            if (!IsIdentity(p.Type))
                return new List<string> { value };
            var type = (INamedTypeSymbol)p.Type;
            if (IsReferenceParameter(p))
                return new List<string> { value };
            if (!(Known(c) is Facts callee) || !callee.Aliases.TryGetValue(p, out var bound) || bound.Use == Access.None)
                return new List<string> { "default" };
            return new List<string> { handed(type, bound.Use, value) };
        }

        // Whether each place a method has among the cases is an Inspector's listener's, which are called with what their
        // mode hands and not the event's values one for one
        static bool OnlyInspector(Subscribers h, IMethodSymbol c) =>
            h.Inspector.Count > 0 && h.Cases.Select((x, i) => (x, i)).Where(p => SymbolEqualityComparer.Default.Equals(p.x, c)).All(p => h.Inspector.ContainsKey(p.i + 1));

        // The case the code's own `+=`, `AddListener` or `RemoveListener` of a method is: never an Inspector's listener's,
        // which Unity's RemoveListener leaves
        static int CodeCase(Subscribers h, IMethodSymbol target)
        {
            for (int i = 0; i < h.Cases.Count; i++)
                if (!h.Inspector.ContainsKey(i + 1) && SymbolEqualityComparer.Default.Equals(h.Cases[i], target))
                    return i + 1;
            return 0;
        }

        // The struct's fields that keep the Inspector's values, one a listener that keeps one (`points4`)
        IEnumerable<string> InspectorKeptFields(Subscribers h, SyntaxNode at) =>
            h.Inspector.Values.Where(w => w.Kept != null).OrderBy(w => w.Which).Select(w =>
                "    " + (IsIdentity(w.Symbol.Parameters[0].Type) ? SelfOf((INamedTypeSymbol)w.Symbol.Parameters[0].Type) : TypeName(w.Symbol.Parameters[0].Type, at)) + " " + w.Kept + ";");

        // Unity's RemoveAllListeners where the Inspector wired listeners to it: what code added goes, theirs stay (their
        // cases are after every case of the code's)
        string InspectorKept(Subscribers h, string list)
        {
            int first = h.Inspector.Keys.Min();
            string name = "PurrUnlistenAdded" + (h.Struct != null ? "_" + h.Owner.Name + "_" + h.Event.Name : "");
            if (!helpers.ContainsKey(name))
                helpers[name] = "// Unity's RemoveAllListeners of a UnityEvent the Inspector wired listeners to: what code added goes, and the Inspector's listeners, whose cases are from `inspector` on, stay\n"
                    + "void " + name + "(mut List<" + StructOf(h) + "> heard, int inspector)\n{\n"
                    + "    for (mut int i = heard.count - 1; i >= 0; i--)\n    {\n"
                    + "        if (heard[i].which < inspector)\n            heard.RemoveAt(i);\n    }\n}\n";
            return name + "(" + list + ", " + first.ToString(CultureInfo.InvariantCulture) + ")";
        }

        // The facts' `"listeners"`: each pair the lowering read, with its case and its list's struct, or why the simulation
        // doesn't call it. Nothing where the assembly has no listeners file.
        string ListenerFacts()
        {
            var pairs = WiredPairs();
            if (pairs.Count == 0)
                return "";
            var json = new StringBuilder(",\n  \"listeners\": [");
            for (int i = 0; i < pairs.Count; i++)
            {
                var w = pairs[i];
                json.Append(i == 0 ? "\n" : ",\n").Append("    { \"pair\": ").Append(Json(w.Pair));
                if (w.Which > 0 && w.Refused == null && heard.TryGetValue(w.Field, out var h))
                {
                    json.Append(", \"which\": ").Append(w.Which.ToString(CultureInfo.InvariantCulture)).Append(", \"struct\": ").Append(Json(StructOf(h)));
                    if (w.Kept != null)
                        json.Append(", \"kept\": ").Append(Json(w.Kept));
                }
                else
                {
                    json.Append(", \"refused\": ").Append(Json(w.Refused ?? $"The simulation doesn't call `{w.Publisher}.{w.Event}`'s listener."));
                }
                json.Append(" }");
            }
            return json.Append("\n  ]").ToString();
        }
    }
}
