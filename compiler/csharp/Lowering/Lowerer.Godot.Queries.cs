// Godot's physics queries in a Godot .NET game's simulated C#: `space.IntersectRay(query)`, `IntersectShape` and
// `CastMotion`, `space` the world's DirectSpaceState or `Simulated.Rewind3D()`. A query is no object in Purr: each of its
// values is a local of its own (`query_from`, `query_mask`), and what the cast is chosen by (its shape, what it passes by,
// whether it meets what it starts in) is known as the code is lowered. Every setting of one is used or refused, as
// GDScript's are (_query_assign and _shape_assign in godot/addons/purr/build/purr_lower_ctx.gd).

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
        // A query the code made. Its locals begin with `Name`
        sealed class GodotQuery
        {
            public string Name;
            public ISymbol Of;       // The local that holds it, null for one written in the call that casts it
            public bool Ray, Flat, Moves;
            public bool Bad;         // What is wrong with it is said
            // `Shape`, `Exclude` and `HitFromInside` as they are set, in the order written. `At` is null where it is made
            public readonly List<(string Member, SyntaxNode At, string Value)> Sets = new List<(string, SyntaxNode, string)>();
        }

        // A shape the code made for a query: each of its sizes that is set, a constant or a local's name
        sealed class GodotQueryShape
        {
            public string Name, Kind;
            public readonly Dictionary<string, string> Sizes = new Dictionary<string, string>(StringComparer.Ordinal);
        }

        readonly Dictionary<ISymbol, GodotQuery> godotQueries = new Dictionary<ISymbol, GodotQuery>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, GodotQueryShape> godotQueryShapes = new Dictionary<ISymbol, GodotQueryShape>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, (string pos, string rot, bool is2d)> godotTransformVars = new Dictionary<ISymbol, (string, string, bool)>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> godotOverlapLists = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // `var f = space.CastMotion(query);`: `f[0]` and `f[1]` are its fraction
        readonly HashSet<ISymbol> godotCastMotions = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        const string InTheCast = "it's written where the query is cast";
        // How many methods that make a query are being written where they are called, whose locals need names of their own there
        int godotQueryCalls;

        static readonly Dictionary<string, string[]> GodotQueryShapeSizes = new Dictionary<string, string[]>(StringComparer.Ordinal)
        {
            ["SphereShape3D"] = new[] { "Radius" }, ["BoxShape3D"] = new[] { "Size" }, ["CapsuleShape3D"] = new[] { "Radius", "Height" },
            ["CircleShape2D"] = new[] { "Radius" }, ["RectangleShape2D"] = new[] { "Size" }, ["CapsuleShape2D"] = new[] { "Radius", "Height" },
        };

        static bool IsGodotQuery(ITypeSymbol type) =>
            type?.Name is "PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D" or "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D" && IsGodot(type);

        static bool IsGodotTransform(ITypeSymbol type) => type?.Name is "Transform3D" or "Transform2D" && IsGodot(type);

        static bool IsGodotSpace(ITypeSymbol type) => type?.Name is "PhysicsDirectSpaceState3D" or "PhysicsDirectSpaceState2D" && IsGodot(type);

        // Whether a call casts a query: `space.IntersectRay(query)` and the like
        static bool IsGodotCast(IMethodSymbol method) =>
            method?.Name is "IntersectRay" or "IntersectShape" or "CastMotion" && IsGodotSpace(method.ContainingType);

        static string GodotQueryAdvice(ITypeSymbol type) => type.Name.StartsWith("PhysicsRay", StringComparison.Ordinal)
            ? $"Make this query in the method that casts it: `var query = {type.Name}.Create(from, to);`. A method that only makes one works too."
            : $"Make this query in the method that casts it: `var query = new {type.Name} {{ Shape = ..., Transform = GlobalTransform }};`. A method that only makes one works too.";

        // ---- What the casts read of the code: facts ----

        // `GetRid()` of the code's own body: a cast that passes it by is given the body
        void GodotLearnRid(Facts f, InvocationExpressionSyntax call, ITypeSymbol nodeType)
        {
            var within = call.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault();
            if (within == null || !(within is MethodDeclarationSyntax makes && IsGodotQuery(f.Model.GetTypeInfo(makes.ReturnType).Type))
                && !within.Under<InvocationExpressionSyntax>().Any(c => f.Model.GetSymbolInfo(c).Symbol is IMethodSymbol { Name: "IntersectRay" or "CastMotion" } m && IsGodotCast(m)))
                return;
            if (IsGodot3DBody(nodeType)) f.GodotBody3D = Max(f.GodotBody3D, Access.Read);
            else if (IsGodot2DBody(nodeType)) f.GodotBody2D = Max(f.GodotBody2D, Access.Read);
        }

        // ---- Statements ----

        // Recognizes the lines of a query (`GetWorld3D().DirectSpaceState`, `Simulated.Rewind3D()`, a query, a shape or a
        // transform made or set, `IntersectRay`, `IntersectShape`, `CastMotion`), and those GodotWritten writes. How many
        // statements it wrote, 0 for any other
        int GodotPhysicsQueryStatement(IReadOnlyList<StatementSyntax> statements, int index, int depth)
        {
            if (!IsGodotHost || code == null) return 0;
            var statement = statements[index];
            if (statement is ExpressionStatementSyntax written)
                return GodotWritten(written.Expression, written, depth) || written.Expression is AssignmentExpressionSyntax assign && GodotQueryAssigned(assign, written, depth) ? 1 : 0;
            if (!(statement is LocalDeclarationStatementSyntax decl) || decl.Declaration.Variables.Count != 1 || !(decl.Declaration.Variables[0] is { Initializer: { } first } local)
                || !(model.GetDeclaredSymbol(local) is ILocalSymbol of))
                return 0;
            var init = Strip(first.Value);
            string name = local.Identifier.ValueText;

            // `var n = space.IntersectShape(query[, maxResults]).Count;`
            if (GodotOverlapCounted(init) is InvocationExpressionSyntax counted)
            {
                code.Taken.Add(name);
                GodotOverlap(statement, counted, null, $"int {name} = ", depth);
                return 1;
            }
            if (init is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsGodotCast(method))
            {
                if (method.Name == "IntersectRay") GodotRayCast(statement, call, of, depth);
                else if (method.Name == "CastMotion") GodotMotionCast(statement, call, of, depth);
                else GodotOverlap(statement, call, of, null, depth);
                return 1;
            }

            // The local's own type: `var` and what is written are the same
            var type = of.Type;
            // `var space = GetWorld3D().DirectSpaceState;`: Purr passes `physics` (or `physics.Rewind(...)`) where it is cast on
            if (IsGodotSpace(type) || type.Name is "World3D" or "World2D" && IsGodot(type))
            {
                Because(AnotherName);
                return 1;
            }
            if (IsGodotTransform(type))
            {
                From(statement);
                GodotTransformLocal(of, init, depth);
                return 1;
            }
            if (GodotShapeLocal(local) is string held)
            {
                Line(depth, held);
                return 1;
            }
            if (init is BaseObjectCreationExpressionSyntax creation && model.GetTypeInfo(creation).Type is ITypeSymbol shape && GodotQueryShapeSizes.ContainsKey(shape.Name) && IsGodot(shape))
            {
                From(statement);
                int had = wrote;
                godotQueryShapes[of] = GodotQueryShapeMade(creation, shape, GodotQueryLocal(name), depth, GodotSetLater(of));
                if (wrote == had)
                    Because(InTheCast);
                return 1;
            }
            if (IsGodotQuery(type))
            {
                From(statement);
                godotQueries[of] = GodotQueryMade(init, of, GodotQueryLocal(name), depth, GodotCastsMotion(of));
                return 1;
            }
            return 0;
        }

        // Whether an assignment sets a query, a shape or a transform the code made, which GodotQueryAssigned writes
        bool GodotSetsQuery(AssignmentExpressionSyntax set) =>
            GodotRoot(set.Left) is ISymbol of && (godotQueries.ContainsKey(of) || godotQueryShapes.ContainsKey(of) || godotTransformVars.ContainsKey(of));

        // `query.CollisionMask = 4;`, `ball.Radius += 1f;`, `at.Origin = Position;`, `at = GlobalTransform;` and
        // `n = space.IntersectShape(query).Count;`. False for any other
        bool GodotQueryAssigned(AssignmentExpressionSyntax set, StatementSyntax at, int depth)
        {
            var left = Strip(set.Left);
            string op = " " + set.OperatorToken.Text + " ";
            if (GodotOverlapCounted(set.Right) is InvocationExpressionSyntax counted)
            {
                GodotOverlap(at, counted, null, Expression(left) + op, depth);
                return true;
            }
            if (GodotRoot(left) is ISymbol root && godotTransformVars.TryGetValue(root, out var place))
            {
                From(at);
                if (left is IdentifierNameSyntax)
                {
                    var kept = InOrder(new[] { set.Right }, depth);
                    if (!set.IsKind(SyntaxKind.SimpleAssignmentExpression) | !GodotTransform(set.Right, place.is2d, out string pos, out string rot))
                        Refused(set.Right, GodotTransformAdvice(place.is2d));
                    Line(depth, place.pos + " = " + pos + ";");
                    Line(depth, place.rot + " = " + rot + ";");
                    OrderDone(kept);
                }
                else if (left is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Basis" } } } && !place.is2d && set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    Line(depth, place.rot + " = " + GodotBasisQuaternion(set.Right) + ";");
                else if (GodotQueryPart(left) is string part)
                    Line(depth, part + op + Expression(set.Right) + ";");
                else
                    Refused(left, $"Set the `Origin`{(place.is2d ? "" : " or the `Basis`")} of a transform in simulated code, or make it whole: {GodotTransformAdvice(place.is2d)}");
                return true;
            }
            if (!(left is MemberAccessExpressionSyntax member))
                return false;
            var receiver = Strip(member.Expression);
            var of = model.GetSymbolInfo(receiver).Symbol;
            string name = member.Name.Identifier.ValueText;
            if (of != null && godotQueryShapes.TryGetValue(of, out var shape))
            {
                From(at);
                if (shape.Sizes.TryGetValue(name, out string size))
                    Line(depth, size + op + Expression(set.Right) + ";");
                else
                    GodotShapeSizeRefused(member, shape.Kind, name);
                return true;
            }
            if (!IsGodotQuery(model.GetTypeInfo(receiver).Type))
                return false;
            From(at);
            if (of == null || !godotQueries.TryGetValue(of, out var query))
                Refused(member, GodotQueryAdvice(model.GetTypeInfo(receiver).Type));
            else if (!query.Bad)
                GodotQuerySet(query, name, set, at, depth);
            return true;
        }

        void GodotQuerySet(GodotQuery query, string name, AssignmentExpressionSyntax set, StatementSyntax at, int depth)
        {
            string op = " " + set.OperatorToken.Text + " ", plain = set.OperatorToken.Text.TrimEnd('=');
            switch (name)
            {
                case "From" when query.Ray: Line(depth, query.Name + "_from" + op + Expression(set.Right) + ";"); return;
                case "To" when query.Ray: Line(depth, query.Name + "_to" + op + Expression(set.Right) + ";"); return;
                case "Motion" when !query.Ray:
                    if (query.Moves) Line(depth, query.Name + "_motion" + op + Expression(set.Right) + ";");
                    else
                    {
                        RoomAsked(set.Right, depth);
                        Because("only `CastMotion` moves the query's shape, and nothing calls it");
                    }
                    return;
                case "CollisionMask" when plain == "": Line(depth, query.Name + "_mask = " + GodotQueryMask(set.Right) + ";"); return;
                case "CollisionMask":
                    godotQueriesPick = true;
                    Line(depth, query.Name + "_mask = " + query.Name + "_mask " + plain + " (" + GodotLayerBits(set.Right) + ");");
                    return;
                case "CollideWithAreas" when plain == "": Line(depth, query.Name + "_areas = " + Expression(set.Right) + ";"); return;
                case "CollideWithAreas" when plain is "|" or "&":
                    // (what it's joined with first: C#'s `|=` works it out whatever was there)
                    Line(depth, query.Name + "_areas = (" + Expression(set.Right) + ") " + plain + plain + " " + query.Name + "_areas;");
                    return;
                case "Transform" when !query.Ray && plain == "":
                    var kept = InOrder(new[] { set.Right }, depth);
                    if (!GodotTransform(set.Right, query.Flat, out string pos, out string rot))
                        Refused(set.Right, GodotTransformAdvice(query.Flat));
                    Line(depth, query.Name + "_pos = " + pos + ";");
                    Line(depth, query.Name + "_rot = " + rot + ";");
                    OrderDone(kept);
                    return;
            }
            if (plain != "")
            {
                Refused(set, name == "Transform" && !query.Ray ? GodotTransformAdvice(query.Flat) : $"Set a query's `{name}` with `=`: `{query.Name}.{name} = ...;`");
                return;
            }
            GodotQueryChoice(query, name, set.Left, set.Right, at, depth);
        }

        // A setting that has no local: what the cast is chosen by, or what no cast does
        void GodotQueryChoice(GodotQuery query, string name, SyntaxNode member, ExpressionSyntax value, SyntaxNode at, int depth)
        {
            // In a method that makes the query, written where it is called, it is made with it
            if (godotQueryCalls > 0) at = null;
            if (at != null) Because(name is "CollideWithBodies" or "Margin" or "HitBackFaces" ? "the match's queries are always so" : InTheCast);
            string what = query.Ray ? "ray" : "shape query";
            object constant = model.GetConstantValue(value).Value;
            switch (name)
            {
                case "Shape" when !query.Ray:
                    query.Sets.Add((name, at, GodotQueryShapeText(value, query, depth)));
                    return;
                case "Exclude":
                    if (GodotExcludes(value) is bool self) query.Sets.Add((name, at, self ? "self" : ""));
                    else Refused(value, $"A simulated {what} can only pass this body by: `Exclude = new Godot.Collections.Array<Rid> {{ GetRid() }}`. For other bodies, "
                        + (query.Ray ? "give them a layer the query's `CollisionMask` leaves out." : "give them a layer the query's `CollisionMask` leaves out, or skip them as you go through the result."));
                    return;
                case "HitFromInside" when query.Ray:
                    if (constant is bool inside) query.Sets.Add((name, at, inside ? "true" : ""));
                    else Refused(value, "Set `HitFromInside` to `true` or `false` directly.");
                    return;
                case "CollideWithBodies":
                    if (!(constant is true)) Refused(value, $"A simulated {what} always hits bodies. Remove `CollideWithBodies`.");
                    return;
                case "Margin" when !query.Ray:
                    if (constant == null || Convert.ToDouble(constant, CultureInfo.InvariantCulture) != 0)
                        Refused(value, "A simulated shape query has no margin. Make the shape larger instead, and remove `Margin`.");
                    return;
                case "HitBackFaces" when query.Ray:
                    // (in Godot it's about meshes with Backface Collision and height maps, whose backs no ray meets in the match)
                    if (!(constant is bool)) Refused(value, "Set `HitBackFaces` to `true` or `false` directly.");
                    return;
            }
            Refused(member, query.Ray
                ? $"A ray's `{name}` isn't supported in simulated code. Use `CollisionMask`, `CollideWithAreas`, `HitFromInside` or `Exclude = new Godot.Collections.Array<Rid> {{ GetRid() }}`."
                : $"A shape query's `{name}` isn't supported in simulated code. Use `Shape`, `Transform`, `Motion`, `CollisionMask`, `CollideWithAreas` or `Exclude = new Godot.Collections.Array<Rid> {{ GetRid() }}`.");
        }

        // ---- A query made ----

        // The local's name, or one of its own where the method that makes the query is written in another's code
        string GodotQueryLocal(string name)
        {
            if (godotQueryCalls == 0) return name;
            name = Fresh(name);
            code.Taken.Add(name);
            return name;
        }

        // `PhysicsRayQueryParameters3D.Create(from, to[, mask[, exclude]])`, `new PhysicsShapeQueryParameters3D { ... }`, or a
        // call of a method that makes one: its locals written, and the rest of it kept
        GodotQuery GodotQueryMade(ExpressionSyntax given, ISymbol of, string name, int depth, bool moves)
        {
            var made = Strip(given);
            var type = model.GetTypeInfo(given).Type;
            var query = new GodotQuery { Name = name, Of = of, Moves = moves, Flat = type.Name.EndsWith("2D", StringComparison.Ordinal), Ray = type.Name.StartsWith("PhysicsRay", StringComparison.Ordinal) };
            var set = new List<(string Name, SyntaxNode At, ExpressionSyntax Value)>();
            var call = made as InvocationExpressionSyntax;
            var method = call == null ? null : model.GetSymbolInfo(call).Symbol as IMethodSymbol;
            if (method != null && !IsGodot(method.ContainingType) && GodotQueryCalled(call, method, of, name, depth, moves) is GodotQuery returned)
                return returned;
            if (method != null && method.Name == "Create" && IsGodotQuery(method.ContainingType))
                foreach (var arg in call.ArgumentList.Arguments)
                    set.Add((GodotParameter(method, call.ArgumentList.Arguments, arg)?.Name switch { "from" => "From", "to" => "To", "collisionMask" => "CollisionMask", _ => "Exclude" }, arg, arg.Expression));
            else if (made is BaseObjectCreationExpressionSyntax creation)
                foreach (var item in creation.Initializer?.Expressions.OfType<AssignmentExpressionSyntax>() ?? Enumerable.Empty<AssignmentExpressionSyntax>())
                    set.Add((item.Left.ToString(), item.Left, item.Right));
            else
            {
                Refused(given, GodotQueryAdvice(type));
                query.Bad = true;
                return query;
            }
            var ordered = InOrder(set.Select(s => s.Value), depth);
            ExpressionSyntax value(string member) => set.LastOrDefault(s => s.Name == member).Value;
            string vector = query.Flat ? "float2" : "float3", zero = query.Flat ? "float2(0, 0)" : "float3(0, 0, 0)";
            string read(string member) => value(member) is ExpressionSyntax e ? Expression(e) : zero;
            var known = new HashSet<string>(StringComparer.Ordinal) { "CollisionMask", "CollideWithAreas" };
            known.UnionWith(query.Ray ? new[] { "From", "To" } : new[] { "Transform", "Motion" });
            // The shape's sizes are locals too, made before the query's own
            foreach (var other in set.Where(s => !known.Contains(s.Name)))
                GodotQueryChoice(query, other.Name, other.At, other.Value, null, depth);
            if (query.Ray)
            {
                Line(depth, $"mut {vector} {name}_from = {read("From")};");
                Line(depth, $"mut {vector} {name}_to = {read("To")};");
            }
            else
            {
                string pos = zero, rot = query.Flat ? "0.0" : "quaternion.identity";
                if (value("Transform") is ExpressionSyntax transform && !GodotTransform(transform, query.Flat, out pos, out rot))
                    Refused(transform, GodotTransformAdvice(query.Flat));
                Line(depth, $"mut {vector} {name}_pos = {pos};");
                Line(depth, $"mut {(query.Flat ? "float" : "quaternion")} {name}_rot = {rot};");
            }
            Line(depth, $"mut long {name}_mask = {(value("CollisionMask") is ExpressionSyntax mask ? GodotQueryMask(mask) : "0xFFFFFFFFL")};");
            Line(depth, $"mut bool {name}_areas = {(value("CollideWithAreas") is ExpressionSyntax areas ? Expression(areas) : "false")};");
            if (query.Moves)
                Line(depth, $"mut {vector} {name}_motion = {read("Motion")};");
            else if (!query.Ray && value("Motion") is ExpressionSyntax motion)
            {
                if (chainKept.TryGetValue(motion, out string unread))
                    Line(depth, "_ = " + unread + ";");
                else
                    RoomAsked(motion, depth);
            }
            OrderDone(ordered);
            return query;
        }

        // `var ray = Aim(Position, target);`, `Aim` a method of the game's that makes a query and does nothing else: its
        // lines, written here, with its parameters what they are handed. Null for a method that does more, or that can't
        // be written here
        GodotQuery GodotQueryCalled(InvocationExpressionSyntax call, IMethodSymbol method, ISymbol of, string name, int depth, bool moves)
        {
            Came(call); // (what it gives is written in its place: Lowerer.Lost.Effects.cs)
            var decl = method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            var body = (decl as MethodDeclarationSyntax)?.Body ?? (decl as LocalFunctionStatementSyntax)?.Body;
            var returned = (decl as MethodDeclarationSyntax)?.ExpressionBody?.Expression ?? (decl as LocalFunctionStatementSyntax)?.ExpressionBody?.Expression
                ?? (body?.Statements.LastOrDefault() as ReturnStatementSyntax)?.Expression;
            var args = call.ArgumentList.Arguments;
            if (returned == null || godotQueryCalls > 8 || method.IsVirtual || method.IsOverride || method.IsGenericMethod
                || !method.IsStatic && method.MethodKind != MethodKind.LocalFunction && !SelfEntity(ReceiverOf(call), code)
                || args.Any(a => !a.RefKindKeyword.IsKind(SyntaxKind.None))
                || method.Parameters.Any(p => p.IsParams || !(p.Type.IsValueType && (p.Type.SpecialType != SpecialType.None || IsGodot(p.Type) && GodotValueTypes.ContainsKey(p.Type.Name)))))
                return null;
            var changed = decl.Under<AssignmentExpressionSyntax>().Select(a => a.Left).ToList();
            var saved = model;
            var before = method.Parameters.Where(handed.ContainsKey).ToDictionary(p => (ISymbol)p, p => handed[p], SymbolEqualityComparer.Default);
            var given = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
            foreach (var p in method.Parameters)
            {
                var arg = args.FirstOrDefault(a => Same(GodotParameter(method, args, a), p))?.Expression;
                if (arg == null)
                {
                    if (!((p.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() as ParameterSyntax)?.Default?.Value is ExpressionSyntax omitted)) return null;
                    model = ModelOf(omitted);
                    given[p] = Operand(omitted);
                    model = saved;
                }
                else if (GodotConstant(arg))
                    given[p] = Operand(arg);
                else
                {
                    // Worked out once, as an argument is
                    string local = Fresh(p.Name);
                    code.Taken.Add(local);
                    Line(depth, $"{TypeName(p.Type.SpecialType == SpecialType.System_UInt32 ? saved.Compilation.GetSpecialType(SpecialType.System_Int64) : p.Type, arg)} {local} = {Expression(arg)};");
                    given[p] = local;
                }
            }
            godotQueryCalls++;
            try
            {
                foreach (var pair in given) handed[pair.Key] = pair.Value;
                model = ModelOf(decl);
                if (changed.Any(left => GodotRoot(left) is IParameterSymbol)) return null;
                var statements = body?.Statements.ToList() ?? new List<StatementSyntax>();
                for (int i = 0; i < statements.Count - 1; i++)
                    if (!GodotQueryLine(statements[i]) || GodotPhysicsQueryStatement(statements, i, depth) == 0)
                    {
                        Refused(call, $"`{method.Name}` does more than make a query, so simulated code can't take one from it. Leave only the lines of the query there, or make the query here.");
                        return new GodotQuery { Name = name, Of = of, Bad = true };
                    }
                var made = model.GetSymbolInfo(Strip(returned)).Symbol is ILocalSymbol its && godotQueries.TryGetValue(its, out var there) ? there : GodotQueryMade(returned, null, GodotQueryLocal(name), depth, moves);
                made.Of = of;
                return made;
            }
            finally
            {
                model = saved;
                godotQueryCalls--;
                foreach (var p in given.Keys) handed.Remove(p);
                foreach (var pair in before) handed[pair.Key] = pair.Value;
            }
        }

        // Whether a statement of a method that makes a query makes or sets one, or a shape or a transform for it
        bool GodotQueryLine(StatementSyntax statement)
        {
            if (statement is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax set })
                return GodotSetsQuery(set);
            return statement is LocalDeclarationStatementSyntax decl && model.GetTypeInfo(decl.Declaration.Type).Type is ITypeSymbol type
                && (IsGodotQuery(type) || IsGodotTransform(type) || GodotQueryShapeSizes.ContainsKey(type.Name) && IsGodot(type));
        }

        // Whether a query is cast by `CastMotion` in the code: only then is its `Motion` a local
        bool GodotCastsMotion(ISymbol query) =>
            query != null && code?.Code != null && code.Code.Under<InvocationExpressionSyntax>().Any(c =>
                c.ArgumentList.Arguments.Count == 1 && c.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "CastMotion" } } }
                && c.SyntaxTree == model.SyntaxTree && model.GetSymbolInfo(c).Symbol is IMethodSymbol m && IsGodotCast(m)
                && Same(model.GetSymbolInfo(Strip(c.ArgumentList.Arguments[0].Expression)).Symbol, query));

        // `Exclude = new Godot.Collections.Array<Rid> { GetRid() }` (or `[GetRid()]`, read as that): this body's own alone
        // is true, none false, anything else null
        bool? GodotExcludes(ExpressionSyntax value)
        {
            var given = Strip(value);
            List<ExpressionSyntax> items;
            if (given is BaseObjectCreationExpressionSyntax made && (made.ArgumentList == null || made.ArgumentList.Arguments.Count == 0))
                items = made.Initializer?.Expressions.ToList() ?? new List<ExpressionSyntax>();
            else
                return IsNull(given) ? false : (bool?)null;
            if (items.Count == 0)
                return false;
            return items.All(item => item != null && Strip(item) is InvocationExpressionSyntax rid && rid.ArgumentList.Arguments.Count == 0
                && model.GetSymbolInfo(rid).Symbol is IMethodSymbol { Name: "GetRid" } && SelfEntity(ReceiverOf(rid), code)) ? true : (bool?)null;
        }

        // What one of the settings a cast is chosen by is where the query is cast: the last the code has set on the way
        // there. One that may or may not have been is refused. Null where it is never set
        string GodotQuerySetting(GodotQuery query, string name, SyntaxNode cast)
        {
            string value = null;
            SyntaxNode set = null, unsure = null;
            bool within(SyntaxNode at) => at.Parent is BlockSyntax or SwitchSectionSyntax && at.Parent.Contains(cast);
            // The loops that hold the cast and not the query's making, which come back to it
            var loops = query.Of == null ? new List<SyntaxNode>() : cast.Ancestors()
                .TakeWhile(a => !a.Contains(query.Of.DeclaringSyntaxReferences[0].GetSyntax()))
                .Where(a => a is ForStatementSyntax or WhileStatementSyntax or DoStatementSyntax or CommonForEachStatementSyntax).ToList();
            foreach (var one in query.Sets.Where(s => s.Member == name))
                if (one.At == null || within(one.At))
                {
                    value = one.Value;
                    set = one.At;
                    unsure = null;
                }
                else if (loops.Any(l => l.Contains(one.At)) || !GodotApart(one.At, cast))
                    unsure = one.At;
            // Set further on in a loop, it is so the next time round
            unsure ??= loops.Where(l => set == null || !l.Contains(set)).SelectMany(l => l.Under<AssignmentExpressionSyntax>()).FirstOrDefault(a =>
                a.SpanStart > cast.SpanStart && Strip(a.Left) is MemberAccessExpressionSyntax m && m.Name.Identifier.ValueText == name && Same(model.GetSymbolInfo(Strip(m.Expression)).Symbol, query.Of));
            if (unsure != null)
                Refused(unsure, $"The build chooses the cast by the query's `{name}`, so it has to be the same each time `{cast.Parent?.Ancestors().OfType<InvocationExpressionSyntax>().FirstOrDefault()?.Expression ?? cast}` runs. Set it where the query is made, or make a query for each.");
            return value;
        }

        // Whether two statements are in branches of an `if` or a `switch` that never both run
        static bool GodotApart(SyntaxNode a, SyntaxNode b) =>
            a.Ancestors().OfType<IfStatementSyntax>().Any(i => i.Else != null && (i.Statement.Contains(a) && i.Else.Contains(b) || i.Else.Contains(a) && i.Statement.Contains(b)))
            || a.Ancestors().OfType<SwitchStatementSyntax>().Any(s => s.Sections.Any(c => c.Contains(a)) && s.Sections.Any(c => c.Contains(b)) && !s.Sections.Any(c => c.Contains(a) && c.Contains(b)));

        // ---- Shapes ----

        GodotQueryShape GodotQueryShapeMade(BaseObjectCreationExpressionSyntax creation, ITypeSymbol type, string name, int depth, bool setLater)
        {
            var shape = new GodotQueryShape { Name = name, Kind = type.Name };
            var sizes = GodotQueryShapeSizes[type.Name];
            foreach (var item in creation.Initializer?.Expressions.OfType<AssignmentExpressionSyntax>() ?? Enumerable.Empty<AssignmentExpressionSyntax>())
                if (sizes.Contains(item.Left.ToString())) shape.Sizes[item.Left.ToString()] = GodotShapeSizeKept(shape, item.Left.ToString(), Expression(item.Right), !setLater && GodotConstant(item.Right), depth);
                else GodotShapeSizeRefused(item.Left, type.Name, item.Left.ToString());
            // Each size a later line sets is a local from the start
            foreach (string size in sizes.Where(s => setLater && !shape.Sizes.ContainsKey(s)))
                shape.Sizes[size] = GodotShapeSizeKept(shape, size, GodotShapeSizeOf(type.Name, size), false, depth);
            return shape;
        }

        string GodotShapeSizeKept(GodotQueryShape shape, string size, string value, bool constant, int depth)
        {
            if (constant) return value;
            string local = Fresh(shape.Name + "_" + size.ToLowerInvariant());
            code.Taken.Add(local);
            Line(depth, $"mut {(size == "Size" ? (shape.Kind.EndsWith("2D", StringComparison.Ordinal) ? "float2" : "float3") : "float")} {local} = {value};");
            return local;
        }

        void GodotShapeSizeRefused(SyntaxNode at, string kind, string name) =>
            Refused(at, $"A simulated {kind} only has {string.Join(" and ", GodotQueryShapeSizes[kind].Select(s => $"`{s}`"))}. `{name}` isn't supported.");

        // A shape's size where the code sets none: Godot's
        static string GodotShapeSizeOf(string kind, string size) => (kind, size) switch
        {
            ("SphereShape3D", _) or ("CapsuleShape3D", "Radius") => "0.5",
            ("BoxShape3D", _) => "float3(1, 1, 1)",
            ("CapsuleShape3D", _) => "2.0",
            ("RectangleShape2D", _) => "float2(20, 20)",
            ("CapsuleShape2D", "Height") => "30.0",
            _ => "10.0",
        };

        static string FormatGodotShape(GodotQueryShape shape)
        {
            string size(string name) => shape.Sizes.TryGetValue(name, out var its) ? its : GodotShapeSizeOf(shape.Kind, name);
            switch (shape.Kind)
            {
                case "SphereShape3D": return $"Box3D.Sphere {{ radius = {size("Radius")} }}";
                case "BoxShape3D": return $"Box3D.Box {{ size = {size("Size")} }}";
                case "CapsuleShape3D": return $"Box3D.Capsule {{ radius = {size("Radius")}, height = {size("Height")} }}";
                case "CircleShape2D": return $"Box2D.Circle {{ radius = {size("Radius")} }}";
                case "RectangleShape2D": return $"Box2D.Box {{ size = {size("Size")} }}";
                default: return $"Box2D.Capsule {{ radius = {size("Radius")}, height = {size("Height")} }}";
            }
        }

        // The shape a query is given: one made in the method, there or in a local
        string GodotQueryShapeText(ExpressionSyntax value, GodotQuery query, int depth)
        {
            var given = Strip(value);
            if (model.GetSymbolInfo(given).Symbol is ILocalSymbol local && godotQueryShapes.TryGetValue(local, out var shape))
                return FormatGodotShape(shape);
            if (given is BaseObjectCreationExpressionSyntax creation && model.GetTypeInfo(creation).Type is ITypeSymbol type && GodotQueryShapeSizes.ContainsKey(type.Name) && IsGodot(type))
                return FormatGodotShape(GodotQueryShapeMade(creation, type, query.Name, depth, setLater: false));
            Refused(value, query.Flat
                ? "A simulated query's shape is a RectangleShape2D, CircleShape2D or CapsuleShape2D made in this method: `Shape = new CircleShape2D { Radius = 10f }`."
                : "A simulated query's shape is a BoxShape3D, SphereShape3D or CapsuleShape3D made in this method: `Shape = new SphereShape3D { Radius = 0.5f }`.");
            return "";
        }

        // ---- Transforms ----

        static string GodotTransformAdvice(bool flat) => flat
            ? "Write the transform as a node's `GlobalTransform`, that `.Translated(offset)`, or `new Transform2D(angle, position)`."
            : "Write the transform as a node's `GlobalTransform`, that `.Translated(offset)`, or `new Transform3D(new Basis(rotation), position)`.";

        // `at * point`, or anything else of a whole transform the code made
        static string GodotWholeTransform(ITypeSymbol type) =>
            $"Simulated code can't use a whole `{type.Name}` here. To move a point by it, write its parts: "
            + (type.Name == "Transform2D" ? "`position + point.Rotated(rotation)`." : "`position + rotation * point`, where `rotation` is a `Quaternion`.");

        // `var at = GlobalTransform;`: its place and its turn, each a local, or what it is where it is constant and never set
        void GodotTransformLocal(ILocalSymbol of, ExpressionSyntax init, int depth)
        {
            bool flat = of.Type.Name == "Transform2D";
            var kept = InOrder(new[] { init }, depth);
            if (!GodotTransform(init, flat, out string pos, out string rot))
                Refused(init, GodotTransformAdvice(flat));
            OrderDone(kept);
            if (GodotSetLater(of) || !GodotConstant(init))
            {
                string origin = Fresh(of.Name + "_origin"), turn = Fresh(of.Name + "_turn");
                code.Taken.Add(origin);
                code.Taken.Add(turn);
                Line(depth, $"mut {(flat ? "float2" : "float3")} {origin} = {pos};");
                Line(depth, $"mut {(flat ? "float" : "quaternion")} {turn} = {rot};");
                (pos, rot) = (origin, turn);
            }
            godotTransformVars[of] = (pos, rot, flat);
        }

        // The place and the turn of a transform the code names or makes. False for one they can't be read out of, which the
        // caller refuses
        bool GodotTransform(ExpressionSyntax expr, bool is2d, out string pos, out string rot)
        {
            pos = is2d ? "float2(0, 0)" : "float3(0, 0, 0)";
            rot = is2d ? "0.0" : "quaternion.identity";
            var s = Strip(expr);
            var symbol = model.GetSymbolInfo(s).Symbol;
            if (symbol != null && godotTransformVars.TryGetValue(symbol, out var held))
            {
                (pos, rot) = (held.pos, held.rot);
                return true;
            }
            if (GodotTranslated(s) is InvocationExpressionSyntax moved)
            {
                if (!GodotTransform(ReceiverOf(moved), is2d, out pos, out rot)) return false;
                pos = "(" + pos + " + " + Expression(moved.ArgumentList.Arguments[0].Expression) + ")";
                return true;
            }
            if (symbol is IPropertySymbol property && IsGodot(property.ContainingType))
            {
                if (property.IsStatic) return property.Name == "Identity" && IsGodotTransform(property.ContainingType);
                return property.Name is "GlobalTransform" or "Transform" && GodotTransformOf(s, property.Name == "GlobalTransform", is2d, out pos, out rot);
            }
            if (s is DefaultExpressionSyntax || !(s is BaseObjectCreationExpressionSyntax made) || made.ArgumentList?.Arguments.Count is not (null or 0 or 2)
                || !(model.GetSymbolInfo(made).Symbol is IMethodSymbol constructor))
                return false;
            foreach (var arg in made.ArgumentList?.Arguments ?? default)
                switch (GodotParameter(constructor, made.ArgumentList.Arguments, arg)?.Name)
                {
                    case "basis": rot = GodotBasisQuaternion(arg.Expression); break;
                    case "rotation": rot = Expression(arg.Expression); break;
                    default: pos = Expression(arg.Expression); break;
                }
            foreach (var item in made.Initializer?.Expressions.OfType<AssignmentExpressionSyntax>() ?? Enumerable.Empty<AssignmentExpressionSyntax>())
                switch (item.Left.ToString())
                {
                    case "Origin": pos = Expression(item.Right); break;
                    case "Basis" when !is2d: rot = GodotBasisQuaternion(item.Right); break;
                    default: return false;
                }
            return true;
        }

        // `GlobalTransform` or `Transform` of a node: where it is and how it is turned, in the world or under its parent
        bool GodotTransformOf(ExpressionSyntax transform, bool global, bool is2d, out string pos, out string rot)
        {
            pos = rot = null;
            var of = ReceiverOf(transform);
            if (SelfEntity(of, code))
            {
                pos = GodotOwnProperty(transform, global ? "GlobalPosition" : "Position");
                rot = is2d ? GodotOwnProperty(transform, global ? "GlobalRotation" : "Rotation") : global ? GodotWorldRotationExpr(of, transform) : GodotOwnProperty(transform, "Quaternion");
                return pos != null && rot != null;
            }
            var type = model.GetTypeInfo(of).Type;
            if (!IsIdentity(type) && !IsGodotEntityNode(type) || IsGodotWheel(type) || IsGodotShape(type))
                return false;
            string entity = EntityText(of), world = TheWorld(transform);
            if (HasBody3D(type) || HasBody2D(type))
            {
                string body = world + ".Get<" + (is2d ? "Box2D" : "Box3D") + ".Body>(" + entity + ")";
                (pos, rot) = (body + ".position", body + (is2d ? ".angle" : ".rotation"));
                return true;
            }
            pos = global ? world + ".LocalToWorld(" + entity + ").c3" + (is2d ? ".xy" : ".xyz") : GodotItsPlace(of, transform, entity, "localPosition") + (is2d ? ".xy" : "");
            rot = global ? GodotWorldRotationExpr(of, transform) : GodotRotationExpr(of, transform);
            if (is2d) rot = "Godot.Angle(" + rot + ")";
            return true;
        }

        // What code reads of a transform, a shape or a query it made (`at.Origin`, `at.Origin.Y`, `ball.Radius`,
        // `query.From`), and `GlobalTransform.Origin` of a node. Null for any other
        string GodotQueryPart(ExpressionSyntax e)
        {
            if (!IsGodotHost || code == null || !(Strip(e) is MemberAccessExpressionSyntax m)) return null;
            string name = m.Name.Identifier.ValueText;
            var on = Strip(m.Expression);
            var type = model.GetTypeInfo(on).Type;
            if (name == "Origin" && IsGodotTransform(type))
                return GodotTransform(on, type.Name == "Transform2D", out string pos, out _) ? pos : null;
            if (name is "X" or "Y" or "Z" && on is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Origin" } } } && GodotQueryPart(on) is string origin)
                return origin + "." + name.ToLowerInvariant();
            if (!(model.GetSymbolInfo(on).Symbol is ILocalSymbol of)) return null;
            if (godotQueryShapes.TryGetValue(of, out var shape) && GodotQueryShapeSizes[shape.Kind].Contains(name))
                return shape.Sizes.TryGetValue(name, out string size) ? size : GodotShapeSizeOf(shape.Kind, name);
            if (godotQueries.TryGetValue(of, out var query) && !query.Bad)
                switch (name)
                {
                    case "From" when query.Ray: return query.Name + "_from";
                    case "To" when query.Ray: return query.Name + "_to";
                    case "Motion" when query.Moves: return query.Name + "_motion";
                    case "CollideWithAreas": return query.Name + "_areas";
                }
            return null;
        }

        // The local, field or parameter an expression reads or sets a part of: `at` of `at.Origin.Y`
        ISymbol GodotRoot(ExpressionSyntax e)
        {
            e = Strip(e);
            while (e is MemberAccessExpressionSyntax m) e = Strip(m.Expression);
            return e is IdentifierNameSyntax name ? model.GetSymbolInfo(name).Symbol : null;
        }

        // Whether the code sets a local, or a part of it, after it is made
        bool GodotSetLater(ISymbol local) =>
            local.DeclaringSyntaxReferences[0].GetSyntax().Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault()?.Under<AssignmentExpressionSyntax>()
                .Any(a => Same(GodotRoot(a.Left), local)) == true;

        // Whether an expression is the same whenever it is worked out: numbers, and Godot's values made of them
        bool GodotConstant(ExpressionSyntax e)
        {
            e = Strip(e);
            if (model.GetConstantValue(e).HasValue) return true;
            switch (e)
            {
                case BaseObjectCreationExpressionSyntax made when made.Initializer == null && model.GetTypeInfo(made).Type is ITypeSymbol type && IsGodot(type):
                    return made.ArgumentList == null || made.ArgumentList.Arguments.All(a => GodotConstant(a.Expression));
                case MemberAccessExpressionSyntax m when model.GetSymbolInfo(m).Symbol is IPropertySymbol { IsStatic: true, IsReadOnly: true } p:
                    return IsGodot(p.ContainingType) && (GodotValueTypes.ContainsKey(p.ContainingType.Name) || IsGodotTransform(p.ContainingType) || p.ContainingType.Name == "Basis");
                case BinaryExpressionSyntax b: return GodotConstant(b.Left) && GodotConstant(b.Right);
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.UnaryMinusExpression): return GodotConstant(u.Operand);
            }
            return false;
        }

        // ---- Casts ----

        // What a cast is made on: whether that is the world as its owner saw it (`Simulated.Rewind3D()`) or as it is. Null,
        // and said, for a space the code didn't take here
        bool? GodotCastRewinds(ExpressionSyntax space)
        {
            if (GodotSpaceRewinds(space, 0) is bool rewinds) return rewinds;
            bool flat = model.GetTypeInfo(space).Type?.Name.EndsWith("2D", StringComparison.Ordinal) == true;
            Refused(space, $"Take the space in this method, once: `var space = GetWorld{(flat ? 2 : 3)}D().DirectSpaceState;` or `var space = Simulated.Rewind{(flat ? 2 : 3)}D();`.");
            return null;
        }

        bool? GodotSpaceRewinds(ExpressionSyntax expr, int deep)
        {
            var s = Strip(expr);
            var symbol = model.GetSymbolInfo(s).Symbol;
            if (symbol == null || deep > 8) return null;
            if (symbol is IMethodSymbol m && IsPurr(m.ContainingType, "Simulated") && m.Name is "Rewind3D" or "Rewind2D") return true;
            if (symbol is IPropertySymbol { Name: "DirectSpaceState" } && IsGodot(symbol.ContainingType)) return false;
            var decl = symbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (symbol is ILocalSymbol)
                return decl is VariableDeclaratorSyntax { Initializer: { } first } && !GodotSetLater(symbol) ? GodotSpaceRewinds(first.Value, deep + 1) : null;
            // A property or a method of the game's that gives one: `PhysicsDirectSpaceState3D Space => GetWorld3D().DirectSpaceState;`
            var gives = (decl as PropertyDeclarationSyntax)?.ExpressionBody?.Expression ?? (decl as MethodDeclarationSyntax)?.ExpressionBody?.Expression;
            if (gives == null || symbol.IsVirtual || symbol.IsOverride) return null;
            var saved = model;
            model = ModelOf(gives);
            var rewinds = GodotSpaceRewinds(gives, deep + 1);
            model = saved;
            return rewinds;
        }

        // The query a cast is of: one the code made, or makes there
        GodotQuery GodotQueryCast(InvocationExpressionSyntax call, string named, int depth, bool moves)
        {
            var given = call.ArgumentList.Arguments[0].Expression;
            if (model.GetSymbolInfo(Strip(given)).Symbol is ILocalSymbol local && godotQueries.TryGetValue(local, out var there))
                return there.Bad ? null : there;
            string name = Fresh(named + "Query");
            code.Taken.Add(name);
            var made = GodotQueryMade(given, null, name, depth, moves);
            return made.Bad ? null : made;
        }

        // `var hit = space.IntersectRay(query);`: `hit_found`, and `hit` itself where the code reads what it met
        void GodotRayCast(StatementSyntax at, InvocationExpressionSyntax call, ILocalSymbol to, int depth)
        {
            string hit = to.Name;
            From(at);
            var rewinds = GodotCastRewinds(ReceiverOf(call));
            var query = GodotQueryCast(call, hit, depth, false);
            if (query == null || rewinds == null) return;
            string box = query.Flat ? "Box2D" : "Box3D", physics = query.Flat ? code.Physics2DName : code.PhysicsName;
            bool read = code.Code != null && code.Code.Under<ElementAccessExpressionSyntax>().Any(el => Same(model.GetSymbolInfo(Strip(el.Expression)).Symbol, to));
            string ignore = GodotQuerySetting(query, "Exclude", call) == "self" ? BodyHere : "default";
            string filter = $"{box}.QueryFilter {{ category = -1, mask = {query.Name}_mask }}";
            // HitFromInside: a point's cast, which meets what it starts in, there, with no normal (Godot's is zero too).
            // Box2D's own ray meets it so: without HitFromInside, Godot.RayPast passes it by
            bool inside = GodotQuerySetting(query, "HitFromInside", call) == "true";
            string cast(string world, string met) => inside && !query.Flat
                ? $"{world}.Cast(Box3D.Sphere {{ radius = 0.0 }}, {query.Name}_from, quaternion.identity, {query.Name}_to, {met}, {ignore}, {query.Name}_areas, true, {filter});"
                : $"{(query.Flat && !inside ? $"Godot.RayPast({world}, " : world + ".Raycast(")}{query.Name}_from, {query.Name}_to, {met}, {ignore}, {query.Name}_areas, {filter});";
            From(at);
            if (rewinds == true)
            {
                Line(depth, $"mut bool {hit}_found = false;");
                if (read) Line(depth, $"mut {box}.RayHit {hit} = default;");
                string then = GodotRewound(physics, depth);
                Line(depth + 1, $"{hit}_found = {cast(then, read ? "out " + hit : "out _")}");
            }
            else
                Line(depth, $"bool {hit}_found = {cast(physics, read ? "out var " + hit : "out _")}");
        }

        // The `if` that rewinds the world to its owner's view time, and what the bodies as they were then are called in it.
        // Where that is too long ago there are none, and a cast meets nothing
        string GodotRewound(string physics, int depth)
        {
            string then = Fresh("purrRw");
            code.Taken.Add(then);
            Line(depth, $"if ({physics}.Rewind({code.ViewTimeName}, out var {then}))");
            return then;
        }

        // The shape a query is cast with where the call is, or null, and said, where it has none
        string GodotQueryShapeAt(GodotQuery query, InvocationExpressionSyntax call)
        {
            string shape = GodotQuerySetting(query, "Shape", call);
            if (shape == null)
                Refused(call, $"Set the shape of {(query.Of == null ? "the query" : $"`{query.Of.Name}`")} in this method first, e.g. `{(query.Of == null ? "" : query.Of.Name + ".")}Shape = new {(query.Flat ? "CircleShape2D" : "SphereShape3D")} {{ Radius = {(query.Flat ? "10f" : "0.5f")} }}{(query.Of == null ? "" : ";")}` ({(query.Flat ? "a rectangle, circle or capsule" : "a box, sphere or capsule")}).");
            return string.IsNullOrEmpty(shape) ? null : shape;
        }

        // `var f = space.CastMotion(query);`: how far along its Motion the query's shape moves before it meets something, 1
        // for all the way; Godot's [safe, unsafe] are one fraction (as GDScript's cast_motion)
        void GodotMotionCast(StatementSyntax at, InvocationExpressionSyntax call, ILocalSymbol to, int depth)
        {
            string name = to.Name;
            From(at);
            godotCastMotions.Add(to);
            var rewinds = GodotCastRewinds(ReceiverOf(call));
            var query = GodotQueryCast(call, name, depth, true);
            if (query == null || rewinds == null || !(GodotQueryShapeAt(query, call) is string shape)) return;
            string box = query.Flat ? "Box2D" : "Box3D", physics = query.Flat ? code.Physics2DName : code.PhysicsName;
            foreach (string own in new[] { "_hit", "_cast", "_fraction" }) code.Taken.Add(name + own);
            string ignore = GodotQuerySetting(query, "Exclude", call) == "self" ? BodyHere : "default";
            string rest = $"{ignore}, {query.Name}_areas{(query.Flat ? "" : ", true")}, {box}.QueryFilter {{ category = -1, mask = {query.Name}_mask }}";
            string way = $"{shape}, {query.Name}_pos, {query.Name}_rot, {query.Name}_pos + {query.Name}_motion";
            From(at);
            if (rewinds == true)
            {
                Line(depth, $"mut bool {name}_hit = false;");
                Line(depth, $"mut {box}.RayHit {name}_cast = default;");
                string then = GodotRewound(physics, depth);
                Line(depth + 1, $"{name}_hit = {then}.Cast({way}, out {name}_cast, {rest});");
            }
            else
                Line(depth, $"bool {name}_hit = {physics}.Cast({way}, out var {name}_cast, {rest});");
            Line(depth, $"float {name}_fraction = {name}_hit ? {name}_cast.fraction : 1.0;");
        }

        // `space.IntersectShape(query)` of `space.IntersectShape(query).Count`, null for any other
        InvocationExpressionSyntax GodotOverlapCounted(ExpressionSyntax e) =>
            Strip(e) is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Count" } } } count && Strip(count.Expression) is InvocationExpressionSyntax call
            && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "IntersectShape" } m && IsGodotCast(m) ? call : null;

        // `var hits = space.IntersectShape(query);`: every body the shape overlaps or touches (`maxResults` isn't applied), or
        // with `counts`, how many, after what is written before it (`int n = `)
        void GodotOverlap(StatementSyntax at, InvocationExpressionSyntax call, ILocalSymbol to, string counts, int depth)
        {
            From(at);
            string hits = to?.Name ?? Fresh("purrOverlap");
            code.Taken.Add(hits);
            if (to != null) godotOverlapLists.Add(to);
            var rewinds = GodotCastRewinds(ReceiverOf(call));
            var query = GodotQueryCast(call, hits, depth, false);
            foreach (var most in call.ArgumentList.Arguments.Skip(1)) // (`maxResults`)
                RoomAsked(most.Expression, depth);
            if (query == null || rewinds == null || !(GodotQueryShapeAt(query, call) is string shape)) return;
            string box = query.Flat ? "Box2D" : "Box3D", physics = query.Flat ? code.Physics2DName : code.PhysicsName;
            // `Exclude = [GetRid()]`: this body is passed by, as GDScript's `exclude = [self]`
            bool self = GodotQuerySetting(query, "Exclude", call) == "self";
            string asks = $".Overlap({shape}, {query.Name}_pos, {query.Name}_rot, out ", rest = $"{hits}, {query.Name}_areas, {box}.QueryFilter {{ category = -1, mask = {query.Name}_mask }});";
            From(at);
            if (rewinds == true)
            {
                Line(depth, $"mut List<Entity> {hits} = [];");
                string then = GodotRewound(physics, depth);
                Line(depth + 1, then + asks + rest);
            }
            else
                Line(depth, physics + asks + (self ? "mut " : "") + "var " + rest);
            if (self)
                Line(depth, $"{hits}.Remove({OwnEntity(call)});");
            if (counts != null)
                Line(depth, $"{counts}{hits}.count;");
        }

        // `f[0]`, `f[1]` of a CastMotion's result: the fraction of the motion it makes before it meets something. Null
        // for any other element read.
        string GodotCastFraction(ElementAccessExpressionSyntax el)
        {
            if (!IsGodotHost || !(model.GetSymbolInfo(Strip(el.Expression)).Symbol is ISymbol cast) || !godotCastMotions.Contains(cast))
                return null;
            if (el.ArgumentList.Arguments.Count == 1 && model.GetConstantValue(el.ArgumentList.Arguments[0].Expression).Value is int i && (i == 0 || i == 1))
                return cast.Name + "_fraction";
            return Refused(el, $"A cast's result has two fractions: read `{cast.Name}[0]` (how far it moves safely) or `{cast.Name}[1]`.");
        }
    }
}
