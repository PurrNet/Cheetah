// `[ViewCall]`: a method whose call from simulated code is a View. `PlayHit(amount);`
// means `View(() => PlayHit(amount));` without the wrap at each call: the arguments are worked out at the call, in the
// simulation, and the method runs once on each machine after the tick, as plain C#. It rides the made events a View
// does (Identity.Shown, Identity.View): the call lowers to one send, carrying the entity the method is called on, the
// method's number and the arguments; the generator writes the play of that number into the method's class.
//
//   - on a simulated class it runs on the object that shows the entity it was called on, the code's own or another's
//     (`enemy.PlayHit(5)`): a run of the class's part, played as a View's is (IShownOnce.PurrPlay);
//   - a static one has no entity: the send carries none, and the class's part plays it through a method the host is
//     told as the assembly loads (the facts' `viewCalls`; Unity's post-processor, Godot's generated registration);
//   - with [Verified] it is heard once the server confirmed the tick, as `View(verified: true, ...)` is;
//   - called from this machine's own code (a [View], an [On<T>, Local], a View's lambda, plain C#) it is the C# call
//     it reads as, and nothing is lowered.
//
// A method's number is what its declaration says (its class, its name, its parameters' types), so every caller works
// it out alike, with nothing but the method to read. What is refused, with what to write, is PCS0554.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    // A [ViewCall] method as its callers and its class's part have it
    internal sealed class CalledView
    {
        public IMethodSymbol Method;                    // The declaration that carries the mark
        public MethodDeclarationSyntax Syntax;          // ...where this compilation has it: null for another assembly's
        public bool Verified;
        public bool Refused;                            // Its declaration is refused (ViewCallRules says why): nothing is sent
        public IParameterSymbol Unsent;                 // ...the parameter no made event carries, where that is why
        public readonly List<ShownValue> Handed = new List<ShownValue>(); // Each parameter, in order
        public int Id;                                  // The made event's `line`
        public ShownRun Run;                            // Its play in its class's part
    }

    public sealed partial class Lowerer
    {
        readonly Dictionary<IMethodSymbol, CalledView> calledViews = new Dictionary<IMethodSymbol, CalledView>(SymbolEqualityComparer.Default);
        // The static ones this compilation declares, for the facts (ViewCallsKey)
        readonly List<CalledView> staticCalledViews = new List<CalledView>();

        static bool IsViewCallMark(IMethodSymbol method) =>
            method.GetAttributes().Any(a => a.AttributeClass?.Name == "ViewCallAttribute" && IsApiSpace(a.AttributeClass.ContainingNamespace));

        // The declaration whose [ViewCall] makes a call of `method` a view: the method's own, or the one it overrides
        // (an override runs in its place, on the object the call names). Null for any other method.
        static IMethodSymbol ViewCallRoot(IMethodSymbol method)
        {
            if (method == null)
                return null;
            var at = (method.ReducedFrom ?? method).OriginalDefinition;
            if (at.MethodKind != MethodKind.Ordinary)
                return null;
            while (at.IsOverride && at.OverriddenMethod != null)
                at = at.OverriddenMethod.OriginalDefinition;
            return IsViewCallMark(at) ? at : null;
        }

        static bool IsCalledView(IMethodSymbol method) => ViewCallRoot(method) != null;

        // What a [ViewCall] method is to its callers: whether it waits for the server, what each parameter is in the
        // made event, its number. Read from the declaration alone, so a caller in another assembly has the same.
        CalledView Called(IMethodSymbol root)
        {
            if (calledViews.TryGetValue(root, out var known))
                return known;
            var view = new CalledView { Method = root, Verified = Has(root, "Verified") };
            calledViews[root] = view;
            view.Syntax = root.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>()
                .Where(s => !IsShownTree(s.SyntaxTree)).OrderBy(s => s.Body == null && s.ExpressionBody == null ? 1 : 0).FirstOrDefault();
            view.Refused = !root.ReturnsVoid || root.IsAsync || root.IsGenericMethod || root.ContainingType.IsGenericType || root.ContainingType.TypeKind != TypeKind.Class
                || !root.IsStatic && !IsIdentity(root.ContainingType) || MethodMarks.Any(k => Has(root, k)) || Has(root, "Worker");
            // Its number says what it is: its assembly, its class, its name and what it takes. Nothing of where it is
            // called, so every caller has the same, and none of another assembly's is the same by chance of a name
            var said = new StringBuilder(root.ContainingAssembly?.Name ?? "").Append('\n').Append(MetadataName(root.ContainingType)).Append('\n').Append(root.Name).Append("\n[ViewCall]\n");
            foreach (var p in root.Parameters)
            {
                string reader = null, cast = null;
                string purr = p.RefKind != RefKind.None || p.IsParams ? null : Carried(p.Type, out reader, out cast);
                if (purr == null)
                {
                    view.Refused = true;
                    view.Unsent = view.Unsent ?? p;
                    continue;
                }
                view.Handed.Add(new ShownValue
                {
                    Key = p.Name, Text = p.Name, Type = p.Type, Handed = true, Purr = purr, Reader = reader, Cast = cast ?? "",
                    Name = SyntaxFacts.GetKeywordKind(p.Name) != SyntaxKind.None ? "@" + p.Name : p.Name,
                });
                said.Append(p.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat)).Append('\n');
            }
            uint hash = 2166136261;
            foreach (char c in said.ToString())
            {
                hash = (hash ^ (byte)c) * 16777619;
                hash = (hash ^ (byte)(c >> 8)) * 16777619;
            }
            view.Id = (int)(hash & 0x7FFFFFFF);
            if (view.Id == 0)
                view.Id = 1;
            return view;
        }

        // Every [ViewCall] this compilation declares, in the order its files are read in
        IEnumerable<CalledView> DeclaredCalledViews()
        {
            foreach (var tree in GameTrees())
            {
                CachedModel m = null;
                foreach (var syntax in tree.Declared<MethodDeclarationSyntax>())
                {
                    if (!MayBeViewCall(syntax))
                        continue;
                    m ??= ModelOf(tree);
                    if (m.GetDeclaredSymbol(syntax) is IMethodSymbol method && IsViewCallMark(method) && Same(ViewCallRoot(method), method.OriginalDefinition))
                    {
                        var view = Called(method.OriginalDefinition);
                        if (view.Syntax == syntax)
                            yield return view;
                    }
                }
            }
        }

        // Whether a [ViewCall]'s body (or an override's, played in its place) uses the field: as a View's lambda that
        // reaches it, it is used as plain C#'s own, and nothing more is said of it where it is declared (PCS0910)
        bool ViewCallReaches(ISymbol member)
        {
            if (calledThrough == null)
            {
                calledThrough = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                foreach (var tree in GameTrees())
                {
                    CachedModel m = null;
                    foreach (var syntax in tree.Declared<MethodDeclarationSyntax>())
                    {
                        if (!syntax.Modifiers.Any(SyntaxKind.OverrideKeyword) && !MayBeViewCall(syntax))
                            continue;
                        SyntaxNode body = (SyntaxNode)syntax.Body ?? syntax.ExpressionBody;
                        if (body == null)
                            continue;
                        m ??= ModelOf(tree);
                        if (!(m.GetDeclaredSymbol(syntax) is IMethodSymbol method) || !IsCalledView(method))
                            continue;
                        foreach (var name in body.Under<IdentifierNameSyntax>())
                            if (m.GetSymbolInfo(name).Symbol is ISymbol used && (used is IFieldSymbol || used is IPropertySymbol))
                                calledThrough.Add(used.OriginalDefinition);
                    }
                }
            }
            return calledThrough.Contains(member.OriginalDefinition);
        }
        HashSet<ISymbol> calledThrough;

        // By the text alone, so a file with none asks nothing of its model
        static bool MayBeViewCall(MethodDeclarationSyntax syntax)
        {
            foreach (var list in syntax.AttributeLists)
                foreach (var attribute in list.Attributes)
                {
                    string name = (attribute.Name as QualifiedNameSyntax)?.Right.Identifier.ValueText ?? (attribute.Name as SimpleNameSyntax)?.Identifier.ValueText
                        ?? (attribute.Name as AliasQualifiedNameSyntax)?.Name.Identifier.ValueText;
                    if (name == "ViewCall" || name == "ViewCallAttribute" || (name != null && IsViewCallAlias(syntax, name)))
                        return true;
                }
            return false;
        }

        // `using Show = PurrNet.Cheetah.ViewCallAttribute;` in the file or a namespace around `at`: `[Show]` is a [ViewCall]
        static bool IsViewCallAlias(SyntaxNode at, string name)
        {
            foreach (var around in at.Ancestors())
            {
                var usings = around is CompilationUnitSyntax unit ? unit.Usings
                    : around is BaseNamespaceDeclarationSyntax space ? space.Usings : default;
                foreach (var directive in usings)
                {
                    if (directive.Alias?.Name.Identifier.ValueText != name)
                        continue;
                    string target = (directive.Name as QualifiedNameSyntax)?.Right.Identifier.ValueText ?? (directive.Name as SimpleNameSyntax)?.Identifier.ValueText
                        ?? (directive.Name as AliasQualifiedNameSyntax)?.Name.Identifier.ValueText;
                    if (target == "ViewCall" || target == "ViewCallAttribute")
                        return true;
                }
            }
            return false;
        }

        // The types a [ViewCall]'s part is written into that aren't `partial`: its class, and what that is nested in
        static List<TypeDeclarationSyntax> OpenTypes(MethodDeclarationSyntax syntax) =>
            syntax.Ancestors().OfType<TypeDeclarationSyntax>().Where(t => !t.Modifiers.Any(SyntaxKind.PartialKeyword)).ToList();

        // The plays of the [ViewCall]s this compilation declares, each a run of its class's part (Parts): an instance
        // one a run played as a View's is, a static one a case of the class's `Purr__Called`. Their numbers are taken
        // first, so a View's steps around one.
        List<ShownRun> CalledRuns(HashSet<int> ids)
        {
            var runs = new List<ShownRun>();
            foreach (var view in DeclaredCalledViews())
            {
                if (view.Refused || OpenTypes(view.Syntax).Count > 0)
                    continue;
                if (!ids.Add(view.Id))
                {
                    // Two declarations whose numbers are one (a chance in two thousand million a pair): the second is
                    // said where it is written (ViewCallRules), and nothing plays it
                    view.Refused = true;
                    continue;
                }
                var line = new ShownLine { Node = view.Syntax, Explicit = true, Verified = view.Verified };
                var run = new ShownRun { Class = view.Method.ContainingType, Method = view.Method, Syntax = view.Syntax, Explicit = true, Verified = view.Verified, Called = view, Id = view.Id };
                line.Run = run;
                run.Lines.Add(line);
                run.Once.Add(line);
                run.Values.AddRange(view.Handed);
                run.Handed = view.Handed;
                view.Run = run;
                runs.Add(run);
                if (view.Method.IsStatic)
                    staticCalledViews.Add(view);
            }
            return runs;
        }

        // The made event a call sends: by what it carries, as a View's is (ShownSend), of this assembly, whose code
        // sends it. Its `line` says which method, whatever assembly declares that.
        string CalledEvent(CalledView view) =>
            (view.Verified ? "PurrShownVerified_" : "PurrShown_") + ShownAssembly() + string.Concat(view.Handed.Select(v => "_" + v.Purr.Replace('.', '_')));

        // ---- The simulation's half: a call in simulated code ----

        // A call of a [ViewCall] method where the simulation's code is written: the send of its made event. Null for
        // any other call.
        string CalledViewSend(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var root = ViewCallRoot(method);
            if (root == null)
                return null;
            var view = Called(root);
            if (view.Refused)
            {
                // Its declaration says why, where this compilation has it; another assembly's is said here
                if (view.Syntax == null)
                    return RefuseAt(call, "PCS0554", view.Unsent != null
                        ? $"`{root.Name}` is in the assembly `{root.ContainingAssembly?.Name}`, and its `{Describe(view.Unsent.Type)} {view.Unsent.Name}` can't be sent from this one. Give `{root.Name}` a number (`int`) in its place, and turn it back inside `{root.Name}`."
                        : $"`{root.Name}` isn't a [ViewCall] simulated code can call. Wrap the call: `View(() => {Brief(call)});`.");
                return "default";
            }
            if (!IsStatementCall(call))
                return RefuseAt(call, "PCS0554", $"`{root.Name}` is a [ViewCall], which runs after the tick and gives nothing back. Call it as a statement of its own: `{Brief(call)};`.");
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{root.Name}` is a [ViewCall], which is sent as the tick runs. Call it from a method, not from a property, an operator or a constant.");
            // The simulation's code compiled for this machine alone (a [View, Native], a static [On<T>, Local]) sends
            // nothing to the match, and is this machine's already
            // A [Worker] runs on a worker thread, with only what it is passed (Identity.Workers)
            if (workerBody != null)
                return RefuseAt(call, "PCS0597", $"`{workerBody.Name}` is a [Worker], which has only what it is passed, so it can't call the [ViewCall] `{root.Name}`. Return what it made, and call `{root.Name}` in the code that awaits `{workerBody.Name}`.");
            if (code.Local)
                return RefuseAt(call, "PCS0546", $"`{code.Method.Name}` is compiled as this machine's own code (a [View, Native], a static [On<T>, Local] method, or what a [Worker] calls), which can't send a [ViewCall]. Call `{root.Name}` from a [Simulate], [On<T>] or [Command] method, or from a plain [View].");
            // A static one runs on no object: `self` is left as an Entity field starts, the null entity
            string self = null;
            if (!root.IsStatic)
            {
                var receiver = ReceiverOf(call);
                if (receiver != null && HasPrefabs && IsPrefabValue(receiver, model))
                    return NotAnEntity(call, receiver);
                self = HandedReceiver(code, receiver) is Bound handed ? HandedEntityOf(handed, call)
                    : SelfEntity(receiver, code) ? code.Own : EntityText(receiver);
            }
            // The arguments are worked out in the order the call writes them, as C# does whatever order the parameters
            // are in (`PlayHit(blow: Next(), amount: Count())`): a made event's fields are, in the order written here
            var given = new bool[root.Parameters.Length];
            string name = CalledEvent(view);
            var fields = new List<string> { "line = " + view.Id.ToString(CultureInfo.InvariantCulture) };
            if (self != null)
                fields.Insert(0, "self = " + self);
            // An extension method called on a value (`blows.Badge(7)`): the value is its first parameter, and what
            // the call writes is from the second on
            int shift = 0;
            var bound = method.ReducedFrom ?? method;
            if (method.ReducedFrom != null && ReceiverOf(call) is ExpressionSyntax extended)
            {
                given[0] = true;
                fields.Add("a0 = " + Expression(extended));
                shift = 1;
            }
            foreach (var argument in call.ArgumentList.Arguments)
            {
                var parameter = ParameterOf(argument, method);
                int at = parameter == null ? -1 : method.Parameters.IndexOf(parameter) + shift;
                if (at < 0 || at >= given.Length || given[at])
                    continue;
                given[at] = true;
                fields.Add("a" + at.ToString(CultureInfo.InvariantCulture) + " = " + Expression(argument.Expression));
            }
            var declared = new StringBuilder("[Shown]\nevent ").Append(name).Append("\n{\n    Entity self;\n    int line;\n");
            for (int i = 0; i < view.Handed.Count; i++)
            {
                var value = view.Handed[i];
                if (value.Type is INamedTypeSymbol named && named.TypeKind == TypeKind.Enum)
                    Reach(named);
                string a = "a" + i.ToString(CultureInfo.InvariantCulture);
                // What the call leaves out is the default of the method it binds to (an override's own, called in its
                // class), as C# fills it; the event's layout stays the marked method's
                if (!given[i])
                    fields.Add(a + " = " + DefaultSent(call, bound.Parameters.Length == root.Parameters.Length ? bound.Parameters[i] : root.Parameters[i]));
                declared.Append("    ").Append(value.Purr).Append(' ').Append(a).Append(";\n");
            }
            helpers["event " + name] = declared.Append("}\n").ToString();
            return "Send(" + name + " { " + string.Join(", ", fields) + " })";
        }

        // A parameter left out of the call: the value its declaration gives it
        string DefaultSent(SyntaxNode call, IParameterSymbol p)
        {
            if (!p.HasExplicitDefaultValue || p.ExplicitDefaultValue == null)
                return "default";
            object value = p.ExplicitDefaultValue;
            switch (p.Type.SpecialType)
            {
                case SpecialType.System_String:
                    return Escaped((string)value) is string text ? "\"" + text + "\"" : ControlRefused(call, (string)value);
                case SpecialType.System_Char:
                    return "char(" + ((int)(char)value).ToString(CultureInfo.InvariantCulture) + ")";
                case SpecialType.System_Boolean:
                    return (bool)value ? "true" : "false";
                case SpecialType.System_Single:
                    return Fractional(Number(Convert.ToDouble(value, CultureInfo.InvariantCulture), true));
                case SpecialType.System_Double:
                    return Fractional(Number(Convert.ToDouble(value, CultureInfo.InvariantCulture), false));
                case SpecialType.System_Byte:
                case SpecialType.System_Int32:
                case SpecialType.System_Int64:
                    return Convert.ToInt64(value, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
            }
            // An enum's member, by its name, or the number of several at once and of none
            if (p.Type is INamedTypeSymbol named && named.TypeKind == TypeKind.Enum)
            {
                long wanted = Convert.ToInt64(value, CultureInfo.InvariantCulture);
                var member = named.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => f.HasConstantValue && Convert.ToInt64(f.ConstantValue, CultureInfo.InvariantCulture) == wanted);
                return Qualified(named) + (member != null ? "." + member.Name : "(" + wanted.ToString(CultureInfo.InvariantCulture) + ")");
            }
            return "default";
        }

        // ---- The study: a call of one is no call of the simulation's, and no line of Unity's ----

        // Whether the study's call is a [ViewCall]'s, which it follows no further (the method is this machine's plain
        // C#): a send, which names the code's own entity where it is called on that
        bool CalledViewLearned(Facts f, InvocationExpressionSyntax call, IMethodSymbol original, ExpressionSyntax receiver)
        {
            var root = ViewCallRoot(original);
            if (root == null)
                return false;
            // (on a component the code is handed, that one's entity, handed beside it: Identity.Entities, Handed)
            if (!root.IsStatic && HandedReceiver(f, receiver) is Bound handed)
                handed.EntityHanded = true;
            else if (!root.IsStatic && SelfEntity(receiver, f))
                f.Entity = true;
            return true;
        }

        // ---- What a declaration can't be ----

        const string ViewCallCarries = "bool, byte, char, int, long, float, double, string, enums, vectors, Quaternion, Color, Entity, PlayerID and ScriptableObject assets";

        void ViewCallRules()
        {
            var numbers = new Dictionary<int, CalledView>();
            foreach (var tree in GameTrees())
            {
                CachedModel m = null;
                foreach (var syntax in tree.Declared<MethodDeclarationSyntax>())
                {
                    bool overrides = syntax.Modifiers.Any(SyntaxKind.OverrideKeyword);
                    if (!overrides && !MayBeViewCall(syntax))
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetDeclaredSymbol(syntax) is IMethodSymbol method))
                        continue;
                    if (IsViewCallMark(method))
                        ViewCallRule(syntax, method.OriginalDefinition, numbers);
                    // An override of one, which is played in its place: its body is held to the same
                    else if (overrides && IsCalledView(method) && (syntax.Body != null || syntax.ExpressionBody != null))
                        PlainViewBody(syntax, method, ViewKind(method));
                }
            }
        }

        void ViewCallRule(MethodDeclarationSyntax syntax, IMethodSymbol method, Dictionary<int, CalledView> numbers)
        {
            string name = method.Name;
            var type = method.ContainingType;
            // The mark is the first declaration's: an override runs in its place
            if (method.IsOverride && method.OverriddenMethod != null)
            {
                if (ViewCallRoot(method) == null)
                    Report(syntax.Identifier, "PCS0554", $"`{name}` overrides `{method.OverriddenMethod.ContainingType.Name}.{name}`, which isn't a [ViewCall]. Mark that one, and this override runs in its place.");
                return;
            }
            if (MethodMarks.Concat(new[] { "Worker" }).FirstOrDefault(k => Has(method, k)) is string mark)
            {
                Report(syntax.Identifier, "PCS0554", $"`{name}` can't be both [ViewCall] and [{mark}]. A [ViewCall] is plain C# that simulated code calls; keep one mark.");
                return;
            }
            if (type.TypeKind != TypeKind.Class)
            {
                Report(syntax.Identifier, "PCS0554", $"`{name}` is a [ViewCall] in the {type.TypeKind.ToString().ToLowerInvariant()} `{type.Name}`. Put it in a class: a simulated class's own method, or a static method of any class.");
                return;
            }
            if (!method.IsStatic && !IsIdentity(type))
            {
                Report(syntax.Identifier, "PCS0554", $"`{name}` is a [ViewCall] on `{type.Name}`, which isn't a simulated class, so no entity says which object runs it. Make it static (`[ViewCall] static void {name}(...)`), or move it to a simulated class.");
                return;
            }
            if (!method.ReturnsVoid || method.IsAsync)
            {
                Report(syntax.ReturnType, "PCS0554", $"`{name}` is a [ViewCall], so it must return `void` and can't wait: it runs after the tick, and gives nothing back. For work that waits, write it in an `async PurrTask` method and start that from it: `_ = Rebuild();`.");
                return;
            }
            if (method.IsGenericMethod || type.IsGenericType)
            {
                Report(syntax.Identifier, "PCS0554", $"`{name}` is a [ViewCall], so it can't have type parameters. Name the types it works on.");
                return;
            }
            for (int i = 0; i < method.Parameters.Length; i++)
            {
                var p = method.Parameters[i];
                var at = syntax.ParameterList.Parameters[i];
                if (p.RefKind != RefKind.None)
                {
                    Report(at, "PCS0554", $"`{p.Name}` can't be `{p.RefKind.ToString().ToLowerInvariant()}` in a [ViewCall]: its value is copied at the call, and the method runs later. Take it by value.");
                    return;
                }
                if (p.IsParams)
                {
                    Report(at, "PCS0554", $"`{name}` is a [ViewCall], so it can't take `params {Describe(p.Type)} {p.Name}`. Give it a parameter for each value.");
                    return;
                }
                if (Carried(p.Type, out _, out _) != null)
                    continue;
                Report(at, "PCS0554", IsIdentity(p.Type)
                    ? $"`{name}` is a [ViewCall], and `{p.Type.Name} {p.Name}` is a simulated object, which a call can't carry. Call a [ViewCall] of `{p.Type.Name}` on it (`{p.Name}.Show(...)`), or pass the values `{name}` needs."
                    : $"`{name}` is a [ViewCall], and a call can't carry `{Describe(p.Type)} {p.Name}`. It carries {ViewCallCarries}. Pass those, and read the rest inside `{name}`.");
                return;
            }
            // Its class takes a part, as a class with a View does
            var open = OpenTypes(syntax);
            if (open.Count > 0)
            {
                var declared = (TypeDeclarationSyntax)syntax.Parent;
                string nested = open.Count > 1 || open[0] != declared ? " Make " + string.Join(", ", open.Where(t => t != declared).Select(t => "`" + t.Identifier.ValueText + "`")) + " partial too." : "";
                int where = syntax.Identifier.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                Report(declared.Identifier, "PCS0540", open.Contains(declared)
                    ? $"`{declared.Identifier.ValueText}` has a [ViewCall] method (`{name}`, line {where}), so it must be partial: `{Head(declared)}`.{nested}"
                    : $"`{declared.Identifier.ValueText}` has a [ViewCall] method (`{name}`, line {where}), and is nested in a class that isn't partial.{nested}");
                return;
            }
            var view = Called(method);
            if (numbers.TryGetValue(view.Id, out var same) && !Same(same.Method, method))
            {
                Report(syntax.Identifier, "PCS0554", $"`{type.Name}.{name}` and `{same.Method.ContainingType.Name}.{same.Method.Name}` get the same number as [ViewCall]s, so one would play as the other. Rename one of them.");
                return;
            }
            numbers[view.Id] = view;
            // What its body asks of the match that no view can (a send, a spawn, a simulated object moved)
            if (syntax.Body != null || syntax.ExpressionBody != null)
                PlainViewBody(syntax, method, ViewKind(method));
        }

        // ---- What the host is told: the static ones, which no object plays ----

        // `"viewCalls"`: each static [ViewCall] with its class, its number and how many values it takes. The class's
        // part has `Purr__Called(int line, ref ShownValues values)`, which the host calls with a made event that
        // names no entity.
        string ViewCallsKey(Func<string, string> path)
        {
            if (staticCalledViews.Count == 0)
                return "";
            return ",\n  \"viewCalls\": [" + string.Join(",", staticCalledViews.Select(v =>
                "\n    { \"class\": " + Json(MetadataName(v.Method.ContainingType)) + ", \"method\": " + Json(v.Method.Name)
                + ", \"view\": " + (v.Verified ? "\"verified\"" : "\"predicted\"")
                + ", \"event\": " + Json(CalledEvent(v)) + ", \"id\": " + v.Id.ToString(CultureInfo.InvariantCulture)
                + ", \"constant\": " + Json(v.Run.Name)
                + ", \"values\": [" + string.Join(", ", v.Handed.Select(h => "{ \"name\": " + Json(h.Text) + ", \"type\": " + Json(h.Purr) + " }")) + "]"
                + ", \"file\": " + Json(path(v.Syntax.SyntaxTree.FilePath))
                + ", \"line\": " + (v.Syntax.Identifier.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture) + " }")) + "\n  ]";
        }
    }
}
