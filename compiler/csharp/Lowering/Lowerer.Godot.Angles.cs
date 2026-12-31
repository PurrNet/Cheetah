// The angles code sets on Godot's nodes (`Rotation`, `RotationDegrees`), which Godot keeps beside how a node is turned: a
// wheel's `Rotation += new Vector3(turn, 0, 0)` goes on past 90 degrees, and a door turned three rounds reads three rounds.
// How it's turned says neither, so where code reads back what it set, the match keeps the angles too (packages/godot/angles.purr).
// What the code does with each node's is gathered here, for the addon to work out which nodes those are, as it knows the
// scenes (godot/addons/purr/build/purr_lower_angles.gd, which gathers the same of GDScript). The C# is lowered with the names
// it found, and again where they aren't those it was lowered with. Every other node's Purr is as it was.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whose angles are kept, as the addon names them: "Player" (a class's own), "Player.Wheel" (the nodes in a field),
        // "Player.Spin()0" (those handed to a method), "@Node3D" (any of Godot's own class)
        HashSet<string> keptAngles = new HashSet<string>(StringComparer.Ordinal);

        const string OwnAngles = "keptAngles";

        static bool IsAngles(string name) => name is "Rotation" or "RotationDegrees" or "GlobalRotation" or "GlobalRotationDegrees";
        static bool AnglesInWorld(string name) => name.StartsWith("Global", StringComparison.Ordinal);
        static bool AnglesInDegrees(string name) => name.EndsWith("Degrees", StringComparison.Ordinal);

        // The angles of a node that an expression is: `Rotation`, `Wheel.RotationDegrees`
        IPropertySymbol AnglesOf(ExpressionSyntax e, CachedModel m) =>
            m.GetSymbolInfo(Strip(e)).Symbol is IPropertySymbol { IsStatic: false } p && IsAngles(p.Name) && IsGodot(p.ContainingType) && p.ContainingType.Name is "Node3D" or "Node2D"
            && !(ReceiverOf(e) is ExpressionSyntax on && m.GetTypeInfo(on).Type is ITypeSymbol type && (IsGodotWheel(type) || IsGodotShape(type))) ? p : null;

        // ---- The kept angles, read and set ----

        bool KeepsAngles(Facts f, ExpressionSyntax node) => keptAngles.Count > 0 && f != null && AngleKeys(f, node).Any(keptAngles.Contains);

        // Those of the node a line has the angles of, as packages/godot/angles.purr takes them: null where none are kept
        string KeptOf(ExpressionSyntax node, SyntaxNode at) =>
            !KeepsAngles(code, node) ? null : !SelfEntity(node, code) ? TheWorld(at) + ", " + EntityText(node) : code.GodotAngles != Access.None ? OwnAngles : null;

        // A node's angles by Godot's name, `turn` being how it's turned, or where `number` a 2D one's angle itself. Those in the
        // world are always worked out: a 2D body's alone are what code set till physics' step
        static string GodotAngles(string name, string turn, bool number, bool flat, string held)
        {
            bool world = AnglesInWorld(name);
            string text = number ? held == null ? turn : world ? "Godot.Wrapped(" + turn + ")" : "Godot.Angle(" + held + ", " + turn + ")"
                : held == null || world ? (flat ? "Godot.Angle(" : "Godot.Euler(") + turn + ")"
                : flat ? "Godot.Angle(" + held + ", Godot.Angle(" + turn + "))" : "Godot.Angles(" + held + ", " + turn + ")";
            return AnglesInDegrees(name) ? "(" + text + " * 57.29578)" : text;
        }

        static string GodotRadians(string name, string value) => AnglesInDegrees(name) ? "(" + value + ") * 0.017453292" : value;

        // What a line does with the angles kept of the code's own node: reads or sets them, or turns or moves it some other way.
        // (Another's are the World's, which what the line does with that node asks for)
        void LearnAngles(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (keptAngles.Count == 0 || !SelfEntity(receiver, f) || !KeepsAngles(f, receiver) || !(symbol is IPropertySymbol) || !(symbol.ContainingType.Name is "Node3D" or "Node2D"))
                return;
            bool write = IsWritten(node);
            if (IsAngles(symbol.Name) && (write || !AnglesInWorld(symbol.Name) || HasBody2D(GodotReceiverType(f, receiver))) || write && symbol.ContainingType.Name == "Node3D" && symbol.Name is "Quaternion" or "GlobalPosition")
                Raise(ref f.GodotAngles, write ? Access.Write : Access.Read);
        }

        // `Wheel.Rotation += turn;` of another node whose angles are kept: they're worked out before its Edit, which has the World
        bool GodotAnglesWritten(AssignmentExpressionSyntax a, IPropertySymbol p, ExpressionSyntax node, SyntaxNode at, int depth) =>
            !AnglesInWorld(p.Name) && KeptOf(node, a) != null && GodotAnglesWritten(a, a.Left, a.OperatorToken.Text.TrimEnd('='), () => Expression(a.Right), p, node, at, depth);

        // ...or by `Hand.RotationDegrees++;`, kept or not
        bool GodotAnglesStepped(ExpressionSyntax e, SyntaxNode at, int depth)
        {
            var place = e is PrefixUnaryExpressionSyntax pre ? pre.Operand : (e as PostfixUnaryExpressionSyntax)?.Operand;
            if (!IsStep(e) || code == null || !(AnglesOf(place, model) is IPropertySymbol p) || !(Strip(place) is MemberAccessExpressionSyntax m) || SelfEntity(m.Expression, code))
                return false;
            string op = e.RawKind is (int)SyntaxKind.PreIncrementExpression or (int)SyntaxKind.PostIncrementExpression ? "+" : "-";
            if (!AnglesInWorld(p.Name) && !IsGodotLayer(model.GetTypeInfo(m.Expression).Type))
                return GodotAnglesWritten(e, place, op, () => "1", p, m.Expression, at, depth);
            string line = AnglesInWorld(p.Name) ? RefuseAt(e, "PCS0515", $"Set all of `{place}` at once: `{place} = ...;`. Calculate the new angle first.") + ";"
                : ParallelEditRefused(e, "Transform") ? null : GodotLayerPlaced(e, m, p.Name, op, "1");
            if (line != null)
            {
                From(at);
                Line(depth, line);
            }
            return true;
        }

        bool GodotAnglesWritten(ExpressionSyntax a, ExpressionSyntax left, string op, Func<string> by, IPropertySymbol p, ExpressionSyntax node, SyntaxNode at, int depth)
        {
            string held = KeptOf(node, a);
            var type = model.GetTypeInfo(Strip(node)).Type;
            bool flat = p.ContainingType.Name == "Node2D", b2 = HasBody2D(type), b3 = HasBody3D(type);
            string body = b2 ? "Box2D.Body" : b3 ? "Box3D.Body" : "Transform";
            bool plain = body == "Transform" && plainParents != null;
            if (ParallelEditRefused(a, body))
                return true;
            string found = EntityText(node), entity = GodotDoes(node) ? Fresh("purrOf") : found, edit = Fresh("purrEd"), to = Fresh("purrTo"), value = by(), world = TheWorld(a);
            if (op != "")
            {
                if (!(op is "+" or "-" or "*" or "/"))
                {
                    From(at);
                    Line(depth, RefuseAt(a, "PCS0515", $"Set all of `{left}` at once: `{left} = ...;`. Calculate the new angle first.") + ";");
                    return true;
                }
                string its = world + ".Get<" + body + ">(" + entity + ")", now = b2 ? its + ".angle" : b3 ? its + ".rotation" : plain ? GodotPlainRead(world, entity, its, "localRotation") : its + ".localRotation";
                value = GodotAngles(p.Name, now, b2, flat, held == null ? null : world + ", " + entity) + " " + op + " (" + value + ")";
            }
            value = GodotRadians(p.Name, value);
            From(at);
            Line(depth, "{");
            if (entity != found)
                Line(depth + 1, $"Entity {entity} = {found};");
            Line(depth + 1, held == null ? $"float {to} = {value};" : flat ? $"float {to} = Godot.Faced({world}, {entity}, {value});" : $"quaternion {to} = Godot.Turned({world}, {entity}, {value});");
            string turned = flat && !b2 ? "Godot.Turn(" + to + ")" : to;
            Line(depth + 1, $"{world}.Edit<{body}>({entity}, {edit}) {{ {(plain ? GodotPlainPut(world, entity, edit, "localRotation", turned) : edit + (b2 ? ".angle" : b3 ? ".rotation" : ".localRotation") + " = " + turned)}; }}");
            Line(depth, "}");
            return true;
        }

        // `Nearest().Rotation`: read of a node that is found once
        string GodotAnglesFound(string name, ExpressionSyntax node, SyntaxNode at, bool flat, bool b2, bool b3)
        {
            string body = b2 ? "Box2D.Body" : b3 ? "Box3D.Body" : "Transform", of = "GodotAnglesOf" + (flat ? "2D" : "3D") + (b2 || b3 ? "Body" : "");
            string read = Use(of, $"// The angles another node has, as Godot keeps them\n{(flat ? "float" : "float3")} {of}(World world, Entity node)\n{{\n    return "
                + GodotAngles("Rotation", b2 ? $"world.Get<{body}>(node).angle" : b3 ? $"world.Get<{body}>(node).rotation" : plainParents == null ? $"world.Get<{body}>(node).localRotation"
                    : GodotPlainRead("world", "node", $"world.Get<{body}>(node)", "localRotation"), b2, flat, "world, node") + ";\n}\n");
            read += "(" + TheWorld(at) + ", " + EntityText(node) + ")";
            return AnglesInDegrees(name) ? "(" + read + " * 57.29578)" : read;
        }

        static bool IsStep(ExpressionSyntax e) =>
            e.RawKind is (int)SyntaxKind.PreIncrementExpression or (int)SyntaxKind.PreDecrementExpression or (int)SyntaxKind.PostIncrementExpression or (int)SyntaxKind.PostDecrementExpression;

        // `RotationDegrees++;`, where it's no plain number: null for any other
        string GodotAnglesStep(ExpressionSyntax one)
        {
            var place = one is PrefixUnaryExpressionSyntax pre ? pre.Operand : ((PostfixUnaryExpressionSyntax)one).Operand;
            return IsStep(one) && one.Parent is ExpressionStatementSyntax && IsGodotHost ? GodotAnglesSet(one, place, one is PrefixUnaryExpressionSyntax by ? by.OperatorToken.Text.Substring(1) : ((PostfixUnaryExpressionSyntax)one).OperatorToken.Text.Substring(1), () => "1.0") : null;
        }

        // The component a made node's angles are, `value` being what code sets them to, and `body` whether it has a 2D body
        static string GodotAnglesMade(bool flat, bool body, string value) =>
            !flat ? "Godot.KeptAngles { set = " + value + ", of = quaternion.Euler(" + value + ") }"
            : "Godot.KeptAngle { set = " + value + ", of = " + (body ? value : "Godot.Angle(Godot.Turn(" + value + "))") + " }";

        // ---- Where Godot works a node's angles out anew, with the same turn left or not ----

        // The node that an expression has Godot do so of (`none` where it doesn't): how it's turned or its place in the world set, a
        // character moved, a node put under another
        bool LetsGo(ExpressionSyntax e, CachedModel m, out ExpressionSyntax node)
        {
            node = null;
            if (e is AssignmentExpressionSyntax a)
            {
                node = ReceiverOf(a.Left);
                return m.GetSymbolInfo(Strip(a.Left)).Symbol is IPropertySymbol { IsStatic: false } p && IsGodot(p.ContainingType)
                    && (p.ContainingType.Name == "Node3D" && p.Name is "Quaternion" or "GlobalPosition" || AnglesOf(a.Left, m) != null && AnglesInWorld(p.Name));
            }
            if (!(e is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsGodot(method.ContainingType))
                return false;
            node = ReceiverOf(call);
            return method.Name == "MoveAndSlide" || method.Name == "MoveAndCollide" && !GodotTests(method, call, m)
                || method.Name == "Reparent" && !(ArgumentFor(call, method, "keepGlobalTransform") is ExpressionSyntax keep && Strip(keep).IsKind(SyntaxKind.FalseLiteralExpression));
        }

        static IEnumerable<ExpressionSyntax> OfLine(SyntaxNode line) =>
            line.DescendantNodesAndSelf(n => !(n is StatementSyntax && n != line) && !(n is AnonymousFunctionExpressionSyntax) && !IsStepOf(line, n)).OfType<ExpressionSyntax>().Where(e => !IsStepOf(line, e));

        // (a loop writes its steps itself, each with what it lets go of)
        static bool IsStepOf(SyntaxNode line, SyntaxNode node) => line is ForStatementSyntax loop && node is ExpressionSyntax step && loop.Incrementors.Contains(step);

        // What a line's nodes that are let go of are told, after it: or before it, where it's a test or a `return`. `asked`: whether
        // there is any, before what the line needs first is written
        List<string> AnglesLetGo(SyntaxNode line, bool asked = false)
        {
            var lines = new List<string>();
            if (keptAngles.Count == 0 || code == null || line is BlockSyntax)
                return lines;
            foreach (var e in OfLine(line))
                if (LetsGo(e, model, out var node) && !InCallLeftOut(e) && !code.SetInSpawn.Contains(e is AssignmentExpressionSyntax set ? set.Left : e) && KeptOf(node, e) is string held)
                {
                    bool flat = GodotPutFlat(SelfEntity(node, code) ? GodotReceiverType(code, node) : model.GetTypeInfo(Strip(node)).Type);
                    if (!asked && held != OwnAngles && GodotDoes(node) && !held.Substring(held.LastIndexOf(' ') + 1).All(c => char.IsLetterOrDigit(c) || c == '_'))
                        Report(node, "PCS0132", $"Store `{node}` in a local before this line, then use the local.");
                    string said = "Godot." + (flat && held != OwnAngles ? "ForgetAngle" : "Forget") + "(" + held + ");";
                    if (!lines.Contains(said))
                        lines.Add(said);
                }
            return lines;
        }

        // Whether `line` lets go of the angles of `node`, which is named again for that
        bool LetsAnglesGo(ExpressionSyntax line, ExpressionSyntax node) =>
            keptAngles.Count > 0 && LetsGo(line, model, out var let) && let != null && Whose(let) == node && KeepsAngles(code, let);

        static bool GodotPutFlat(ITypeSymbol type) => IsGodotFlat(type) || HasBody2D(type);

        static bool LetsGoAfter(SyntaxNode line) => line is ExpressionStatementSyntax or LocalDeclarationStatementSyntax or ExpressionSyntax;

        void LetAnglesGo(SyntaxNode line, int depth, bool after)
        {
            if (keptAngles.Count == 0 || LetsGoAfter(line) != after)
                return;
            foreach (var said in AnglesLetGo(line))
                Beside(depth, said);
        }

        // ---- Whose angles a line has ----

        // The class a value of a type may be a node of, as the addon names it; null where it's no node
        string AngleClass(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol array)
                return AngleClass(array.ElementType);
            if (type is ITypeParameterSymbol || type?.SpecialType == SpecialType.System_Object)
                return "@Node";
            if (!(type is INamedTypeSymbol named) || type.SpecialType != SpecialType.None)
                return null;
            if (IsIdentity(named))
                return Qualified(named);
            if (IsGodotNodeBase(named))
                return named.Name switch { "SimulatedIdentity" => "@Node3D", "SimulatedIdentity2D" => "@Node2D", "SimulatedComponent" => "@Node", var name => "@" + name.Substring("Simulated".Length) };
            if (named.IsGenericType && !IsGodotEntityNode(named))
                return AngleClass(named.TypeArguments.Last());
            return IsGodotEntityNode(named) ? named.Name == "GodotObject" ? "@Node" : "@" + named.Name : named.TypeKind == TypeKind.Interface ? "@Node" : null;
        }

        // Whose node an expression is, by what the addon can look up: the class's own, the nodes of a field, those a method is
        // handed, or any of a class
        IEnumerable<string> AngleKeys(Facts f, ExpressionSyntax node, HashSet<ISymbol> seen = null)
        {
            var m = f.Model;
            if (SelfEntity(node, f))
                return One(AngleClass(f.Identity ?? BoundOf(node, f)?.Type));
            switch (node = Strip(node))
            {
                case CastExpressionSyntax cast:
                    return Narrowed(AngleKeys(f, cast.Expression, seen), m.GetTypeInfo(cast).Type);
                case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.AsExpression):
                    return Narrowed(AngleKeys(f, either.Left, seen), m.GetTypeInfo(either).Type);
                case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.CoalesceExpression):
                    return AngleKeys(f, either.Left, seen).Union(AngleKeys(f, either.Right, seen));
                case ConditionalExpressionSyntax either:
                    return AngleKeys(f, either.WhenTrue, seen).Union(AngleKeys(f, either.WhenFalse, seen));
                case LiteralExpressionSyntax _:
                    return Enumerable.Empty<string>();
                case ElementAccessExpressionSyntax of:
                    return AngleKeys(f, of.Expression, seen);
                case ArrayCreationExpressionSyntax _:
                case ImplicitArrayCreationExpressionSyntax _:
                case BaseObjectCreationExpressionSyntax _:
                    return node.ChildNodes().OfType<InitializerExpressionSyntax>().SelectMany(list => list.Expressions).Where(one => AngleClass(m.GetTypeInfo(one).Type) != null).SelectMany(one => AngleKeys(f, one, seen)).Distinct();
                // One of a list's, or some of them: `Wheels.First()`, `Wheels.Where(...)`
                case InvocationExpressionSyntax call when ReceiverOf(call) is ExpressionSyntax list && m.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } asked
                    && !IsGodot(asked.ContainingType) && !(m.GetSymbolInfo(list).Symbol is INamedTypeSymbol) && m.GetTypeInfo(list).Type is ITypeSymbol listed && ElementOf(listed) != null && AngleClass(listed) != null:
                    return AngleKeys(f, list, seen);
            }
            var type = m.GetTypeInfo(node).Type;
            switch (m.GetSymbolInfo(node).Symbol)
            {
                case ILocalSymbol local:
                    seen ??= new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                    return seen.Add(local) ? Narrowed(AngleLocal(f, local).SelectMany(given => given == null ? One(AngleClass(local.Type)) : AngleKeys(f, given, seen)).Distinct().ToList(), local.Type) : Enumerable.Empty<string>();
                case IParameterSymbol { ContainingSymbol: IMethodSymbol method } handed when facts.TryGetValue(method.OriginalDefinition, out var its) && !its.Entry:
                    return One(AngleHanded(method, handed));
                case ISymbol field when field is IFieldSymbol or IPropertySymbol && !field.IsStatic && IsIdentity(field.ContainingType) && !(field is IPropertySymbol property && !IsAutoProperty(property)):
                    return One(Qualified(field.ContainingType) + "." + field.Name);
            }
            return One(AngleClass(type));
        }

        static string[] One(string key) => new[] { key ?? "@Node" };

        string AngleHanded(IMethodSymbol method, IParameterSymbol handed) => (AngleClass(method.ContainingType) ?? method.ContainingType.Name) + "." + method.Name + "()" + handed.Ordinal;

        // Any node at all is one of the type it's declared or cast to
        IEnumerable<string> Narrowed(IEnumerable<string> keys, ITypeSymbol type) =>
            AngleClass(type) is string of ? keys.Select(key => key[0] == '@' ? of : key).Distinct() : keys;

        // What a local is given, and null for a node that some call or pattern names it
        IEnumerable<ExpressionSyntax> AngleLocal(Facts f, ILocalSymbol local)
        {
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            yield return declared switch
            {
                VariableDeclaratorSyntax { Initializer: { } first } => first.Value,
                ForEachStatementSyntax loop => loop.Expression,
                SingleVariableDesignationSyntax { Parent: DeclarationPatternSyntax { Parent: IsPatternExpressionSyntax test } } => test.Expression,
                _ => null,
            };
            foreach (var set in f.Code.DescendantNodes().OfType<AssignmentExpressionSyntax>())
                if (isIt(Strip(set.Left)) || Strip(set.Left) is ElementAccessExpressionSyntax at && isIt(Strip(at.Expression)))
                    yield return set.Right;
            foreach (var call in f.Code.DescendantNodes().OfType<InvocationExpressionSyntax>())
                if (PutsIn(call) && isIt(Strip(((MemberAccessExpressionSyntax)call.Expression).Expression)))
                    foreach (var argument in call.ArgumentList.Arguments.Where(one => AngleClass(f.Model.GetTypeInfo(one.Expression).Type) != null))
                        yield return argument.Expression;
            bool isIt(ExpressionSyntax e) => e is IdentifierNameSyntax name && name.Identifier.ValueText == local.Name && Same(f.Model.GetSymbolInfo(name).Symbol, local);
        }

        // Whether a call puts what it's handed in a list, a set, a queue or a dictionary
        static bool PutsIn(InvocationExpressionSyntax call) => call.Expression is MemberAccessExpressionSyntax { Name: var name }
            && name.Identifier.ValueText is "Add" or "Insert" or "AddRange" or "InsertRange" or "Enqueue" or "Push" or "TryAdd";

        // The component the angles are in, said in a line of its own where the code turns other nodes by them and names none that
        // has it: its name is what brings the functions of packages/godot/angles.purr (PurrLowerAngles.named has GDScript's)
        static string AnglesNamed(string purr) => string.Concat(new[] { ("KeptAngle", @"Godot\.(Faced|ForgetAngle|Wrapped)\("), ("KeptAngles", @"Godot\.(Angles|Turned|Forget)\((?!" + OwnAngles + @"\b)") }
            .Where(one => Regex.IsMatch(purr, one.Item2) && !Regex.IsMatch(purr, @"\b" + one.Item1 + @"\b")).Select(one => "\n// No other line names Godot." + one.Item1 + "\n"));

        // ---- What the code does with them, for the addon (the manifest's `"angles"`) ----

        // What is done with the angles of what one name names, as purr_lower_angles.gd's `found` has it
        sealed class AngleUses
        {
            public readonly SortedDictionary<string, bool> Sets = new SortedDictionary<string, bool>(StringComparer.Ordinal); // each part, and whether it stays where how a node is turned says the same
            public readonly SortedSet<string> Raw = new SortedSet<string>(StringComparer.Ordinal);     // the parts whose number counts as it is
            public readonly SortedSet<string> Clamped = new SortedSet<string>(StringComparer.Ordinal); // ...those read only to be kept within bounds
            public readonly SortedSet<string> To = new SortedSet<string>(StringComparer.Ordinal);      // whose angles are set from them
            public bool Asks, Own, Lets;
        }

        sealed class AngleGiven
        {
            public readonly SortedSet<string> From = new SortedSet<string>(StringComparer.Ordinal);
            public string Type = "";
            public bool Loose; // a method that something other than a call names, which may be handed any
        }

        // The manifest's `"angles"`: null where no code of the match's sets any, nor was lowered as if it did. `classes`: the node
        // each class of the match's is, for one that no scene has
        string AnglesFile()
        {
            var found = new SortedDictionary<string, AngleUses>(StringComparer.Ordinal);
            var given = new SortedDictionary<string, AngleGiven>(StringComparer.Ordinal);
            AngleUses of(string key) => found.TryGetValue(key, out var had) ? had : found[key] = new AngleUses();
            AngleGiven into(string key, string type = "") => given.TryGetValue(key, out var had) ? had : given[key] = new AngleGiven { Type = type };
            var classes = new HashSet<string>(identityRecords.Select(one => Qualified(one.Type)));
            foreach (var f in facts.Values.Where(f => f.Match && f.Code != null))
            {
                model = f.Model;
                foreach (var e in Seen(f).OfType<ExpressionSyntax>())
                {
                    if (LetsGo(e, f.Model, out var let))
                        foreach (var key in AngleKeys(f, let))
                            (of(key).Lets, of(key).Own) = (true, of(key).Own | SelfEntity(let, f));
                    AnglesGiven(f, e, classes, into);
                    if (!(e is SimpleNameSyntax or MemberAccessExpressionSyntax or MemberBindingExpressionSyntax) || e.Parent is MemberAccessExpressionSyntax through && through.Name == e
                        || e.Parent is MemberBindingExpressionSyntax || !(AnglesOf(e, f.Model) is IPropertySymbol p))
                        continue;
                    var node = ReceiverOf(e);
                    foreach (var key in AngleKeys(f, node))
                    {
                        of(key).Own |= SelfEntity(node, f);
                        if (!IsWritten(e))
                            AnglesRead(f, of(key), e, p, node);
                        else if (!AnglesInWorld(p.Name))
                            AnglesSet(f, of(key), e, p, node);
                    }
                }
            }
            if (keptAngles.Count == 0 && !found.Values.Any(its => its.Sets.Count > 0))
                return null;
            string names(IEnumerable<string> some) => "{" + string.Join(", ", some.Select(name => Json(name) + ": true")) + "}";
            string flag(bool is_) => is_ ? "true" : "false";
            return "{\n    \"kept\": [" + string.Join(", ", keptAngles.OrderBy(key => key, StringComparer.Ordinal).Select(Json)) + "],\n    \"found\": {"
                + string.Join(",", found.Select(one => $"\n      {Json(one.Key)}: {{\"sets\": {{{string.Join(", ", one.Value.Sets.Select(set => Json(set.Key) + ": " + flag(set.Value)))}}}, \"raw\": {names(one.Value.Raw)}, \"clamped\": {names(one.Value.Clamped)}, "
                    + $"\"asks\": {flag(one.Value.Asks)}, \"to\": {names(one.Value.To)}, \"own\": {flag(one.Value.Own)}, \"lets\": {flag(one.Value.Lets)}}}"))
                + "\n    },\n    \"given\": {" + string.Join(",", given.Select(one => $"\n      {Json(one.Key)}: {{\"from\": {names(one.Value.From)}, \"type\": {Json(one.Value.Type)}{(one.Value.Loose ? ", \"loose\": true" : "")}}}")) + "\n    },\n    \"classes\": {"
                + string.Join(", ", identityRecords.Select(one => (Name: Qualified(one.Type), Of: AngleClass(Lineage(one.Type).Last().BaseType))).Where(one => one.Of != null && one.Of != "@Node").Select(one => Json(one.Name) + ": " + Json(one.Of.Substring(1)))) + "}\n  }";
        }

        // The nodes a line hands to a method of the game's, or puts in a field
        void AnglesGiven(Facts f, ExpressionSyntax e, HashSet<string> classes, Func<string, string, AngleGiven> into)
        {
            var m = f.Model;
            void put(ExpressionSyntax place, ExpressionSyntax value)
            {
                if (AngleClass(m.GetTypeInfo(value).Type) == null && AngleClass(m.GetTypeInfo(place).Type) == null)
                    return;
                foreach (var key in AngleKeys(f, place).Where(key => key[0] != '@' && !key.Contains('(') && !classes.Contains(key)))
                    into(key, "").From.UnionWith(Narrowed(AngleKeys(f, value), m.GetTypeInfo(place).Type));
            }
            switch (e)
            {
                case AssignmentExpressionSyntax set when set.Right is ExpressionSyntax value && (AngleClass(m.GetTypeInfo(set.Left).Type) != null):
                    put(set.Left, value);
                    return;
                case InvocationExpressionSyntax call when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    if (facts.TryGetValue(method.OriginalDefinition, out var its) && !its.Entry)
                    {
                        foreach (var handed in method.OriginalDefinition.Parameters.Where(p => AngleClass(p.Type) != null))
                        {
                            var all = into(AngleHanded(method.OriginalDefinition, handed), AngleClass(handed.Type));
                            if (ArgumentFor(call, method.Parameters[handed.Ordinal]) is ExpressionSyntax argument)
                                all.From.UnionWith(Narrowed(AngleKeys(f, argument), handed.Type));
                            else
                                all.Loose |= handed.IsParams;
                        }
                    }
                    else if (PutsIn(call) && ReceiverOf(call) is ExpressionSyntax list && AngleClass(m.GetTypeInfo(list).Type) != null)
                    {
                        foreach (var argument in call.ArgumentList.Arguments.Where(one => AngleClass(m.GetTypeInfo(one.Expression).Type) != null))
                            put(list, argument.Expression);
                    }
                    return;
                case SimpleNameSyntax name when !(WholeName(name).Parent is InvocationExpressionSyntax called && called.Expression == WholeName(name)) && m.GetSymbolInfo(name).Symbol is IMethodSymbol named
                    && facts.TryGetValue(named.OriginalDefinition, out var of) && !of.Entry:
                    foreach (var handed in named.OriginalDefinition.Parameters.Where(p => AngleClass(p.Type) != null))
                        into(AngleHanded(named.OriginalDefinition, handed), AngleClass(handed.Type)).Loose = true;
                    return;
            }
        }

        static ExpressionSyntax WholeName(SimpleNameSyntax name) => name.Parent is MemberAccessExpressionSyntax of && of.Name == name ? of : name;

        static readonly string[] AngleParts = { "x", "y", "z" };

        static string NodeText(ExpressionSyntax node) => node == null || Strip(node) is ThisExpressionSyntax or BaseExpressionSyntax ? "" : Strip(node).ToString().Replace("this.", "");

        // ---- What a line sets them to ----

        void AnglesSet(Facts f, AngleUses its, ExpressionSyntax target, IPropertySymbol p, ExpressionSyntax node)
        {
            bool flat = p.ContainingType.Name == "Node2D", degrees = AnglesInDegrees(p.Name);
            var a = target.FirstAncestorOrSelf<AssignmentExpressionSyntax>();
            bool step = target.Parent is ExpressionSyntax { Parent: ExpressionStatementSyntax } by && IsStep(by); // (`RotationDegrees++;` reads none back)
            string op = step ? "+" : a != null && Strip(a.Left) == Strip(target) ? a.OperatorToken.Text.TrimEnd('=') : "?";
            foreach (var part in flat ? new[] { "a" } : AngleParts)
            {
                var to = !step && op is ("" or "+" or "-") ? SpanOf(f, a.Right, part, flat, (NodeText(node), p.Name)) : AngleSpan.Any;
                if (op == "" ? to.Same : op is "+" or "-" && to.IsZero)
                    continue;
                double most = (part == "x" ? 1.569 : 3.1415) * (degrees ? 180 / Math.PI : 1); // (about x, short of straight up)
                bool stays = op == "" && to.From >= -most && to.To <= most;
                its.Sets[part] = stays && (!its.Sets.TryGetValue(part, out bool had) || had);
                its.Asks |= op != "" && part == "x" || !(op is "" or "+" or "-");
                if (!(op is "" or "+" or "-"))
                    its.Raw.Add(part);
            }
        }

        // The numbers a value may be, or `Same`: the part of the node's own angles it goes to
        struct AngleSpan
        {
            public double From, To;
            public bool Same;
            public static readonly AngleSpan Any = new AngleSpan { From = double.NegativeInfinity, To = double.PositiveInfinity }, Own = new AngleSpan { Same = true };
            public static AngleSpan Of(double from, double to) => double.IsNaN(from) || double.IsNaN(to) ? Any : new AngleSpan { From = from, To = to };
            public bool IsZero => !Same && From == 0 && To == 0;
            bool Known => !Same && !double.IsInfinity(From) && !double.IsInfinity(To);
            public AngleSpan Or(AngleSpan other) => Same ? other : other.Same ? this : Of(Math.Min(From, other.From), Math.Max(To, other.To));
            public static AngleSpan operator +(AngleSpan a, AngleSpan b) => b.IsZero ? a : a.IsZero ? b : a.Known && b.Known ? Of(a.From + b.From, a.To + b.To) : Any;
            public static AngleSpan operator -(AngleSpan a) => a.IsZero || a.Same ? a.Same ? Any : a : Of(-a.To, -a.From);
            public static AngleSpan operator *(AngleSpan a, AngleSpan b)
            {
                if (a.IsZero || b.IsZero) return Of(0, 0);
                if (!a.Known || !b.Known) return Any;
                var all = new[] { a.From * b.From, a.From * b.To, a.To * b.From, a.To * b.To };
                return Of(all.Min(), all.Max());
            }
            public static AngleSpan operator /(AngleSpan a, AngleSpan b) => a.IsZero ? a : a.Known && b.Known && b.From == b.To && b.From != 0 ? a * Of(1 / b.From, 1 / b.From) : Any;
        }

        // What a number (`flat`, or a vector's part once it's a number) or the part of a vector may be. `own`: the node it's set on, and
        // by which name of its angles
        AngleSpan SpanOf(Facts f, ExpressionSyntax e, string part, bool number, (string Node, string Name) own, int deep = 0)
        {
            var m = f.Model;
            e = Strip(e);
            if (e == null || deep > 20)
                return AngleSpan.Any;
            AngleSpan of(ExpressionSyntax inner, bool? isNumber = null) => SpanOf(f, inner, part, isNumber ?? number, own, deep + 1);
            if (number && m.GetConstantValue(e) is { HasValue: true, Value: { } constant } && constant is IConvertible and not string and not bool and not char)
                return AngleSpan.Of(Convert.ToDouble(constant), Convert.ToDouble(constant));
            if (AnglesOf(e, m) is IPropertySymbol same)
                return !IsWritten(e) && (NodeText(ReceiverOf(e)), same.Name) == own && number == (part == "a") ? AngleSpan.Own : AngleSpan.Any;
            switch (e)
            {
                case CastExpressionSyntax cast:
                    return of(cast.Expression);
                case PrefixUnaryExpressionSyntax sign when sign.IsKind(SyntaxKind.UnaryMinusExpression):
                    return -of(sign.Operand);
                case ConditionalExpressionSyntax either:
                    return of(either.WhenTrue).Or(of(either.WhenFalse));
                case BinaryExpressionSyntax both:
                    // (a vector times a number, or a number times a vector, is part by part)
                    bool isNumber(ExpressionSyntax side) => number || m.GetTypeInfo(side).Type is not { Name: "Vector3" };
                    var (left, right) = (of(both.Left, isNumber(both.Left)), of(both.Right, isNumber(both.Right)));
                    return both.Kind() switch
                    {
                        SyntaxKind.AddExpression => left + right,
                        SyntaxKind.SubtractExpression => left + -right,
                        SyntaxKind.MultiplyExpression => left * right,
                        SyntaxKind.DivideExpression => left / right,
                        _ => AngleSpan.Any,
                    };
                // `Rotation.X`, for x
                case MemberAccessExpressionSyntax of1 when number && of1.Name.Identifier.ValueText == part.ToUpperInvariant() && AnglesOf(of1.Expression, m) != null:
                    return SpanOf(f, of1.Expression, part, false, own, deep + 1);
                case MemberAccessExpressionSyntax fixed_ when !number && m.GetSymbolInfo(fixed_).Symbol is { IsStatic: true, ContainingType: { Name: "Vector3" } }:
                    double at = (fixed_.Name.Identifier.ValueText, part) switch
                    {
                        ("One", _) or ("Right", "x") or ("Up", "y") or ("Back", "z") => 1,
                        ("Left", "x") or ("Down", "y") or ("Forward", "z") => -1,
                        ("Zero" or "Right" or "Up" or "Back" or "Left" or "Down" or "Forward", _) => 0,
                        _ => double.PositiveInfinity,
                    };
                    return AngleSpan.Of(double.IsInfinity(at) ? -at : at, at);
                case BaseObjectCreationExpressionSyntax made when !number:
                    var args = made.ArgumentList?.Arguments ?? default;
                    return args.Count == 3 && args.All(one => one.NameColon == null) ? of(args[Array.IndexOf(AngleParts, part)].Expression, true) : args.Count == 0 && made.Initializer == null ? AngleSpan.Of(0, 0) : AngleSpan.Any;
                case IdentifierNameSyntax name when !number && m.GetSymbolInfo(name).Symbol is ILocalSymbol local:
                    var may = AngleLocal(f, local).Select(value => value == null ? AngleSpan.Any : of(value)).Aggregate((a, b) => a.Same && b.Same ? a : a.Same || b.Same ? AngleSpan.Any : a.Or(b));
                    foreach (var written in f.Code.DescendantNodes().OfType<MemberAccessExpressionSyntax>().Where(one => one.Name.Identifier.ValueText == part.ToUpperInvariant() && IsWritten(one) && Same(m.GetSymbolInfo(one.Expression).Symbol, local)))
                        may = written.Parent is AssignmentExpressionSyntax given && given.IsKind(SyntaxKind.SimpleAssignmentExpression) ? may.Or(of(given.Right, true)) : AngleSpan.Any;
                    return may;
                case InvocationExpressionSyntax call when number && m.GetSymbolInfo(call).Symbol is IMethodSymbol { ContainingType: { Name: "Mathf" or "MathF" or "Math" or "GD" } } method:
                    AngleSpan arg(int i) => call.ArgumentList.Arguments.Count > i ? of(call.ArgumentList.Arguments[i].Expression, true) : AngleSpan.Any;
                    double by = method.Name == "DegToRad" ? Math.PI / 180 : 180 / Math.PI;
                    return method.Name switch
                    {
                        "DegToRad" or "RadToDeg" => arg(0) * AngleSpan.Of(by, by),
                        "Sin" or "Cos" => AngleSpan.Of(-1, 1),
                        "Clamp" => AngleSpan.Of(arg(1).Same ? double.NegativeInfinity : arg(1).From, arg(2).Same ? double.PositiveInfinity : arg(2).To),
                        "RandRange" => AngleSpan.Of(arg(0).Same ? double.NegativeInfinity : arg(0).From, arg(1).Same ? double.PositiveInfinity : arg(1).To),
                        _ => AngleSpan.Any,
                    };
            }
            return AngleSpan.Any;
        }

        // ---- What a line reads them for ----

        void AnglesRead(Facts f, AngleUses its, ExpressionSyntax read, IPropertySymbol p, ExpressionSyntax node)
        {
            bool flat = p.ContainingType.Name == "Node2D";
            // Those in the world are worked out whatever code set, but a 2D body's
            if (AnglesInWorld(p.Name) && !(flat && HasBody2D(SelfEntity(node, f) ? GodotReceiverType(f, node) : f.Model.GetTypeInfo(node).Type)) || WorkedOutAnew(f, read, NodeText(node)))
                return;
            bool whole = true;
            foreach (var part in flat ? new[] { "a" } : AngleParts)
            {
                var use = new AngleUse { Uses = its, Of = NodeText(node) + "." + part };
                GoesInto(f, use, read, new AngleValue { Part = part, Vector = !flat, Degrees = AnglesInDegrees(p.Name), Plain = true });
                whole &= use.Whole;
            }
            its.Asks |= !whole;
        }

        sealed class AngleUse
        {
            public AngleUses Uses;
            public string Of;           // the part it's read of, as the code names it
            public bool Whole = true;   // it only turns something, with the other parts and with nothing added
            public readonly HashSet<SyntaxNode> Seen = new HashSet<SyntaxNode>();

            public void Raw(AngleValue value) { Uses.Raw.Add(value.Part0 ?? value.Part); Whole = false; }
        }

        // An angle on its way: the part of a vector it is, or a number; in degrees or in radians; with nothing added to it; times
        // something; and the bounds it's kept within
        struct AngleValue
        {
            public string Part, Part0; // (`Part0`: the part it was read of, where it's another's by now)
            public bool Vector, Degrees, Plain, Times;
            public AngleSpan? Within;
        }

        // What an angle goes into, from the expression `e` on. It turns something, whichever of the numbers that say the same
        // turn it is, or its number counts as it is
        void GoesInto(Facts f, AngleUse use, ExpressionSyntax e, AngleValue value)
        {
            if (!use.Seen.Add(e))
                return;
            var m = f.Model;
            var added = value;
            added.Plain = false;
            switch (e.Parent)
            {
                case ParenthesizedExpressionSyntax or CheckedExpressionSyntax:
                    GoesInto(f, use, (ExpressionSyntax)e.Parent, value);
                    return;
                case CastExpressionSyntax cast when m.GetTypeInfo(cast).Type?.SpecialType is SpecialType.System_Single or SpecialType.System_Double:
                    GoesInto(f, use, cast, value);
                    return;
                case MemberAccessExpressionSyntax of when of.Expression == e && value.Vector && of.Name.Identifier.ValueText is "X" or "Y" or "Z":
                    if (of.Name.Identifier.ValueText != value.Part.ToUpperInvariant() || IsWritten(of))
                        return;
                    use.Whole = value.Vector = false;
                    GoesInto(f, use, of, value);
                    return;
                case PrefixUnaryExpressionSyntax sign when sign.IsKind(SyntaxKind.UnaryMinusExpression) || sign.IsKind(SyntaxKind.UnaryPlusExpression):
                    GoesInto(f, use, sign, added);
                    return;
                case BinaryExpressionSyntax sum when (sum.IsKind(SyntaxKind.AddExpression) || sum.IsKind(SyntaxKind.SubtractExpression)) && m.GetTypeInfo(sum).Type?.SpecialType != SpecialType.System_String:
                    GoesInto(f, use, sum, added);
                    return;
                case BinaryExpressionSyntax times when times.IsKind(SyntaxKind.MultiplyExpression) || times.IsKind(SyntaxKind.DivideExpression):
                    added.Times = true;
                    GoesInto(f, use, times, added);
                    return;
                case ConditionalExpressionSyntax either when either.Condition != e:
                    GoesInto(f, use, either, value);
                    return;
                case AssignmentExpressionSyntax set when set.Right == e && set.OperatorToken.Text is "=" or "+=" or "-=":
                    AngleSetTo(f, use, set, set.IsKind(SyntaxKind.SimpleAssignmentExpression) ? value : added);
                    return;
                case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax } } local } when m.GetDeclaredSymbol(local) is ILocalSymbol held:
                    AngleHeld(f, use, held, value);
                    return;
                case ArgumentSyntax argument when AngleArgument(f, use, argument, value, added):
                    return;
                case ExpressionStatementSyntax:
                    return;
            }
            use.Raw(value);
        }

        static AngleValue PartOf(AngleValue value, string part)
        {
            (value.Part0, value.Part, value.Vector) = (value.Part0 ?? value.Part, part.ToLowerInvariant(), true);
            return value;
        }

        void AngleSetTo(Facts f, AngleUse use, AssignmentExpressionSyntax set, AngleValue value)
        {
            var m = f.Model;
            var to = Strip(set.Left);
            if (AnglesOf(to, m) is IPropertySymbol p)
            {
                var node = ReceiverOf(to);
                bool own = value.Within is AngleSpan within && use.Of == NodeText(node) + "." + value.Part && within.From >= -(value.Part == "x" ? 1.569 : 3.1415) * (value.Degrees ? 180 / Math.PI : 1)
                    && within.To <= (value.Part == "x" ? 1.569 : 3.1415) * (value.Degrees ? 180 / Math.PI : 1);
                if (value.Times || value.Degrees != AnglesInDegrees(p.Name) || value.Within != null && !own || p.ContainingType.Name == "Node2D" == value.Vector)
                {
                    use.Raw(value);
                    return;
                }
                use.Whole &= value.Plain && value.Vector && value.Part0 == null && !AngleChanged(f, set.Right);
                if (own)
                    use.Uses.Clamped.Add(value.Part0 ?? value.Part);
                use.Uses.To.UnionWith(AngleKeys(f, node));
            }
            else if (m.GetSymbolInfo(to).Symbol is ILocalSymbol local)
                AngleHeld(f, use, local, value);
            else if (!value.Vector && to is MemberAccessExpressionSyntax part && part.Name.Identifier.ValueText is "X" or "Y" or "Z" && m.GetSymbolInfo(part.Expression).Symbol is ILocalSymbol vector
                && m.GetTypeInfo(part.Expression).Type is { Name: "Vector3" })
                AngleHeld(f, use, vector, PartOf(value, part.Name.Identifier.ValueText));
            else
                use.Raw(value);
        }

        // Whether a local that holds a node's angles has had a part of them set since
        static bool AngleChanged(Facts f, ExpressionSyntax e) => Strip(e) is IdentifierNameSyntax name && f.Model.GetSymbolInfo(name).Symbol is ILocalSymbol local
            && f.Code.DescendantNodes().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == local.Name && IsWritten(id.Parent is MemberAccessExpressionSyntax of && of.Expression == id ? of : id) && Same(f.Model.GetSymbolInfo(id).Symbol, local));

        // ...what a local or a parameter that has it is used for
        void AngleHeld(Facts f, AngleUse use, ISymbol held, AngleValue value)
        {
            foreach (var id in f.Code.DescendantNodes().OfType<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == held.Name && !IsWritten(id) && Same(f.Model.GetSymbolInfo(id).Symbol, held)))
                GoesInto(f, use, id, value);
        }

        bool AngleArgument(Facts f, AngleUse use, ArgumentSyntax argument, AngleValue value, AngleValue added)
        {
            var m = f.Model;
            if (!(argument.Parent is ArgumentListSyntax list) || argument.NameColon != null || !argument.RefKindKeyword.IsKind(SyntaxKind.None))
                return false;
            int at = list.Arguments.IndexOf(argument);
            bool turns = !value.Degrees && !value.Times && value.Within == null;
            if (list.Parent is BaseObjectCreationExpressionSyntax made)
            {
                var type = m.GetTypeInfo(made).Type;
                if (!IsGodot(type))
                    return false;
                if (type.Name == "Vector3" && list.Arguments.Count == 3 && !value.Vector)
                {
                    use.Whole = false;
                    GoesInto(f, use, made, PartOf(value, AngleParts[at]));
                    return true;
                }
                return turns && !value.Vector && type.Name is "Quaternion" or "Basis" && list.Arguments.Count == 2 && at == 1 && !(use.Whole = false);
            }
            if (!(list.Parent is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return false;
            if (method.ContainingType.Name is "Mathf" or "MathF" or "Math" && !value.Vector)
            {
                AngleSpan arg(int i) => SpanOf(f, list.Arguments[i].Expression, "a", true, ("", ""));
                switch (method.Name)
                {
                    case "Sin" or "Cos" or "Tan" or "AngleDifference" when turns:
                    case "LerpAngle" or "RotateToward" when turns && at == 1:
                        return true;
                    case "LerpAngle" or "RotateToward" when turns && at == 0:
                        GoesInto(f, use, call, added);
                        return true;
                    case "DegToRad" when value.Degrees:
                    case "RadToDeg" when !value.Degrees:
                        value.Degrees = !value.Degrees;
                        GoesInto(f, use, call, value);
                        return true;
                    case "Clamp" when at == 0:
                        (value.Within, value.Times) = (AngleSpan.Of(arg(1).From, arg(2).To), false);
                        GoesInto(f, use, call, value);
                        return true;
                    case "Wrap" when at == 0 && !value.Times && arg(1) is var from && arg(2) is var to && from.From == from.To && to.From == to.To && Math.Abs(to.From - from.From - (value.Degrees ? 360 : 2 * Math.PI)) < 0.001:
                        GoesInto(f, use, call, added);
                        return true;
                }
                return false;
            }
            if (IsGodot(method.ContainingType))
                return turns && (method.Name == "FromEuler" && method.ContainingType.Name is "Quaternion" or "Basis" && value.Vector && (use.Whole &= value.Plain && value.Part0 == null && !AngleChanged(f, argument.Expression)) | true
                    || !value.Vector && (method.Name == "FromAngle" || method.Name == "Rotated" && at == list.Arguments.Count - 1));
            if (!facts.TryGetValue(method.OriginalDefinition, out var its) || its.Code == null || method.IsVirtual || method.IsAbstract || method.IsOverride || at >= method.Parameters.Length || method.Parameters[at].IsParams)
                return false;
            use.Whole = false;
            AngleHeld(its, use, its.Method.Parameters[at], value);
            return true;
        }

        // Whether Godot has just worked the angles of `node` out anew where a line reads them, with nothing between that may set any
        bool WorkedOutAnew(Facts f, SyntaxNode at, string node)
        {
            for (var line = at.FirstAncestorOrSelf<StatementSyntax>(); line != null; line = line.Parent as StatementSyntax ?? (line.Parent as ElseClauseSyntax)?.Parent as StatementSyntax)
            {
                if (line.Parent is BlockSyntax block)
                    for (int i = block.Statements.IndexOf(line) - 1; i >= 0; i--)
                    {
                        var before = block.Statements[i];
                        if (LetsGoAfter(before) && OfLine(before).Any(e => LetsGo(e, f.Model, out var of) && NodeText(of) == node))
                            return true;
                        if (before.DescendantNodesAndSelf().Any(n => n is AwaitExpressionSyntax or YieldStatementSyntax || n is AssignmentExpressionSyntax set && AnglesOf(set.Left, f.Model) != null
                            || n is InvocationExpressionSyntax call && f.Model.GetSymbolInfo(call).Symbol is not IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } }))
                            return false;
                    }
                if (line is ForStatementSyntax or CommonForEachStatementSyntax or WhileStatementSyntax or DoStatementSyntax or LocalFunctionStatementSyntax)
                    return false;
            }
            return false;
        }
    }
}
