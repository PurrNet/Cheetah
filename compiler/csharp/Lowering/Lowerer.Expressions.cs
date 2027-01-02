// Expressions: what C# and Purr write alike lowers as it is; names, calls, values made, casts, text, switch
// expressions, patterns, lambdas and awaits are rewritten where Purr spells them its own way.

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
    public sealed partial class Lowerer
    {
        string Condition(ExpressionSyntax e) => Expression(e);

        string Expression(ExpressionSyntax e) => IsEffect(e) ? Effect(e, () => InTurn(e, () => AsOperand(e, AsText(e, Converted(e))))) // (Lowerer.Lost.Effects.cs, Lowerer.Lost.Order.cs)
            : InTurn(e, () => AsOperand(e, AsText(e, Converted(e)))); // (Lowerer.Expressions.Binds.cs, Lowerer.Text.Own.cs)

        // `sb[i]`: a letter of the text a StringBuilder holds (Lowerer.Text.cs)
        string Letters(ElementAccessExpressionSyntax el) => IsBuilder(model.GetTypeInfo(el.Expression).Type) ? BuilderText : "";

        // `^n` of `items[^n]` as the number it is: `items.count - n`
        string FromEnd(ElementAccessExpressionSyntax el)
        {
            var type = model.GetTypeInfo(el.Expression).Type;
            return CountedBack(Listed(el.Expression) + (IsText(type) ? ".length" : IsBuilder(type) ? BuilderText + ".length" : ".count"), ((PrefixUnaryExpressionSyntax)Strip(el.ArgumentList.Arguments[0].Expression)).Operand);
        }

        // `length - n`. C# works out n first, which may be a call that adds to the list: `-(n) + length`
        string CountedBack(string length, ExpressionSyntax n)
        {
            string by = Strip(n) is LiteralExpressionSyntax || Strip(n) is IdentifierNameSyntax ? Expression(Strip(n)) : "(" + Expression(Strip(n)) + ")";
            return Calm(n) ? length + " - " + by : "-" + by + " + " + length;
        }

        // An expression as its place's type
        string Converted(ExpressionSyntax e)
        {
            if (SaidOf(e) is string made)
                return made;
            // What may be missing, read where its test has said it is there (Lowerer.Maybe.cs)
            if (valued.Count > 0 && valued.TryGetValue(e, out string there))
                return there;
            var info = model.GetTypeInfo(e);
            // One of Unity's own bodies or joints, which the match has none of (Unity.Physics.Own)
            if (UnitysOwnRefused(e, info.Type) is string unitys)
                return unitys;
            // C#'s 0 where an enum goes: the enum's value with no member (Lowerer.Flags.cs)
            if (ZeroOfEnum(e, info) is string zero)
                return zero;
            if (OwnFormRefused(e, info) is string own) // (Lowerer.Expressions.Own.cs)
                return own;
            if (KnownOfUnsigned(e, info) is string known) // (Lowerer.Numbers.cs)
                return known;
            string text = Unconverted(e);
            // C# widens long to float implicitly. Purr requires the conversion at the operand.
            if (info.Type?.SpecialType == SpecialType.System_Int64 && ConvertedTo(info)?.SpecialType == SpecialType.System_Single)
                return "float(" + text + ")";
            // A target-typed choice between byte and char, `?:` or a switch, has no common type in Purr.
            // Promote the small operands where Roslyn chose a wider numeric result.
            var choice = e.Parent is ConditionalExpressionSyntax either && either.Condition != e ? either
                : e.Parent is SwitchExpressionArmSyntax arm && arm.Expression == e ? arm.Parent as ExpressionSyntax : null;
            if (choice != null
                && info.Type?.SpecialType is SpecialType.System_Byte or SpecialType.System_Char
                && info.ConvertedType?.SpecialType is SpecialType.System_Int32 or SpecialType.System_Int64 or SpecialType.System_Single or SpecialType.System_Double
                && model.GetTypeInfo(choice).Type == null)
                return "int(" + text + ")";
            // Unity's RaycastHit2D where a bool goes (`if (hit)`): whether it met a collider (Unity.Physics2D.Queries)
            if (info.Type != null && info.ConvertedType?.SpecialType == SpecialType.System_Boolean && IsRaycastHit2D(info.Type))
                return UnityMet2D() + "(" + text + ")";
            // ...and a joint (`if (hinge)`): whether it is there (Unity.Physics.Joints.Code)
            if (info.Type != null && info.ConvertedType?.SpecialType == SpecialType.System_Boolean && IsUnityJoint(info.Type))
                return JointThere(text, e);
            if (info.Type != null && info.ConvertedType?.SpecialType == SpecialType.System_Boolean && IsJoint2D(info.Type))
                return Joint2DThere(text, e);
            // ...and a collider (`if (ground)`, `!hit.collider`): what `ground != null` asks (Unity.Physics.Queries,
            // PhysicsCompare). A Physics2D call is tested where it is written (Unity.Physics2D.Queries)
            if (ColliderTested(e, info))
                return "(" + (code == null ? text + " != default" : ObjectThere(e, text, true)) + ")";
            // One of Unity's vectors taken as another (Vector2 where a Vector3 goes): Unity's conversion, written out
            if (info.Type != null && info.ConvertedType != null && !Same(info.Type, info.ConvertedType) && UnityConverted(text, info.Type, info.ConvertedType) is string converted)
                return converted;
            // A bool where a vector of bools goes is every part of one (Lowerer.Unity.Masks.cs)
            if (MaskOfBool(text, e, info.Type, info.ConvertedType) is string every)
                return every;
            // `new int[n].Length`: no place says the type of what is made
            if (text.StartsWith("[", StringComparison.Ordinal) && (text.StartsWith("[default;", StringComparison.Ordinal) || SaysNoType(text)) && IsReadFrom(e))
                return OfItsType(text, info.Type, e);
            return text;
        }

        // `[]`, `[[], []]`, `[null]`, `[1: []]`: a collection whose values don't say what it holds
        static bool SaysNoType(string text) =>
            text.EndsWith("[]]", StringComparison.Ordinal) || text.Replace("null", "").All(at => at == '[' || at == ']' || at == ',' || at == ' ');

        // Whether a member or an element of `e` is what is read
        static bool IsReadFrom(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is MemberAccessExpressionSyntax member && member.Expression == at || at.Parent is ElementAccessExpressionSyntax element && element.Expression == at;
        }

        string OfItsType(string made, ITypeSymbol type, SyntaxNode at) =>
            Use("OfType", "// A collection made where nothing else says its type.\nT OfType<T>(T made) { return made; }\n") + "<" + TypeName(type, at) + ">(" + made + ")";

        // A collection asked to have room: the match keeps room by itself, and what says how much is worked out first
        // where that does something
        string WithRoom(SyntaxNode at, ITypeSymbol type, ExpressionSyntax room, string made) =>
            Calm(room) ? made
                : Use("WithRoom", "// A collection made with room for so many, which the match has by itself.\nT WithRoom<T>(int room, T made) { return made; }\n")
                    + "<" + TypeName(type, at) + ">(" + Expression(room) + ", " + made + ")";

        string Unconverted(ExpressionSyntax e)
        {
            // `a = b = 0;`, the line before has written: what `a` is given (Lowerer.Forms.Chained.cs)
            if (ChainValue(e) is string chained)
                return chained;
            // A field read as a tag, kept as a number: read as text, its name; given a tag, its member (Identity.TagSearch)
            if (numberedTags.Count > 0 && TagFieldWritten(e) is string tagField)
                return tagField;
            // An element of a list the statement has taken out to change (Lowerer.Data.Changed.cs)
            if (dataTaken.Count > 0 && dataTaken.TryGetValue(e, out var taken))
                return taken;
            // Code kept in a field: a method or a lambda made a value, `null`, a test against it, a call (Identity.Events.Code)
            if (CodeValue(e) is string kept)
                return kept;
            // Unity's `Input` and the Input System's devices: the player's devices, read by name (Identity.Input)
            if (DevicesRead(e) is string device)
                return device;
            // `null` of a class of the game's, and a test for it (Lowerer.Nulls.cs)
            if (NullValue(e) is string none)
                return none;
            // A closed hierarchy's value: `null` as kind 0, a type test, a cast (Lowerer.Values.Hierarchy.cs)
            if (FamilyValue(e) is string family)
                return family;
            // What only a reference can say of the game's own data: `null`, the same object (Lowerer.Data.cs)
            if (FoundTest(e) is string place)
                return place;
            if (DataRefused(e) is string noReference)
                return noReference;
            // One of Unity.Mathematics' vectors of bools is a vector of 1s and 0s (Lowerer.Unity.Masks.cs)
            if (Mask(e) is string mask)
                return mask;
            // Whether the entity has a component, asked where it isn't the method's filter (another file's line, a sort's
            // comparison read in its call, is none of the entity's own code)
            if (code != null && MayTest(e) && e.SyntaxTree == code.Model.SyntaxTree && PresenceOf(e, code) is Presence presence)
                return PresenceText(presence, IsWholeCondition(e));
            // A prefab is the value it is kept as, and as a condition whether there is one (Identity.Prefabs)
            if (PrefabValue(e) is string prefab)
                return prefab;
            // An asset as a condition: whether there is one (ScriptableObjects)
            if (AssetValue(e) is string row)
                return row;
            // A PhysicsMaterial2D tested, compared with null or with another in its place (Unity.Physics2D.Materials)
            if (Material2DTested(e) is string material)
                return material;
            // An identity as a value is the entity it is on, and as a condition whether there is one
            if (IdentityValue(e) is string identity)
                return identity;
            // ...and so is a Transform or a GameObject
            if (ObjectValue(e) is string entity)
                return entity;
            return Plain(e);
        }

        string IdentityValue(ExpressionSyntax e)
        {
            if (e is ParenthesizedExpressionSyntax || e is LiteralExpressionSyntax || e is DefaultExpressionSyntax || e is DeclarationExpressionSyntax || e is BaseObjectCreationExpressionSyntax
                || e is PostfixUnaryExpressionSyntax || e is AssignmentExpressionSyntax || e is ConditionalExpressionSyntax || e is AwaitExpressionSyntax || e is CastExpressionSyntax)
                return null;
            var info = model.GetTypeInfo(e);
            if (!(info.Type is INamedTypeSymbol type) || !IsIdentity(type) && !IsKeptBody(type) && !IsPurrChunkViewer(type) && !IsPurrMeshCollider(type) || model.GetSymbolInfo(e).Symbol is INamedTypeSymbol)
                return null;
            if (info.ConvertedType?.SpecialType == SpecialType.System_Boolean)
                return IsThere(e, true);
            // A Rigidbody as a value: another entity's is the reference, as it lowers; the code's own, kept, compared or
            // handed on, is its entity, and what a member of it is asked of the body it is handed (Unity.Physics.Kept)
            if (IsKeptBody(type) || IsPurrChunkViewer(type) || IsPurrMeshCollider(type))
                return code != null && HeldOf(e, code) is Held held && (held.Kind == Hold.Own || held.Kind == Hold.Lookup) && AsValue(e, code)
                    ? SaidToBe(e, type, EntityOf(held, e))
                    : null;
            // Where a class above it goes (an argument, a field, a list of them), the entity said to be of that class:
            // a `Harvester` is a `Unit` (Identity.Inherit)
            if (info.ConvertedType is INamedTypeSymbol above && IsAbove(above, type))
                type = above;
            string entity = EntityText(e);
            return AsItIs(e, type, entity) ?? SaidToBe(e, type, entity);
        }

        // An expression as it is written, whatever its type.
        string Plain(ExpressionSyntax e)
        {
            switch (e)
            {
                case LiteralExpressionSyntax literal:
                    return Literal(literal);
                case ParenthesizedExpressionSyntax p:
                    return "(" + Expression(p.Expression) + ")";
                // `Instantiate(prefab) as GameObject`: what a making call gives is of the type it is given already
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression) && MakingCall(b.Left, out _) != null
                    && model.GetTypeInfo(b.Left).Type is ITypeSymbol made && Same(made, model.GetTypeInfo(b.Right).Type):
                    return Expression(b.Left);
                // `GetNode("Ladder") as NavigationLink3D` (Godot.Shapes)
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression) && IsGodotHost && Strip(b.Left) is InvocationExpressionSyntax sought && GodotSought(sought, model) != null:
                    return Expression(b.Left);
                // `Scene.Instantiate() as Box`: the node is said to be one where it's made (Godot.Prefabs, GodotMadeValue)
                case ExpressionSyntax cast when IsGodotHost && (cast is CastExpressionSyntax || cast.IsKind(SyntaxKind.AsExpression)) && GodotRowText(cast) is string row: // (Godot.Resources)
                    return row;
                case BinaryExpressionSyntax b when IsGodotHost && b.IsKind(SyntaxKind.AsExpression) && IsGodotInstantiate(Uncast(b.Left), model):
                    return Expression(b.Left);
                // `Rare is PackedScene`: whether there is one (Godot.Prefabs)
                case BinaryExpressionSyntax b when IsGodotHost && b.IsKind(SyntaxKind.IsExpression) && IsPrefabValue(b.Left, model) && IsGodotPackedScene(model.GetTypeInfo(b.Right).Type):
                    return PrefabSide(b.Left, null) + " != default";
                // Between classes, one under the other (Identity.Inherit)
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.AsExpression) || b.IsKind(SyntaxKind.IsExpression)) && (LinkAs(b) ?? TileAs(b) ?? AssetAsked(b) ?? GodotShapeTest(b) ?? GodotShapeOf(b) ?? InterfaceAs(b) ?? InheritedAs(b) ?? GodotIsType(b) ?? GodotAsType(b)) is string classed:
                    return classed; // ...and to and from an interface (Identity.Interfaces) or Godot entity type test
                // `n is int` of a value, `best is int` of a `T?` (Lowerer.Forms.Patterns.cs)
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.IsExpression) && TypeAsked(b) is string asked:
                    return asked;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression) || b.IsKind(SyntaxKind.IsExpression):
                    Report(b, "PCS0130", "`is` and `as` type tests aren't supported on this type in simulated code. Store an enum and compare it instead.");
                    return "false";
                // A comparison with what may be missing: a `?.`, a `T?` (Lowerer.Maybe.cs)
                case BinaryExpressionSyntax b when Compared(b) is string compared:
                    return compared;
                // Two tuples, compared part by part (Lowerer.Forms.Tuples.cs)
                case BinaryExpressionSyntax b when IsTupleComparison(b):
                    return InTurn(b, () => TupleComparison(b));
                // `Died != null`: whether the simulation's code subscribed anything to an event of its own (Identity.Events)
                case BinaryExpressionSyntax b when HeardTested(b) is string any:
                    return any;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                    return Equality(b);
                // Two of Unity's matrices, or one and a vector (Unity.Matrices)
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.MultiplyExpression) && model.GetSymbolInfo(b).Symbol is IMethodSymbol times && MatrixProduct(b, times) is string product:
                    return product;
                // Unity's or Godot's Quaternion turns a vector, or another rotation, with `*`: Purr's Math.Mul / Math.Rotate
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.MultiplyExpression) && model.GetSymbolInfo(b).Symbol is IMethodSymbol turn
                    && (IsUnity(turn.ContainingType) || IsGodot(turn.ContainingType)) && turn.ContainingType.Name == "Quaternion":
                    return IsGodot(turn.ContainingType) && turn.Parameters.Length == 2 && turn.Parameters[1].Type.Name == "Vector3"
                        ? "Math.Rotate(" + Expression(b.Left) + ", " + Expression(b.Right) + ")"
                        : "Math.Mul(" + Expression(b.Left) + ", " + Expression(b.Right) + ")";
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.MultiplyExpression) && model.GetSymbolInfo(b).Symbol is IMethodSymbol basisMul
                    && IsGodot(basisMul.ContainingType) && basisMul.ContainingType.Name == "Basis" && basisMul.Parameters.Length == 2 && basisMul.Parameters[1].Type.Name == "Vector3":
                    return GodotBasisTimes(b.Left, b.Right)
                        ?? (GodotBasisTurn(b.Left) is string turned ? "Math.Rotate(" + turned : "Math.Mul(" + Expression(b.Left)) + ", " + Expression(b.Right) + ")";
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.MultiplyExpression) && model.GetSymbolInfo(b).Symbol is IMethodSymbol bases
                    && IsGodot(bases.ContainingType) && bases.ContainingType.Name == "Basis" && bases.Parameters.Length == 2 && bases.Parameters[1].Type.Name == "Basis":
                    return "Math.Mul(" + Expression(b.Left) + ", " + Expression(b.Right) + ")";
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.MultiplyExpression) && model.GetSymbolInfo(b).Symbol is IMethodSymbol tint
                    && IsUnity(tint.ContainingType) && tint.ContainingType.Name == "Color" && tint.Parameters.Length == 2 && tint.Parameters[1].Type.Name == "Vector4":
                    return Refused(b, "`Color * Vector4` isn't supported in simulated code. Use `color * new Color(v.x, v.y, v.z, v.w)`.");
                // `target?.health ?? 0`, `target ?? other`: the value where there is one, the other where there isn't
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression) && Coalesce(b) is string either:
                    return either;
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.BitwiseAndExpression) || b.IsKind(SyntaxKind.BitwiseOrExpression) || b.IsKind(SyntaxKind.ExclusiveOrExpression))
                    && FlagsOf(b.Left, b.Right) is INamedTypeSymbol flags && !TakesBits(flags):
                    return FlagsRefused(b, b.OperatorToken.Text, flags);
                // `target?.hp + 1` where nothing takes it at once: kept before the statement (Lowerer.Maybe.cs)
                case BinaryExpressionSyntax b when IsLifted(b):
                    return KeptFirst(b);
                case PrefixUnaryExpressionSyntax u when IsLifted(u):
                    return KeptFirst(u);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.LogicalAndExpression):
                {
                    // What a test of a component the code holds says is known: `true && x` is x
                    string left = Expression(b.Left), right = Expression(b.Right);
                    return left == "true" ? right : right == "true" ? left : left + " && " + right;
                }
                // Godot's `a < b` of two vectors: by x, then by y, then by z
                case BinaryExpressionSyntax b when b.Kind() is SyntaxKind.LessThanExpression or SyntaxKind.LessThanOrEqualExpression or SyntaxKind.GreaterThanExpression or SyntaxKind.GreaterThanOrEqualExpression
                    && model.GetTypeInfo(b.Left).Type is INamedTypeSymbol ordered && IsGodot(ordered) && ordered.Name.StartsWith("Vector", StringComparison.Ordinal):
                    return "Godot.Order(" + Expression(b.Left) + ", " + Expression(b.Right) + ") " + b.OperatorToken.Text + " 0";
                case BinaryExpressionSyntax b when b.OperatorToken.Text == ">>>":
                case AssignmentExpressionSyntax shift when shift.OperatorToken.Text == ">>>=":
                    return Refused(e, "`>>>` isn't supported in simulated code. For an `int x`, use `(int)(((long)x & 0xffffffffL) >> (n & 31))`.");
                // `phase - Phase.Play`: how far apart two members of an enum are
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.SubtractExpression) && model.GetTypeInfo(b.Left).Type?.TypeKind == TypeKind.Enum && model.GetTypeInfo(b.Right).Type?.TypeKind == TypeKind.Enum:
                    return "int(" + Expression(b.Left) + ") - int(" + Expression(b.Right) + ")";
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AddExpression) && model.GetTypeInfo(b).Type?.SpecialType == SpecialType.System_String && (MissingText(b.Left) ?? MissingText(b.Right)) != null:
                    return TextPart(b.Left) + " + " + TextPart(b.Right);
                // `phase + 1`: the member that many further on
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.AddExpression) || b.IsKind(SyntaxKind.SubtractExpression)) && model.GetTypeInfo(b).Type is INamedTypeSymbol { TypeKind: TypeKind.Enum } member:
                    string number = model.GetTypeInfo(b.Right).Type?.TypeKind == TypeKind.Enum ? "int(" + Expression(b.Right) + ")" : Expression(b.Right);
                    return TypeName(member, b) + "(" + (model.GetTypeInfo(b.Left).Type?.TypeKind == TypeKind.Enum ? "int(" + Expression(b.Left) + ")" : Expression(b.Left)) + " " + b.OperatorToken.Text + " " + number + ")";
                case BinaryExpressionSyntax b:
                    return Expression(b.Left) + " " + b.OperatorToken.Text + " " + Expression(b.Right);
                // `pick++`, `pick += 2` of an `int? pick` (Lowerer.Maybe.cs)
                case ExpressionSyntax step when StepsMaybe(step, out var stepped):
                    return StepRefused(step, stepped);
                // `phase++` of an enum, `letter += (char)2` (Lowerer.Numbers.cs)
                case ExpressionSyntax step when StepOf(step) is string next:
                    return next;
                case AssignmentExpressionSyntax a when (a.IsKind(SyntaxKind.AndAssignmentExpression) || a.IsKind(SyntaxKind.OrAssignmentExpression) || a.IsKind(SyntaxKind.ExclusiveOrAssignmentExpression))
                    && FlagsOf(a.Left) is INamedTypeSymbol flags && !TakesBits(flags):
                    return FlagsRefused(a, a.OperatorToken.Text, flags);
                case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.CoalesceAssignmentExpression):
                    return CoalesceAssignment(a);
                case AssignmentExpressionSyntax a when MaskPartSet(a) is string part:
                    return part;
                case AssignmentExpressionSyntax a when RectPartSet(a) is string moved:
                    return moved;
                case AssignmentExpressionSyntax a when MaskJoined(a) is string joined:
                    return joined;
                // `tag = "Dead"` (Identity.Tags)
                case AssignmentExpressionSyntax a when TagAssigned(a) is string tagged:
                    return tagged;
                // `Match.timeScale = 0;`: the match's own scale (Identity.TimeScale)
                case AssignmentExpressionSyntax a when TimeScaleSet(a) is string scaled:
                    return scaled;
                // A simulated class's curve or gradient is the Inspector's (Lowerer.Unity.Curves.cs)
                case AssignmentExpressionSyntax a when CurveFieldSet(a) is string kept:
                    return kept;
                // ...and so is its PhysicsMaterial2D (Lowerer.Unity.Physics2D.Materials.cs)
                case AssignmentExpressionSyntax a when Material2DFieldSet(a) is string chosen:
                    return chosen;
                // `enemy.Died += OnEnemyDied;`: a subscription the match keeps (Identity.Events)
                case AssignmentExpressionSyntax a when Subscribed(a) is string subscribed:
                    return subscribed;
                case AssignmentExpressionSyntax a:
                {
                    if (code != null && IdentityAssignment(a) is string set)
                        return set;
                    if (EulerAnglesSet(a) is string angles)
                        return angles;
                    int said = Refusals;
                    // An assignment is a line of its own in Purr (Lowerer.Forms.Chained.cs)
                    bool taken = IsAssignmentValue(a);
                    // (`F(Made().spare = gem)`: the place is written twice, and the object it's in is made or found once)
                    var of = taken && SayCopies ? ObjectAt(a.Left) : null;
                    if (of != null && (chainKept.ContainsKey(of) || IsPlace(of) && Calm(of) && !IsGiven(of) && Calm(a.Right)))
                        of = null;
                    string whose = of == null ? null : FormLocal(of, "whose"), named = of == null ? null : NamedAs(of) + whose + " = " + Expression(of) + ";";
                    if (of != null)
                        chainKept[of] = whose;
                    string target = Expression(a.Left);
                    string assigned = Expression(a.Right);
                    if (of != null)
                        chainKept.Remove(of);
                    taken &= Refusals == said;
                    if (Refusals == said && (taken ? !PlaceIndexes(a.Left).All(Calm) : IsLambdaValue(a)))
                        return Refused(a, AssignmentValueRefused(a));
                    // A reference a static keeps is typed (Identity.Statics)
                    if (statics.Count > 0 && a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                        assigned = StaticReferenceValue(a.Left, assigned);
                    string written = target + " " + a.OperatorToken.Text + " " + assigned;
                    if (!IsSetByCode(a.Left) && chainWas.TryGetValue(a, out string was))
                    {
                        chainWas.Remove(a);
                        written = target + " = " + was + "; " + written;
                    }
                    return taken ? ValueOf(named == null ? new List<string> { written + ";" } : new List<string> { named, written + ";" }, target) : written;
                }
                // `ball.radius++;` (Unity.Physics.Sizes)
                case ExpressionSyntax one when (one is PrefixUnaryExpressionSyntax || one is PostfixUnaryExpressionSyntax) && code != null && ColliderStep(one) is string grown:
                    return grown;
                // `agent.avoidancePriority++;` (Unity.Agents)
                case ExpressionSyntax one when (one is PrefixUnaryExpressionSyntax || one is PostfixUnaryExpressionSyntax) && BlockStep(one) is string moved: // (Unity.Tilemaps)
                    return moved;
                case ExpressionSyntax one when (one is PrefixUnaryExpressionSyntax || one is PostfixUnaryExpressionSyntax) && code != null && (AgentStep(one) ?? SpinStep(one) ?? GodotAnglesStep(one)) is string stepped:
                    return stepped;
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.BitwiseNotExpression) && FlagsOf(u.Operand) is INamedTypeSymbol flags && !TakesBits(flags):
                    return FlagsRefused(u, "~", flags);
                // `-2147483648` is an int in C#, and a long written so in the simulation's code: the lowest int, as
                // Purr writes it (WholeNumber, Lowerer.Forms.cs)
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.UnaryMinusExpression) && u.Operand is LiteralExpressionSyntax
                    && model.GetConstantValue(u) is { HasValue: true, Value: var lowest } && (lowest is int i && i == int.MinValue || lowest is long l && l == long.MinValue):
                    return WholeNumber(lowest);
                // `!x.activeSelf`: whether it has the component that says it is off (Identity.Active)
                case PrefixUnaryExpressionSyntax u when ActiveNegated(u) is string off:
                    return off;
                case PrefixUnaryExpressionSyntax u:
                {
                    string operand = Expression(u.Operand);
                    if (u.IsKind(SyntaxKind.UnaryPlusExpression))
                        return model.GetTypeInfo(u.Operand).Type?.SpecialType is SpecialType.System_Byte or SpecialType.System_Char
                            ? "int(" + operand + ")" : operand;
                    // Keep two signs from becoming a decrement token.
                    if (u.IsKind(SyntaxKind.UnaryMinusExpression) && operand.StartsWith("-", StringComparison.Ordinal))
                        return "-(" + operand + ")";
                    return u.OperatorToken.Text + operand;
                }
                case PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.SuppressNullableWarningExpression):
                    return Expression(u.Operand);
                case PostfixUnaryExpressionSyntax u:
                    return Expression(u.Operand) + u.OperatorToken.Text;
                case ConditionalExpressionSyntax c when EitherRefused(c) is string refusedEither:
                    return refusedEither;
                case ConditionalExpressionSyntax c:
                    return Expression(c.Condition) + " ? " + Arm(c.WhenTrue) + " : " + Arm(c.WhenFalse);
                case IdentifierNameSyntax id:
                    return Identifier(id);
                case GenericNameSyntax g:
                    return g.Identifier.ValueText + TypeArguments(g, g);
                // What PurrNet's PlayerID has of its own (Lowerer.Players.cs)
                case ExpressionSyntax own when (own is MemberAccessExpressionSyntax || own is InvocationExpressionSyntax || own is BaseObjectCreationExpressionSyntax) && PlayerMember(own) is string player:
                    return player;
                case MemberAccessExpressionSyntax m:
                    return MemberAccess(m);
                case InvocationExpressionSyntax call:
                    return Invocation(call);
                case BaseObjectCreationExpressionSyntax creation:
                    return Creation(creation);
                case DefaultExpressionSyntax d:
                    return DefaultOf(d);
                case ElementAccessExpressionSyntax el when model.GetTypeInfo(el.Expression).Type is INamedTypeSymbol indexed && indexed.TypeKind == TypeKind.Struct && (IsUnity(indexed) || IsMathematics(indexed) || IsGodot(indexed)):
                    return Refused(el, indexed.Name.Contains("x") && char.IsDigit(indexed.Name[indexed.Name.Length - 1])
                        ? $"`{indexed.Name}[...]` isn't supported in simulated code. Use `.c0` to `.c3` for a column and `.c0.x` for a number."
                        : $"`{indexed.Name}[...]` {(IsGodot(indexed) ? PickedByNumber.Replace(".x", ".X").Replace(".r", ".R").Replace("[Length(3)] public float[] parts", "[Length(3)] public float[] Parts") : PickedByNumber)}");
                case ElementAccessExpressionSyntax el when IsCurveIndexed(el):
                    return CurveElement(el);
                case ElementAccessExpressionSyntax el when GodotCastFraction(el) is string fraction:
                    return fraction;
                case ElementAccessExpressionSyntax el when IsArrayOfMany(el.Expression):
                    return ElementOfMany(el);
                case ElementAccessExpressionSyntax el when Ranged(el) is string piece: // (Lowerer.Text.Methods.cs)
                    return piece;
                case ElementAccessExpressionSyntax el:
                    // A dictionary's key that may be missing, where C# throws (Lowerer.Collections.Methods.cs)
                    ThrowsHint(el);
                    // `items[^1]`: counted from the end, by the length the place has as it is read
                    if (el.ArgumentList.Arguments.Count == 1 && Strip(el.ArgumentList.Arguments[0].Expression).IsKind(SyntaxKind.IndexExpression) && !chainKept.ContainsKey(el.ArgumentList.Arguments[0].Expression))
                    {
                        string last() => Listed(el.Expression) + Letters(el) + "[" + FromEnd(el) + "]";
                        if (!IsPlace(el.Expression) || !Calm(el.Expression) || SayCopies && SaysName(el.Expression) && !chainKept.ContainsKey(Strip(el.Expression)))
                            return LastOfNamed(el, last) ?? RefuseAt(el, "PCS0551", $"Store `{Short(el.Expression)}` in a local before reading it from the end with `{el.ArgumentList}`.");
                        return last();
                    }
                    return Expression(el.Expression) + Letters(el) + "[" + string.Join(", ", el.ArgumentList.Arguments.Select(a => Expression(a.Expression))) + "]";
                case PredefinedTypeSyntax t:
                    return t.Keyword.Text;
                case CastExpressionSyntax cast:
                    return Cast(cast);
                case InterpolatedStringExpressionSyntax text:
                    return Interpolated(text);
                case SwitchExpressionSyntax sw:
                    return SwitchExpression(sw);
                case IsPatternExpressionSyntax pattern:
                    return Pattern(pattern);
                case AwaitExpressionSyntax wait:
                    return GodotAwait(wait) ?? "await " + Expression(wait.Expression);
                case CheckedExpressionSyntax c:
                    return Expression(c.Expression);
                case LambdaExpressionSyntax lambda:
                    return Lambda(lambda);
                case ThisExpressionSyntax t when AssetThis(t) is string self:
                    return self;
                case ThisExpressionSyntax t when NamesObject(t):
                    return "this";
                case ThisExpressionSyntax t:
                    Report(t, "PCS0131", "`this` can't be used as a value here. Pass the fields you need instead.");
                    return "this";
                case ConditionalAccessExpressionSyntax ca:
                    return ConditionalAccess(ca);
                case MemberBindingExpressionSyntax binding:
                    return Binding(binding);
                case TupleExpressionSyntax t:
                    return TupleValue(t);
                case ThrowExpressionSyntax t:
                    Report(t, "PCS0110", "Exceptions aren't supported in simulated code. Return a `Result<T, E>` and use `return Fail(error);`.");
                    return "default";
                // An array made is a list made (Lowerer.Arrays.cs)
                case ArrayCreationExpressionSyntax _:
                case ImplicitArrayCreationExpressionSyntax _:
                case InitializerExpressionSyntax written when written.IsKind(SyntaxKind.ArrayInitializerExpression):
                    return ArrayValue(e);
                case DeclarationExpressionSyntax d when d.Designation is SingleVariableDesignationSyntax single
                                                     && d.Parent is ArgumentSyntax unread && unread.RefKindKeyword.IsKind(SyntaxKind.OutKeyword)
                                                     && model.GetDeclaredSymbol(single) is ILocalSymbol never && NeverNamed(never):
                    // `out RaycastHit hit` that no line reads: `out _`, where purrc would say the local is never used
                    return "_";
                case DeclarationExpressionSyntax d when d.Designation is SingleVariableDesignationSyntax single:
                    // `out int count` that the code changes after is `out mut`: Purr's `out var` is read-only, as a `var` is.
                    // A list, or one in a struct, is another thing (Lowerer.Collections.Slots.cs)
                    return (d.Parent is ArgumentSyntax given && given.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) && model.GetDeclaredSymbol(single) is ILocalSymbol declared
                            && OutMut(declared) ? "mut " : "")
                        + (d.Type.IsVar ? "var" : TypeOf(model.GetDeclaredSymbol(single), model.GetTypeInfo(d.Type).Type, d)) + " " + RowName(model.GetDeclaredSymbol(single));
                case DeclarationExpressionSyntax d when d.Designation is DiscardDesignationSyntax:
                    return "_";
                case RangeExpressionSyntax r:
                    Report(r, "PCS0135", "Ranges aren't supported in simulated code. Use `Substring(start, length)` for text, or a loop for lists.");
                    return "default";
                case SizeOfExpressionSyntax s when SizeOfConstant(s) is string size:
                    return size;
                case SizeOfExpressionSyntax s:
                    Report(s, "PCS0136", "`sizeof` isn't supported for structs in simulated code. Use a constant.");
                    return "0";
                case TypeOfExpressionSyntax t:
                    Report(t, "PCS0137", "`typeof` can only be used in attributes in simulated code.");
                    return "default";
                default:
                    if (NoFormOf(e) is string why) // (Lowerer.Forms.cs)
                        Report(e, "PCS0102", why);
                    return "default";
            }
        }

        string Literal(LiteralExpressionSyntax literal)
        {
            switch (literal.Kind())
            {
                case SyntaxKind.NumericLiteralExpression:
                    // A float stays one where `var` takes its type: 1e9f is 1000000000.0, never the int 1000000000.
                    return literal.Token.Value switch
                    {
                        float f => Fractional(Number(f, true)),
                        double d => Fractional(Number(d, false)) + "d", // Purr's unmarked number is a float: a double says so
                        uint u => UnsignedLiteral(literal, u),
                        ulong u => UnsignedLiteral(literal, u),
                        // A long in the int range says so, as C#'s `5L` does (`ticks * 1000000007L` multiplies longs);
                        // past it, Purr's literal is a long by itself
                        long l when l >= int.MinValue && l <= int.MaxValue => literal.Token.Text.TrimEnd('u', 'U', 'l', 'L') + "L",
                        _ => literal.Token.Text.TrimEnd('u', 'U', 'l', 'L'),
                    };
                case SyntaxKind.TrueLiteralExpression:
                    return "true";
                case SyntaxKind.FalseLiteralExpression:
                    return "false";
                case SyntaxKind.DefaultLiteralExpression:
                    return Material2DNull(literal) ? Material2DType() + " { }" : ZeroOf(model.GetTypeInfo(literal).ConvertedType, literal) ?? "default";
                case SyntaxKind.NullLiteralExpression:
                    // A material that is none (Unity.Physics2D.Materials)
                    if (Material2DNull(literal))
                        return Material2DType() + " { }";
                    if (NumberNull(literal))
                        return "default";
                    // Nothing, for a T?: Purr's null is that alone.
                    if (ConvertedTo(model.GetTypeInfo(literal)) is INamedTypeSymbol n && n.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T)
                        return "null";
                    // A reference that names nothing is the entity that is none
                    if (model.GetTypeInfo(literal).ConvertedType is INamedTypeSymbol reference && IsIdentity(reference))
                        return "default";
                    if (model.GetTypeInfo(literal).ConvertedType is INamedTypeSymbol bodyType && IsKeptBody(bodyType))
                    {
                        Report(literal, "PCS0103", $"Use `default` for no {KeptNoun(bodyType)} in simulated code, as in `{bodyType.Name} {KeptNoun(bodyType)} = default;`. Test the reference with `{KeptNoun(bodyType)} != null`.");
                        return "default";
                    }
                    // ...and a scene that is none, the prefab that is none (Godot.Prefabs)
                    if (IsGodotPackedScene(model.GetTypeInfo(literal).ConvertedType))
                        return "default";
                    // ...and an asset that is none, the row that is none (ScriptableObjects)
                    if (AssetNull(literal))
                        return "default";
                    // ...and a coroutine that is none (`routine = null;`), the task's handle that names no task
                    if (IsCoroutineHandle(model.GetTypeInfo(literal).ConvertedType) || literal.Parent is BinaryExpressionSyntax compared
                        && IsCoroutineHandle(model.GetTypeInfo(compared.Left == literal ? compared.Right : compared.Left).Type))
                        return "default";
                    if (literal.Parent is BinaryExpressionSyntax cmp
                        && (cmp.IsKind(SyntaxKind.EqualsExpression) || cmp.IsKind(SyntaxKind.NotEqualsExpression))
                        && model.GetTypeInfo(cmp.Left == literal ? cmp.Right : cmp.Left).Type is IArrayTypeSymbol)
                    {
                        Report(literal, "PCS0103", "An array is never `null` in simulated code. Check `.Length` instead.");
                        return "default";
                    }
                    if (TextNull(literal))
                        return "default";
                    Report(literal, "PCS0103", "`null` only works with a `T?` in simulated code. Use `default` for no entity, or make the type `T?`.");
                    return "default";
                case SyntaxKind.StringLiteralExpression:
                    return TextLiteral(literal); // (Lowerer.Forms.cs)
                case SyntaxKind.CharacterLiteralExpression:
                    // Keep the shared escapes. C# also has hex, Unicode and extra control
                    // escapes, whose decoded values are representable as numeric characters.
                    string token = literal.Token.Text;
                    if (token.Length >= 3 && literal.Token.Value is char ch && (token[1] == '\\'
                        ? "'\"\\nrt0".IndexOf(token[2]) < 0 : ch < ' ' || ch == 127))
                        return "char(" + ((int)ch).ToString(CultureInfo.InvariantCulture) + ")";
                    return token;
            }
            Report(literal, "PCS0104", $"The literal `{literal}` isn't supported in simulated code. Write its value another way.");
            return "default";
        }

        // A float as Purr writes it: the shortest text that reads back as the same float. Purr reads an exponent
        // (1E-30, 3.4028235E+38), so .NET's text is the text. It never goes through a decimal, which keeps seven
        // digits of a float and fifteen of a double, has no number under 1E-28 and throws for one over 7.9E+28.
        // Where .NET writes an exponent the same digits are written with the point moved, while that is short to read
        // (1E+09 is 1000000000, 1.2345678E-05 is 0.000012345678); past that the exponent stays.
        static string Number(double value, bool single)
        {
            string text = single ? ((float)value).ToString("R", CultureInfo.InvariantCulture) : value.ToString("R", CultureInfo.InvariantCulture);
            int e = text.IndexOf('E');
            if (e < 0)
                return text;
            string mantissa = text.Substring(0, e);
            bool negative = mantissa.StartsWith("-", StringComparison.Ordinal);
            if (negative)
                mantissa = mantissa.Substring(1);
            int point = mantissa.IndexOf('.');
            string digits = point < 0 ? mantissa : mantissa.Remove(point, 1);
            // How many of the digits stand before the point
            int whole = (point < 0 ? mantissa.Length : point) + int.Parse(text.Substring(e + 1), CultureInfo.InvariantCulture);
            if (whole > 21 || whole < -9)
                return text;
            string moved = whole <= 0 ? "0." + new string('0', -whole) + digits
                : whole >= digits.Length ? digits + new string('0', whole - digits.Length)
                : digits.Substring(0, whole) + "." + digits.Substring(whole);
            return (negative ? "-" : "") + moved;
        }

        static string Fractional(string number) =>
            number.IndexOfAny(new[] { '.', 'E', 'e' }) >= 0 || number.Contains("Infinity") || number.Contains("NaN") ? number : number + ".0";

        string Identifier(IdentifierNameSyntax id)
        {
            var symbol = model.GetSymbolInfo(id).Symbol;
            if (symbol is IParameterSymbol p && Same(p, entityParameter))
                return waitingEntity ? p.Name : code?.Own ?? "this";
            if (symbol is ILocalSymbol local && borrows.TryGetValue(local, out var place))
                return place;
            if (symbol != null && godotTransformVars.ContainsKey(symbol)) // (its place and its turn are read by GodotTransform)
                return Refused(id, GodotWholeTransform(model.GetTypeInfo(id).Type));
            if (handed.Count > 0 && symbol is IParameterSymbol its && handed.TryGetValue(symbol, out var argument))
                return argument == "default" && StandsInMore(id) ? TypedDefault(its.Type, id) : argument;
            if (AssetName(id, symbol) is string row)
                return row;
            // A row of FindAll<T>() of a component struct (a loop's, a chain's element) is the row's component
            if (code != null && (symbol is ILocalSymbol || symbol is IParameterSymbol) && code.Found.TryGetValue(symbol, out var rowLoop) && rowLoop.Query.Type is INamedTypeSymbol rowType && rowType.IsValueType)
                return RowName(symbol) + "." + rowLoop.Query.Binding;
            // A chain's lambda names the element its loop is at (Lowerer.Linq.cs)
            if (symbol != null && renamed.Count > 0 && renamed.TryGetValue(symbol, out var element))
                return element;
            if (symbol is ILocalSymbol placed && DataNamed(id, placed) is string named)
                return named;
            // The array a NonAlloc query fills, the method's own list (Unity.Physics.Buffers)
            if (symbol != null && BufferUse(id, symbol) is string held)
                return held;
            if (symbol != null && symbol.IsStatic)
            {
                if (IsMatchClock(symbol))
                    return MatchClockMember(id, symbol.Name);
                if (IsUnityTime(symbol.ContainingType))
                    return UnityTimeMember(id, symbol.Name);
            }
            if (InspectorsOwn(symbol) is string set)
                return RefuseAt(id, "PCS0945", InspectorsWords(symbol, set));
            if (code != null && symbol != null && IdentityName(id, symbol) is string own)
                return own;
            if (ChangingStatic(id, symbol) is string changing)
                return changing;
            switch (symbol)
            {
                case IFieldSymbol f when f.IsStatic && f.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(f):
                    Reach(f);
                    return Reference(f);
                case IFieldSymbol f when f.ContainingType?.TypeKind == TypeKind.Enum:
                    Reach(f.ContainingType);
                    return Reference(f.ContainingType) + "." + f.Name;
                case IMethodSymbol lf when lf.MethodKind == MethodKind.LocalFunction:
                    return LocalFunctionValue(id, lf);
                case IMethodSymbol m when m.IsStatic && m.DeclaringSyntaxReferences.Length > 0:
                    // A function named as a value (a Func).
                    Reach(m);
                    return Reference(m);
                case INamedTypeSymbol t:
                    if (IsUnity(t))
                        return UnityTypeName(t, id);
                    if (IsGodot(t))
                        return GodotTypeName(t, id);
                    Reach(t);
                    return Reference(t);
            }
            return symbol is IFieldSymbol || symbol is IPropertySymbol ? Word(id.Identifier.ValueText) : id.Identifier.ValueText;
        }

        // The enum a bit operator is used on, where one of its operands is one.
        INamedTypeSymbol FlagsOf(params ExpressionSyntax[] operands) =>
            operands.Select(o => model.GetTypeInfo(o).Type).OfType<INamedTypeSymbol>().FirstOrDefault(t => t.TypeKind == TypeKind.Enum);

        // A static that changes, used by code Purr runs. A simulated class's is the match's, kept in a singleton the
        // lowering makes for the class (Identity.Statics). A static class's field (the static spelling's systems
        // and their constants) and a struct's are refused where they are declared (PCS0020). In any other class (a
        // MonoBehaviour, a class of plain C#) a static is ordinary for the plain C# there, and the error is its use
        // by lowered code: a static is this machine's memory, which the match is no part of. A static property
        // that is set has no declaration Purr reads, so its use is the error in any class but a simulated one.
        string ChangingStatic(ExpressionSyntax at, ISymbol symbol)
        {
            if (PlayersProperty(at, symbol) is string players) // (Identity.Players)
                return players;
            if (symbol == null || !symbol.IsStatic || symbol.DeclaringSyntaxReferences.Length == 0 || symbol.ContainingType == null || IsGenerated(symbol))
                return null;
            // A static property with code: its expression, written here (Identity.Statics)
            if (symbol is IPropertySymbol read && IsStaticCode(read))
                return StaticCodeRead(at, read);
            if (MatchStatic(at, symbol) is string kept)
                return kept;
            var owner = symbol.ContainingType;
            bool changes = symbol is IFieldSymbol field ? owner.TypeKind == TypeKind.Class && !owner.IsStatic && !field.IsConst && !field.IsReadOnly && !Has(field, "Asset")
                : symbol is IPropertySymbol property && property.SetMethod != null && owner.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property));
            if (!changes)
                return null;
            string type = ((symbol as IFieldSymbol)?.Type ?? ((IPropertySymbol)symbol).Type).ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            // A simulated class with type parameters, refused where it is declared (PCS0500): its statics are C#'s, one
            // for each type it is made with, and the class that would keep them for the match is the one made with it
            if (owner.IsGenericType && IsIdentity(owner))
            {
                var keeper = owner.TypeArguments.OfType<INamedTypeSymbol>().FirstOrDefault(a => IsIdentity(a) && !a.IsGenericType) is INamedTypeSymbol made ? $"`{made.Name}`" : "the class made with it";
                return RefuseAt(at, "PCS0530", $"`{symbol.Name}` is a static of the generic class `{Describe(owner)}`, so it isn't part of the simulation. Declare `public static {type} {symbol.Name}` in {keeper} instead.");
            }
            return RefuseAt(at, "PCS0530", $"`{symbol.Name}` is a mutable static outside the simulation. Move it to a SimulatedIdentity class or a singleton: `public struct Totals : ISingleton {{ public {type} {symbol.Name}; }}`.");
        }

        string MemberAccess(MemberAccessExpressionSyntax m)
        {
            var symbol = model.GetSymbolInfo(m).Symbol;
            if (symbol == null)
            {
                Report(m, "PCS0138", $"`{m}` is ambiguous or doesn't exist.");
                return "default";
            }
            if (InspectorsOwn(symbol) is string set) // (Lowerer.Godot.Components.cs)
                return RefuseAt(m.Name, "PCS0945", InspectorsWords(symbol, set));
            // How many entities have a T: `FindAll<T>().Count` (Lowerer.Linq.cs)
            if (FoundCount(m) is string counted)
                return counted;
            // What the match's scenes are, and a Scene's members (Identity.Scenes)
            if (symbol is IPropertySymbol && IsSceneManager(symbol.ContainingType) && ScenesProperty(m, symbol) is string loaded)
                return loaded;
            if (symbol is IPropertySymbol && !symbol.IsStatic && IsSceneValue(symbol.ContainingType))
                return SceneMember(m, symbol);
            if (IsGodotHost && GodotSceneRead(m, symbol) is string current)
                return current;
            // SceneManager's properties and events, in the words its methods have (Invocation)
            if ((symbol is IPropertySymbol || symbol is IEventSymbol) && SceneManagerWords(symbol) is string scenes)
                return RefuseAt(m, "PCS0108", scenes);
            if ((symbol is IPropertySymbol || symbol is IEventSymbol) && IsAsyncOperation(symbol.ContainingType))
                return SceneOperationMember(m);
            // `Session.Disconnected += Gone` keeps a method of this machine's: a menu's, in plain C#
            if ((symbol is IEventSymbol || symbol is IPropertySymbol) && SessionPlain(symbol) is string menus)
                return RefuseAt(m, "PCS0506", menus);
            if (OfSessionPlain(m.Expression) is string players)
                return players;
            if (AssetMember(m, symbol) is string row)
                return row;
            // A touch's member, in the package's words or worked out (Lowerer.Touches.cs)
            if (TouchedMember(m, symbol) is string touched)
                return touched;
            // The array a NonAlloc query fills (`this.buffer`), and its `Length` (Unity.Physics.Buffers)
            if (BufferMember(m) is string held)
                return held;
            // A group's key (Lowerer.Linq.Group.cs)
            if (GroupKey(m, symbol) is string key)
                return key;
            // How many entities a static list of a class's instances has (Identity.Statics)
            if (registries.Count > 0 && RegistryCount(m) is string count)
                return count;
            // How many a search finds, and a tag read as text (Identity.Tags)
            if (SearchCount(m) is string searched)
                return searched;
            if (IsTagProperty(symbol))
                return TagRead(m, m.Expression);
            if (IdentityMember(m, symbol) is string identity)
                return identity;
            if (ChangingStatic(m, symbol) is string changing)
                return changing;
            if (IsUnity(symbol.ContainingType) || IsMathematics(symbol.ContainingType))
                return UnityMember(m, symbol);
            if (TileValueMember(m, symbol, () => Expression(m.Expression)) is string tiles) // (Unity.Tilemaps)
                return tiles;
            if (IsGodot(symbol.ContainingType) || IsGodotCollections(symbol.ContainingType))
                return GodotMember(m, symbol);
            if (GeometryMember(m, symbol) is string geomMember)
                return geomMember;
            if (NavigationMember(m, symbol) is string navMember)
                return navMember;
            if (ChunksMember(m, symbol) is string chunkMember)
                return chunkMember;
            if (BehaviorTreeMember(m, symbol) is string btMember)
                return btMember;
            // A tuple's element, by its name or its place (Lowerer.Forms.Tuples.cs)
            if (symbol is IFieldSymbol element && element.ContainingType?.IsTupleType == true)
                return Expression(m.Expression) + "." + TupleField(element);
            // `Slots.Count` of a property that hands on a list: the list's own; of one that does more, what is said of it
            // (Identity.Properties)
            symbol = AsHanded(m.Expression, symbol);
            if (symbol.ContainingType?.TypeKind == TypeKind.Interface && PropertyRefused(m.Expression))
                return "default";
            var library = LibraryMember(m, symbol);
            if (library != null)
                return library;
            // `this.x` in a struct's method is x: Purr's methods see their fields by name.
            if (Strip(m.Expression) is ThisExpressionSyntax)
                return Word(m.Name.Identifier.ValueText);
            switch (symbol)
            {
                case IFieldSymbol f when f.ContainingType?.TypeKind == TypeKind.Enum:
                    Reach(f.ContainingType);
                    return Reference(f.ContainingType) + "." + f.Name;
                case IFieldSymbol f when f.IsStatic && f.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(f):
                    // A constant of a class or a struct: Purr's constants belong to their namespace.
                    Reach(f);
                    return Reference(f);
                case INamedTypeSymbol t:
                    if (IsUnity(t))
                        return UnityTypeName(t, m);
                    if (IsGodot(t))
                        return GodotTypeName(t, m);
                    Reach(t);
                    return Reference(t);
                case IMethodSymbol method when method.IsStatic && method.DeclaringSyntaxReferences.Length > 0:
                    Reach(method);
                    return Reference(method);
            }
            return Expression(m.Expression) + "." + m.Name.Identifier.ValueText;
        }

        // What a menu's plain C# has of Session and the simulation's code doesn't, with what that code writes instead: null
        // for what it has too
        string SessionPlain(ISymbol symbol)
        {
            if (!IsPurr(symbol.ContainingType, "Session"))
                return null;
            string Heard(string on, string name, string local = "") => $"write `[On<Events.{on}>{local}] static void {name}(Events.{on} {name.ToLowerInvariant()})`";
            string instead;
            switch (symbol.Name)
            {
                case "JoinAsync":
                    instead = "call `Session.Join(code)`, and handle `Events.Connected` and `Events.Disconnected` in `[On<T>, Local]` methods";
                    break;
                case "ConnectAsync":
                case "ConnectToAsync":
                    instead = "call `Session.Connect(address)`, and handle `Events.Connected` and `Events.Disconnected` in `[On<T>, Local]` methods";
                    break;
                case "OpenAsync":
                    instead = "call `Session.Open()`, and read `Session.room` in a [View] method";
                    break;
                case "RoomChanged":
                    instead = "read `Session.room` in a [View] method";
                    break;
                case "HostChanged":
                    instead = "read `Session.server` in a [View] method";
                    break;
                case "players":
                case "Players":
                case "PlayerJoined":
                    instead = Heard("PlayerJoined", "Joined");
                    break;
                case "PlayerLeft":
                    instead = Heard("PlayerLeft", "Left");
                    break;
                case "Connected":
                    instead = Heard("Connected", "Arrived", ", Local");
                    break;
                case "Disconnected":
                    instead = Heard("Disconnected", "Gone", ", Local");
                    break;
                case "SendPacket":
                    instead = "send an event for what the match must know, and send packets from a [View] method";
                    break;
                case "Subscribe":
                case "Unsubscribe":
                    instead = $"no packet arrives: hear them in this class's `{(IsGodotHost ? (symbol.Name == "Subscribe" ? "_EnterTree" : "_ExitTree") : symbol.Name == "Subscribe" ? "OnEnable" : "OnDisable")}`";
                    break;
                default:
                    return null;
            }
            return $"`Session.{symbol.Name}` is for plain C#, such as a menu. In simulated code, {instead}.";
        }

        // A member of one of those: `Session.players.Count`
        string OfSessionPlain(ExpressionSyntax of) =>
            model.GetSymbolInfo(of).Symbol is IPropertySymbol property && SessionPlain(property) is string menus ? RefuseAt(of, "PCS0506", menus) : null;

        // ---- Calls ----

        string Invocation(InvocationExpressionSyntax call)
        {
            if (call.Expression is IdentifierNameSyntax nameof && nameof.Identifier.ValueText == "nameof" && model.GetSymbolInfo(call).Symbol == null)
                return Quote(call.ArgumentList.Arguments[0].Expression.ToString().Split('.').Last());
            if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
            {
                Report(call, "PCS0105", $"`{call.Expression}` is ambiguous or isn't a method.");
                return "default";
            }
            if ((OneObject(call, method) ?? FieldsComparedRefused(call, method) ?? BoxedEqualsRefused(call, method)) is string compared) // (Lowerer.Expressions.Own.cs)
                return compared;
            // `onDeath.AddListener(OnDied)`: a subscription the match keeps (Identity.Events)
            if (Listened(call) is string listened)
                return listened;
            if (IsBlockCall(call))
            {
                Report(call, "PCS0123", "A call that takes a block must be its own statement. Move it to its own line.");
                return "default";
            }
            if (IsGodotHost && (GodotSceneMethod(call) ?? GodotListText(call) ?? GodotRowText(call)) is string tree)
                return tree;
            // A Func's or an Action's value called: `content()`, `pick(a, b)`.
            if (method.MethodKind == MethodKind.DelegateInvoke)
                return Expression(call.Expression) + "(" + Arguments(call) + ")";
            // A local function is a function of its own, handed what it reads around it (Lowerer.Forms.Functions.cs)
            if (method.MethodKind == MethodKind.LocalFunction)
                return LocalFunctionCall(call, method);
            if (IsMatchFinish(method))
            {
                if (localCode || code?.Local == true)
                    return RefuseAt(call, "PCS0553", "`Match.Finish()` ends the match for everyone. Call it from a [Simulate] method. To leave this machine's session, use `Session.Leave()`.");
                return "Scene.Finish()";
            }
            if (SessionPlain(method) is string menus)
                return RefuseAt(call, "PCS0506", menus);
            if (call.Expression is MemberAccessExpressionSyntax { Expression: var whose } && OfSessionPlain(whose) is string players)
                return players;
            if (method.Name == "SetInput" && IsPurr(method.ContainingType, "Session"))
            {
                string given = method.TypeArguments.Length == 1 ? method.TypeArguments[0].Name : "Aim";
                return RefuseAt(call, "PCS0506", $"`Session.SetInput` is for plain C#, such as `_Process`. Simulated code reads the player's input: take it as a parameter, like `void Step(in {given} input)`.");
            }
            if (method.Name == "HasFlag" && method.ContainingType?.SpecialType == SpecialType.System_Enum && call.Expression is MemberAccessExpressionSyntax has && FlagsOf(has.Expression) is INamedTypeSymbol flagged)
                return TakesBits(flagged) ? FlagsHas(call, has, flagged) : FlagsRefused(call, "HasFlag", flagged);
            if (TaskCallRefused(call, (method.ReducedFrom ?? method).OriginalDefinition) is string unstarted)
                return unstarted;
            // A worker's call, awaited in this machine's code, and its `.With(priority)` (Identity.Workers)
            if (WorkerCall(call, method) is string worker)
                return worker;
            if (IsTaskMember(method, "With") && Strip((call.Expression as MemberAccessExpressionSyntax)?.Expression) is InvocationExpressionSyntax started
                && model.GetSymbolInfo(started).Symbol is IMethodSymbol prioritized && IsWorker(prioritized) && call.ArgumentList.Arguments.Count == 1)
                return WorkerCall(started, prioritized, Expression(call.ArgumentList.Arguments[0].Expression));
            // A task kept is Purr's handle, which is cancelled as it is here; its priority is its call's
            if (IsTaskMember(method, "Cancel") && call.Expression is MemberAccessExpressionSyntax cancelled)
                return Expression(cancelled.Expression) + ".Cancel()";
            if (IsTaskMember(method, "With"))
                return RefuseAt(call, "PCS0598", $"Here a worker's priority is said where it is started: `var task = BuildMesh(input).With(WorkerPriority.Urgent);`. To change it while it waits, start the worker in a plain [View] or [On<T>, Local] method.");
            // A [ViewCall] method's call is the send of its made event (Identity.ViewCall)
            if (CalledViewSend(call, method) is string viewed)
                return viewed;
            // ...and a helper's that is the engine's, where no line was sorted (a static method, a getter): Identity.Helpers
            if (EngineHelper(method) is Helper engines)
                return RefuseAt(call, "PCS0548", CallsEngine(engines, call, call, true));
            if (AssetCall(call, method) is string row)
                return row;
            // `Prices.ContainsKey(k)` of a property that hands on a dictionary: the dictionary's own (Identity.Properties)
            if (call.Expression is MemberAccessExpressionSyntax handed && AsHanded(handed.Expression, method) is IMethodSymbol own)
                method = own;
            // LINQ's chains, each one loop (Lowerer.Linq.cs)
            if (ChainCall(call, method) is string chained)
                return chained;
            if (GodotEmits(call, method) is string emitted)
                return emitted;
            if (IdentityCall(call, method) is string identity)
                return identity;
            // SceneManager's loads are the match's, and so is what a Scene is (Identity.Scenes)
            if (IsSceneManager(method.ContainingType))
                return SceneCall(call, method);
            if (IsSceneValue(method.ContainingType) && !method.IsStatic)
                return SceneMethod(call, method);
            if (HashCodeCall(call, method) is string hashed) // (Lowerer.Hashes.cs)
                return hashed;
            if (IsUnity(method.ContainingType) || IsMathematics(method.ContainingType))
                return UnityCall(call, method);
            if (IsGodot(method.ContainingType))
                return GodotCall(call, method);
            if (GeometryCall(call, method) is string geomCall)
                return geomCall;
            if (NavigationCall(call, method) is string navCall)
                return navCall;
            if (ChunksCall(call, method) is string chunkCall)
                return chunkCall;
            if (BehaviorTreeCall(call, method) is string btCall)
                return btCall;
            var library = LibraryCall(call, method);
            if (library != null)
                return library;
            // A method of a closed hierarchy's, which runs the body of the value's kind (Lowerer.Values.Hierarchy.cs)
            if (FamilyCall(call, method) is string family)
                return family;
            if (method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method))
            {
                if (Entries.Any(k => Has(method, k)))
                {
                    Report(call, "PCS0106", Has(method, "View")
                        ? $"`{method.Name}` is a [View] method, which runs every frame by itself. Remove this call." // (a helper would be simulated code, which PCS0548 sends back to a [View])
                        : HearsVelocity(method)
                        ? $"`{method.Name}` can't be called directly, because it runs by itself once the agent's `Velocity` is set, with `AvoidanceEnabled` off too. Set `Velocity` in place of this call."
                        : $"`{method.Name}` can't be called directly, because the simulation runs [Simulate], [On<T>], [OnChanged], [View] and [Command] methods. Move the shared code to a helper method.");
                    return "default";
                }
                if (!method.IsStatic && GamesObject(method.ContainingType) is INamedTypeSymbol games)
                {
                    Report(call, "PCS0510", $"`{method.ContainingType.Name}.{method.Name}` can't be called here. " + GamesObjectAdvice(games));
                    return "default";
                }
                if (!method.IsStatic && method.ReducedFrom == null && method.ContainingType.TypeKind != TypeKind.Struct && !IsDataClass(method.ContainingType))
                {
                    Report(call, "PCS0107", $"`{method.Name}` is an instance method of a regular class, which simulated code can't call. Make it static, or move it to a struct.");
                    return "default";
                }
            }
            if (IsPlainSubscriptionMethod(method))
            {
                string target = !IsPurr(method.ContainingType, "PurrEvents") ? "SimulatedIdentity" : OnPurrComponent(method) ? "PurrComponent" : "PurrEvents";
                Report(call, "PCS0553", $"`{target}.{method.Name}` is for plain C# only. In simulated code, use an `[On<T>]` method, or `[On<T>, Local]` for this machine only.");
                return "default";
            }
            if (method.DeclaringSyntaxReferences.Length == 0 && !IsPurrApi(method) && !IsGenerated(method))
            {
                Report(call, "PCS0108", SceneManagerWords(method) ?? NavigationWords(method.ContainingType, $"`{method.ContainingType.Name}.{method.Name}`")
                    ?? InputActionWords(method.ContainingType, $"`{method.ContainingType.Name}.{method.Name}` reads", call.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax sampling && sampling.Identifier.ValueText == "Sample" && sampling.Parent is StructDeclarationSyntax, IsInputAction(method.ContainingType) ? InputActionAdvised(call, model) : null)
                    ?? UnityEventOfUnity(call, method) ?? $"`{method.ContainingType.ToDisplayString()}.{method.Name}` {NotTheGames(method.ContainingType)}");
                return "default";
            }
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            if (original.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(original) && original.MethodKind == MethodKind.Ordinary)
            {
                // A struct's method is passed what its code needs with no parameter written (the tick's clock, for one that
                // reads Match.deltaTime), before its own; any other is given it (Identity.Given)
                // (Lowerer.Text.Own.cs, Lowerer.Parts.cs)
                if (IsMember(original) && (Same(OwnToString(original.ContainingType), original) || IsHalf(original)))
                    Reach(original);
                if (IsMember(original))
                    return Callee(call, method) + "(" + string.Join(", ", MemberArguments(FactsOf(original), call).Concat(CallArguments(call, method))) + ")";
                Gives(Known(original), call);
                // An extension method is the function it is, and its first parameter what it is called on
                if (method.ReducedFrom != null && call.Expression is MemberAccessExpressionSyntax on && !IsPurrApi(original))
                {
                    Reach(original);
                    return Reference(original) + SampledSuffix(original) + (on.Name is GenericNameSyntax typed ? TypeArguments(typed, call) : "")
                        + "(" + string.Join(", ", CallArguments(call, method).Prepend(Expression(on.Expression))) + ")";
                }
            }
            return Callee(call, method) + "(" + Arguments(call) + ")";
        }

        // What's written before a call's arguments: a function's name (reached), a method on its receiver, a built-in's.
        string Callee(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string typeArguments = (call.Expression as GenericNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name as GenericNameSyntax) is GenericNameSyntax g
                ? TypeArguments(g, call) : "";
            var receiver = CalledOn(call);
            if (method.IsExtensionMethod && method.ReducedFrom != null && receiver != null)
                return Expression(receiver) + "." + method.Name + typeArguments;
            if (method.IsStatic)
            {
                if (IsPurr(method.ContainingType, "PlayerCamera")) // The simulation's own name (TypeName)
                    return "PurrPlayerCamera." + method.Name;
                if (IsPurrApi(method))
                    return (receiver != null && !(model.GetSymbolInfo(receiver).Symbol is INamedTypeSymbol owner && owner.Name == "Match") ? Expression(receiver) + "." : "") + method.Name + typeArguments;
                Reach(method);
                return Reference(method) + SampledSuffix(method) + typeArguments;
            }
            // (`this.Alive()` in a value's own method, as `this.hp` is `hp`)
            return (receiver != null && !(receiver is ThisExpressionSyntax) ? Expression(receiver) + "." + method.Name + SampledSuffix(method) : Word(method.Name + SampledSuffix(method))) + typeArguments;
        }

        string Arguments(InvocationExpressionSyntax call) =>
            string.Join(", ", model.GetSymbolInfo(call).Symbol is IMethodSymbol method ? CallArguments(call, method) : call.ArgumentList.Arguments.Select(Argument));

        // A call's arguments. An identity handed to a method of the game's is the component where the method reads
        // and writes its fields, and the entity where it uses it as a reference.
        IEnumerable<string> CallArguments(InvocationExpressionSyntax call, IMethodSymbol method, Dispatcher through = null)
        {
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            // Values a `params` takes one by one are the array C# makes of them (Lowerer.Params.cs)
            var spread = original.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(original) ? SpreadParameter(call, method, model) : null;
            var list = HandedArguments(call.ArgumentList.Arguments, method, spread, through);
            if (spread != null)
                list.Add(SpreadArgument(call, method, spread));
            return list;
        }

        // ...a constructor's too, less those `spread` takes
        List<string> HandedArguments(SeparatedSyntaxList<ArgumentSyntax> arguments, IMethodSymbol method, IParameterSymbol spread = null, Dispatcher through = null)
        {
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            bool own = IsWritten(original);
            var list = new List<string>();
            foreach (var argument in arguments)
            {
                var parameter = own ? ParameterOf(argument, method) : null;
                if (spread != null && Same(parameter, spread))
                    continue;
                var declared = parameter == null ? null : original.Parameters.FirstOrDefault(p => p.Name == parameter.Name);
                // A wrapper bound by the caller is a component there. A helper takes the entity
                // that owns it, just like a body kept in a field (Unity.Physics.Kept).
                if (declared?.Type is INamedTypeSymbol body && IsKeptBody(body)
                    && HeldOf(argument.Expression, code) is Held held && (held.Kind == Hold.Own || held.Kind == Hold.Lookup))
                {
                    if (declared.RefKind == RefKind.Ref || declared.RefKind == RefKind.Out)
                        list.Add(RefuseAt(argument, "PCS0527", $"The {KeptNoun(body)}'s binding can't be replaced. Pass `{argument.Expression}` by value and change its members inside `{original.Name}`."));
                    else
                        list.Add((argument.NameColon != null ? argument.NameColon.Name.Identifier.ValueText + ": " : "")
                            + SaidToBe(argument.Expression, body, EntityOf(held, argument.Expression)));
                }
                else if (declared != null && IsIdentity(declared.Type) && !IsReferenceParameter(declared))
                {
                    // (or its entity alone, where a body it may run takes that: Identity.Inherit)
                    string named = argument.NameColon != null ? argument.NameColon.Name.Identifier.ValueText + ": " : "";
                    if (through != null && through.Whole.Contains(declared.Ordinal))
                    {
                        list.Add(named + EntityText(argument.Expression));
                        continue;
                    }
                    list.Add(named + ComponentArgument(argument.Expression, declared, through));
                    // ...and beside it its entity, where the method is handed that (Identity.Entities, Handed)
                    if (through == null && HandedArgument(argument.Expression, declared) is string entity)
                        list.Add((argument.NameColon != null ? Known(original)?.Aliases[declared].EntityName + ": " : "") + entity);
                }
                else
                    list.Add(declared?.RefKind == RefKind.In && (IsCopy(argument.Expression) || LeftBefore(argument, original)) ? Copied(argument) : Argument(argument));
            }
            return list;
        }

        // What an `in` parameter is handed is a copy where it isn't a variable: `items[0].count` of a List, a property. As
        // Purr it's a place, which that parameter would go on reading (refs.h in the compiler)
        bool IsCopy(ExpressionSyntax given)
        {
            var type = model.GetTypeInfo(given).Type;
            if (type == null || !type.IsValueType && type.SpecialType != SpecialType.System_String)
                return false;
            for (var at = Strip(given); ; at = Strip(((MemberAccessExpressionSyntax)at).Expression))
            {
                var symbol = model.GetSymbolInfo(at).Symbol;
                if (symbol is IPropertySymbol property)
                    return !property.IsStatic && !property.ReturnsByRef && !property.ReturnsByRefReadonly;
                if (!(symbol is IFieldSymbol field) || field.IsStatic || field.ContainingType?.IsValueType != true || !(at is MemberAccessExpressionSyntax))
                    return false;
            }
        }

        string Argument(ArgumentSyntax a)
        {
            string name = a.NameColon != null ? a.NameColon.Name.Identifier.ValueText + ": " : "";
            if (a.RefKindKeyword.IsKind(SyntaxKind.OutKeyword))
                return name + "out " + Expression(a.Expression);
            return name + Expression(a.Expression);
        }

        string Copied(ArgumentSyntax a)
        {
            string value = Expression(a.Expression);
            return (a.NameColon != null ? a.NameColon.Name.Identifier.ValueText + ": " : "") + (value.EndsWith(")", StringComparison.Ordinal) ? value : ValueOf(new List<string>(), value));
        }

        // A call's type arguments name components: `world.Get<Health>(target)`
        string TypeArguments(GenericNameSyntax g, SyntaxNode at) =>
            "<" + string.Join(", ", g.TypeArgumentList.Arguments.Select(t => model.GetTypeInfo(t).Type is ITypeSymbol type && IsIdentity(type) ? ComponentName(type) : TypeName(model.GetTypeInfo(t).Type, at))) + ">";

        // ---- Values made ----

        string Creation(BaseObjectCreationExpressionSyntax creation)
        {
            var type = model.GetTypeInfo(creation).Type as INamedTypeSymbol;
            if (type == null)
            {
                Report(creation, "PCS0140", "The type created here isn't known.");
                return "default";
            }
            var args = creation.ArgumentList?.Arguments ?? default;
            if (IsGodotAsset(type)) // (its values are the build's: Lowerer.ScriptableObjects.cs)
                return RefuseAt(creation, "PCS0560", $"`new {type.Name}` can't make a Resource in simulated code. Save it as a .tres file and use it through a field, `[Export] public {type.Name} {Lower(type.Name)};`, or by its path, `GD.Load<{type.Name}>(\"res://...\")`.");
            if (IsIdentity(type))
            {
                // Unity makes the object and the simulation the component: an identity is made where its entity is
                if (!(creation.Parent is ArgumentSyntax made && IsSpawnArgument(made)))
                {
                    return RefuseAt(creation, "PCS0503", $"`new {type.Name}` must be spawned or added to an entity. Use `Spawn(new {type.Name} {{ ... }})` or `AddComponent(new {type.Name} {{ ... }})`.");
                }
                madeInCode.Add(type);
                foreach (var set in (creation.Initializer?.Expressions ?? default).OfType<AssignmentExpressionSyntax>())
                {
                    if (!(model.GetSymbolInfo(set.Left).Symbol is ISymbol field) || !(field is IFieldSymbol || field is IPropertySymbol))
                        continue;
                    if (HasCode(field))
                        RefuseAt(set.Left, "PCS0517", $"`{field.Name}` is a property with code, so it can't be set here. Set the field behind it, or set `{field.Name}` in `[On<Events.Spawned>] void OnSpawned()`.");
                    else if (FieldKind(field) == "unity")
                        RefuseAt(set.Left, "PCS0510", NotMade(field.Name, field));
                }
            }
            // A StringBuilder is text that grows: empty, or what it is given to start with (Lowerer.Text.cs)
            if (IsBuilder(type))
            {
                string starts = args.Count >= 1 && IsText(model.GetTypeInfo(args[0].Expression).Type) ? Expression(args[0].Expression) : null;
                return !SayCopies ? starts ?? "\"\"" : BuilderType() + (starts == null ? " { }" : " { text = " + starts + " }");
            }
            if (IsShared(type))
                return NewCollection(creation, type, args);
            if (IsUnity(type) && type.Name == "GameObject")
                return RefuseAt(creation, "PCS0503", $"`new GameObject({(args.Count == 0 ? "" : "...")})` can't add an object to the match. Make a prefab with a simulated class on it, keep it in a field (`public GameObject prefab;`) and use `Instantiate(prefab)`.");
            // A wait kept in a local is its seconds (Lowerer.Identity.Clock.cs)
            if (IsWaitForSeconds(type) && args.Count == 1)
                return model.GetTypeInfo(args[0].Expression).Type?.SpecialType == SpecialType.System_Single ? Expression(args[0].Expression) : "float(" + Expression(args[0].Expression) + ")";
            if (IsText(type))
                return TextCreation(creation, args); // (Lowerer.Text.Methods.cs)
            if (args.Count == 0 && (creation.Initializer == null || creation.Initializer.Expressions.Count == 0) && MadeOfNothing(type, creation) is string zeros)
                return zeros; // (Lowerer.Numbers.cs)
            if (PhysicsCreation(creation, type) is string physical)
                return physical;
            if (CurveCreation(creation, type) is string curve)
                return curve;
            if (IsGodot(type) && GodotCreation(creation, type) is string godotMade)
                return godotMade;
            if (GeometryCreation(creation, type) is string geomMade)
                return geomMade;
            if (NavigationCreation(creation, type) is string navMade)
                return navMade;
            if (ChunksCreation(creation, type) is string chunkMade)
                return chunkMade;
            // Its constructor's two values are its fields, which Purr makes one by
            if (IsPurr(type, "TrackedTransform") && args.Count == 2)
            {
                if (creation.Initializer != null)
                    Report(creation.Initializer, "PCS0141", $"Set {type.Name}'s values in its constructor: `new {type.Name}(...)`.");
                bool swapped = args[0].NameColon?.Name.Identifier.ValueText == "rotation";
                return $"TrackedTransform {{ position = {Expression(args[swapped ? 1 : 0].Expression)}, rotation = {Expression(args[swapped ? 0 : 1].Expression)} }}";
            }
            if (IsUnity(type) || IsMathematics(type) || IsPurrApi(type) && args.Count > 0)
            {
                if (creation.Initializer != null)
                    Report(creation.Initializer, "PCS0141", $"Set {type.Name}'s values in its constructor: `new {type.Name}(...)`.");
                var given = args.Select(a => Expression(a.Expression)).ToList();
                // `new Vector3(x, y)`: Unity's constructor leaves the parts it isn't given zero, and Purr's takes them all
                if (IsUnity(type) && type.Name.StartsWith("Vector", StringComparison.Ordinal) && given.Count > 0)
                    while (given.Count < VectorSize(type.Name))
                        given.Add("0");
                return TypeName(type, creation) + "(" + string.Join(", ", given) + ")";
            }
            // A class of a closed hierarchy, with its kind, from its constructor or its fields (Lowerer.Values.Hierarchy.cs)
            if (KeptFamily(type) is Family family && FamilyMade(creation, type, args, family) is string kind)
                return kind;
            string name = IsIdentity(type) ? ComponentName(type) : TypeName(type, creation);
            if (type.IsRecord && type.IsValueType) // (said by TypeName)
                return "default";
            if (args.Count > 0)
            {
                // A struct's constructor that only sets fields is a function that makes the value (Lowerer.Small.cs)
                if (!IsIdentity(type) && Made(creation, type, args) is string made)
                    return made;
                Report(creation, "PCS0109", $"`{type.Name}` can't use a constructor in simulated code. Set its fields by name: `new {type.Name} {{ field = value }}`.");
                return "default";
            }
            var inits = creation.Initializer?.Expressions ?? default;
            // What the lines after a Spawn set of the new entity is set here, where it is made (Identity.Entities)
            setLater.TryGetValue(creation, out var later);
            // A class under another is its component and those of the classes above it (Identity.Inherit)
            if (IsIdentity(type) && LineageCreation(creation, type, later) is string lineage)
                return lineage;
            var fields = Starting(type, model.GetSymbolInfo(creation).Symbol as IMethodSymbol,
                set => inits.OfType<AssignmentExpressionSyntax>().Any(a => a.Left is IdentifierNameSyntax to && to.Identifier.ValueText == set) || later != null && later.Any(l => l.Key == set));
            if (inits.Count == 0 && later == null && fields.Count == 0)
                return creation.Parent is ArgumentSyntax arg && IsSpawnArgument(arg) ? name : name + " { }";
            foreach (var init in inits)
            {
                if (init is AssignmentExpressionSyntax a && a.Left is IdentifierNameSyntax field)
                {
                    if (later == null || !later.Any(set => set.Key == field.Identifier.ValueText))
                    {
                        string fieldName = IsPurr(type, "Visibility") && field.Identifier.ValueText == "Group" ? "group"
                            : IsPurr(type, "TrackedTransform") ? field.Identifier.ValueText.ToLowerInvariant() : Word(field.Identifier.ValueText);
                        fields.Add(fieldName + " = " + Expression(a.Right));
                    }
                }
                else
                {
                    Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                }
            }
            if (later != null)
                fields.AddRange(later.Select(set => Word(set.Key) + " = " + set.Value));
            return name + " { " + string.Join(", ", fields) + " }";
        }

        bool IsSpawnArgument(ArgumentSyntax arg) =>
            arg.Parent?.Parent is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol m && IsPurrApi(m) && (m.Name == "Spawn" || m.Name == "Add" || m.Name == "AddComponent");

        // A new list, map or set is empty (`[]`), or holds what its initializer lists; one made from another is a copy.
        string NewCollection(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            if (IsQueue(type) || IsStack(type))
                return NewQueueOrStack(creation, type, args);
            // From one of another kind: a set's keys, a dictionary's keys, a queue (Lowerer.Collections.Methods.cs)
            if (CollectionFrom(creation, type, args) is string converted)
                return CollectionAnd(creation, type, converted);
            if (args.Count == 1 && model.GetTypeInfo(args[0].Expression).Type is ITypeSymbol from && IsShared(from) && !IsQueue(from) && !IsStack(from))
                return CollectionAnd(creation, type, CopiedOf(args[0].Expression));
            // A capacity is .NET's memory to plan, which the simulation's collections keep themselves: it says nothing
            if (args.Count == 1 && model.GetTypeInfo(args[0].Expression).Type?.SpecialType == SpecialType.System_Int32)
                return WithRoom(creation, type, args[0].Expression, NewCollection(creation, type, default));
            if (args.Count > 0)
            {
                Report(creation, "PCS0143", $"`{creation}` can't take these arguments. Use `new {type.Name}<...>()`, add items with `{{ a, b }}`, or copy another {CollectionKind(type)}.");
                return "[]";
            }
            return CollectionOf(creation, type);
        }

        // What a new collection's braces list: `{ a, b }`, `{ { key, value }, ... }`, `{ [key] = value, ... }`
        string CollectionOf(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            var inits = creation.Initializer?.Expressions ?? default;
            if (inits.Count == 0)
                return "[]";
            if (IsCollection(type, "Dictionary"))
            {
                // `{ { key, value }, ... }` and `{ [key] = value, ... }`
                List<ExpressionSyntax> keys = new List<ExpressionSyntax>(), values = new List<ExpressionSyntax>();
                foreach (var init in inits)
                {
                    if (init is InitializerExpressionSyntax { Expressions: { Count: 2 } pair })
                    {
                        keys.Add(pair[0]);
                        values.Add(pair[1]);
                    }
                    else if (init is AssignmentExpressionSyntax { Left: ImplicitElementAccessSyntax { ArgumentList: { Arguments: { Count: 1 } key } } } set)
                    {
                        keys.Add(key[0].Expression);
                        values.Add(set.Right);
                    }
                    else
                        Report(init, "PCS0144", "Write a Dictionary's items as `{ key, value }` or `[key] = value`.");
                }
                return "[" + string.Join(", ", Items(creation, type.TypeArguments[0], keys).Zip(Items(creation, type.TypeArguments[1], values), (key, value) => key + ": " + value)) + "]";
            }
            return "[" + string.Join(", ", Items(creation, type.TypeArguments.FirstOrDefault(), inits)) + "]";
        }

        // ---- Rewritten forms ----

        // (int)x is int(x), (Phase)n is Phase(n); a cast C# needs between Purr's same types says nothing.
        string Cast(CastExpressionSyntax cast)
        {
            var to = model.GetTypeInfo(cast.Type).Type;
            var from = model.GetTypeInfo(cast.Expression).Type;
            // `(int?)age`: a value where one may be missing, which is the value (Lowerer.Maybe.cs)
            if (IsNullable(to) && from != null)
            {
                if (!IsNullable(from) && AskedIfThere(cast))
                    return RefuseAt(cast, "PCS0145", $"`{cast}` always has a value. Use `{cast.Expression}`.");
                if (!IsNullable(from))
                    to = ((INamedTypeSymbol)to).TypeArguments[0];
                else if (!Same(from, to))
                    return RefuseAt(cast, "PCS0145", $"`{cast}` may have no value. Check `{cast.Expression} != null` first, and convert `{cast.Expression}.Value`.");
            }
            if (EveryValueArray(cast) is string every)
                return every;
            if (MathHashCast(cast, from, to) is string hashed) // (Lowerer.Hashes.cs)
                return hashed;
            if (IsGodotHost && Strip(cast.Expression) is InvocationExpressionSyntax sought && GodotSought(sought, model) != null) // (Godot.Shapes)
                return Expression(cast.Expression);
            if (GodotCustomAs(cast.Expression, to, cast) is string custom) // (Godot.Tiles)
                return custom;
            // What the cast holds is written once, whichever way the cast goes: written again for each way tried, a
            // refusal under a cast was said twice (`(float)(aim?.magnitude ?? 0f)`)
            var held = Expression(cast.Expression);
            if (AssetsAlike(from, to))
                return AssetAs(from, (INamedTypeSymbol)to, held);
            if (to == null || IsPhysicsMaterial2D(to))
                return held;
            // `(int)CollisionLayer`, `(int)(CollisionMask & 2)`: Godot's layers, a `uint` in C#, are written as the int whose
            // bits they are (GodotOwnProperty)
            if (IsGodotHost && from?.SpecialType == SpecialType.System_UInt32 && to.SpecialType == SpecialType.System_Int32 && IsGodotLayerBits(cast.Expression))
                return held;
            // `(int[])costs.Clone()`: C# has the copy as an object, and the copy is the value
            if (to is IArrayTypeSymbol && Strip(cast.Expression) is InvocationExpressionSyntax cloned && model.GetSymbolInfo(cloned).Symbol is IMethodSymbol clone
                && clone.Name == "Clone" && clone.ContainingType?.SpecialType == SpecialType.System_Array)
                return held;
            if (GodotLayerCast(cast, from) is string layers) // (Lowerer.Godot.Nodes.cs)
                return layers;
            string name = null;
            if (from != null)
            {
                name = TypeName(to, cast);
                if (name == TypeName(from, cast))
                    return held;
                if (UnityConverted(held, from, to) is string converted)
                    return converted;
            }
            if (to.SpecialType == SpecialType.System_Object || to.TypeKind == TypeKind.Interface)
            {
                Report(cast, "PCS0145", $"Casting to `{to.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}` isn't supported in simulated code. Keep the value's own type.");
                return held;
            }
            // Purr's char holds an int's bits, and C#'s sixteen of them
            if (to.SpecialType == SpecialType.System_Char && from != null && from.SpecialType != SpecialType.System_Byte && !model.GetConstantValue(cast).HasValue)
                return "char(" + (from.SpecialType != SpecialType.System_Int32 ? "int(" + held + ")" : Loosest(held) == Binds.Primary ? held : "(" + held + ")") + " & 65535)";
            // To and from an enum where it is not `Sides(n)` and `int(value)` alone (Lowerer.Flags.cs)
            if (EnumCast(cast, from, to, held) is string number)
                return number;
            return (name ?? TypeName(to, cast)) + "(" + held + ")";
        }

        // A `T?` put into text, read twice: null for a value that is there, and for a `?.` (Lowerer.Maybe.cs)
        string MissingText(ExpressionSyntax e) => !MayBeNone(e) ? null : IsRepeatable(Strip(e)) ? OperandText(Expression(Strip(e))) : NoPlace(Strip(e));

        bool MayBeNone(ExpressionSyntax e) => !(Strip(e) is ConditionalAccessExpressionSyntax) && IsNullable(model.GetTypeInfo(Strip(e)).Type);

        string TextPart(ExpressionSyntax e, string none = "", string format = null) =>
            MissingText(e) is string missing ? "(" + missing + " != null ? $\"{" + missing + "!" + ItsText(SaidBy(Strip(e), model, written: true), e) + (format == null ? "" : ":" + format) + "}\" : " + Quote(none) + ")" : Expression(e);

        // What a log says of a value that is no text, `text` being the value. Unity and Godot have a word for none.
        string Logged(ExpressionSyntax e, string text) => MissingText(e) == null ? "$\"{" + text + "}\"" : TextPart(e, IsGodotHost ? "<null>" : "Null");

        // $"score {s:F2}": Purr's interpolation is C#'s.
        string Interpolated(InterpolatedStringExpressionSyntax text)
        {
            bool verbatim = text.StringStartToken.Text.Contains("@"), raw = IsRawText(text.StringStartToken.Text);
            var result = new StringBuilder("$\"");
            foreach (var content in text.Contents)
            {
                switch (content)
                {
                    case InterpolatedStringTextSyntax t:
                        result.Append(InterpolatedText(t, verbatim, raw)); // (Lowerer.Forms.cs)
                        break;
                    case InterpolationSyntax i:
                        if (i.AlignmentClause != null)
                            Report(i.AlignmentClause, "PCS0147", "Alignment in interpolated strings (`{x,8}`) isn't supported in simulated code. Pad the text yourself.");
                        // A format the simulation's text has, the same characters on every machine (Lowerer.Text.cs)
                        string format = i.FormatClause == null ? null : TextFormat(i.FormatClause.FormatStringToken.Text, model.GetTypeInfo(i.Expression).Type, i.FormatClause);
                        if (format?.Length == 0)
                            format = null;
                        // `{best}` of an `int?`: nothing where there is none, as C# says it
                        result.Append('{').Append(TextPart(i.Expression, "", format)).Append(format == null || MayBeNone(i.Expression) ? "}" : ":" + format + "}");
                        break;
                }
            }
            return result.Append('"').ToString();
        }

        string SwitchExpression(SwitchExpressionSyntax sw)
        {
            // Arms of patterns, of text, of a tuple: a chain of `?:` (Lowerer.Forms.Patterns.cs)
            if (SwitchExpressionTested(sw) is string chain)
                return chain;
            var arms = new List<string>();
            foreach (var arm in sw.Arms)
            {
                string pattern;
                switch (arm.Pattern)
                {
                    case DiscardPatternSyntax _:
                        pattern = "_";
                        break;
                    case ConstantPatternSyntax constant when arm.WhenClause == null:
                        pattern = Expression(constant.Expression);
                        break;
                    default:
                        Report(arm.Pattern, "PCS0148", "This pattern isn't supported here. Use constants and `_` in switch arms, or `?:` for other tests.");
                        pattern = "_";
                        break;
                }
                arms.Add(pattern + " => " + Arm(arm.Expression));
            }
            return Expression(sw.GoverningExpression) + " switch { " + string.Join(", ", arms) + " }";
        }

        // Whether a pattern asks for something (`not null`, `{ }`) or for nothing (`null`, `not { }`). Null for any other
        static bool? AsksForOne(PatternSyntax pattern) => pattern switch
        {
            ParenthesizedPatternSyntax inside => AsksForOne(inside.Pattern),
            UnaryPatternSyntax not => !AsksForOne(not.Pattern),
            ConstantPatternSyntax none when IsNull(none.Expression) => false,
            RecursivePatternSyntax { Type: null, PositionalPatternClause: null, Designation: null, PropertyPatternClause: { Subpatterns: { Count: 0 } } } => true,
            _ => null,
        };

        // `x is int v` on a T? is Purr's; `x is null` is `x == null`; a constant is `==`.
        string Pattern(IsPatternExpressionSyntax pattern)
        {
            if (GodotShapeTest(pattern) is string shaped)
                return shaped;
            if (GodotIsPattern(pattern) is string godotPat)
                return godotPat;
            if (AssetPattern(pattern) is string kind) // `held is Sword sword` (ScriptableObjects.Families)
                return kind;
            if (TilePattern(pattern) is string tile) // `map.GetTile(cell) is OreTile ore` (Unity.Tilemaps)
                return tile;
            if ((InterfacePattern(pattern) ?? InheritedPattern(pattern)) is string classed)
                return classed; // `target is Harvester h` (Identity.Inherit), `d is Crate c` (Identity.Interfaces)
            bool? present = AsksForOne(pattern.Pattern);
            // `enemyPrefab is null`, `enemyPrefab is not null`: whether there is a prefab
            if (HasPrefabs && IsPrefabValue(pattern.Expression, model))
            {
                if (present != null)
                    return PrefabSide(pattern.Expression, null) + (present.Value ? " != default" : " == default");
                if (GodotSceneTested(pattern) is string scene)
                    return scene;
            }
            // `target is null`, `target is not null`: whether the reference names an entity
            if (present != null && !(Strip(pattern.Expression) is ConditionalAccessExpressionSyntax) && model.GetTypeInfo(pattern.Expression).Type is INamedTypeSymbol reference && IsReference(reference)
                && IsThere(pattern.Expression, present.Value) is string exists)
                return exists;
            // `target?.hp is null`, `is not null`: whether the `?.` has a value
            if (present != null && (Strip(pattern.Expression) is ConditionalAccessExpressionSyntax || IsLifted(Strip(pattern.Expression)))
                && (Strip(pattern.Expression) is ConditionalAccessExpressionSyntax asked ? AskedAlone(asked) : MaybeOf(pattern.Expression)) is Maybe maybe)
                return maybe.There == null ? (present.Value ? "true" : "false") : present.Value ? maybe.There : maybe.Missing;
            // `transform.parent is null`: whether there is an entity
            if (present != null && code != null && IsEntityObject(model.GetTypeInfo(pattern.Expression).Type) && ObjectEntity(pattern.Expression) is string entity)
                return ObjectThere(pattern.Expression, entity, present.Value);
            if (present != null && (PhysicsThere(pattern.Expression, present.Value) ?? (code == null ? null : InterfaceThere(pattern.Expression, present.Value))) is string held)
                return held;
            if (GodotCollisionPattern(pattern) is string touched)
                return touched;
            if (present != null && IsText(model.GetTypeInfo(pattern.Expression).Type))
                return TextNever(pattern, pattern.Expression, present.Value);
            // C# 9's patterns: `> 0 and < 10`, `{ hp: 0 }`, `(0, _)` (Lowerer.Forms.Patterns.cs)
            if (PatternTested(pattern) is string tested)
                return tested;
            if (pattern.Pattern is DeclarationPatternSyntax && NamedValue(pattern) is string named) // (Lowerer.Forms.Patterns.cs)
                return named;
            var value = Expression(pattern.Expression);
            switch (pattern.Pattern)
            {
                case ConstantPatternSyntax constant when constant.Expression.IsKind(SyntaxKind.NullLiteralExpression):
                    return value + " == null";
                case UnaryPatternSyntax not when not.Pattern is ConstantPatternSyntax c && c.Expression.IsKind(SyntaxKind.NullLiteralExpression):
                    return value + " != null";
                case ConstantPatternSyntax constant:
                    return value + " == " + ConstantText(constant.Expression);
                case DeclarationPatternSyntax declaration when declaration.Designation is SingleVariableDesignationSyntax single:
                    return value + " is " + TypeName(model.GetTypeInfo(declaration.Type).Type, declaration) + " " + single.Identifier.ValueText;
                case TypePatternSyntax type:
                    return value + " is " + TypeName(model.GetTypeInfo(type.Type).Type, type);
            }
            Report(pattern.Pattern, "PCS0149", "`is` only works on a `T?` or a result here, like `is int v` or `is null`. Use `==` or `<` for other values.");
            return "false";
        }

        // `==` of two vectors or two colors in Unity is "within 1e-5", and of two rotations "the same to a millionth"
        // (Purr's quaternion has no `==`); everything else is Purr's own `==`.
        string Equality(BinaryExpressionSyntax b)
        {
            if ((SameObjectRefused(b) ?? GodotNeverSame(b)) is string objects) // (Lowerer.Expressions.Own.cs, Godot.Shapes)
                return objects;
            // `tag == "Enemy"`: whether the entity has the tag (Identity.Tags)
            if (TagCompared(b) is string tagged)
                return tagged;
            // `enemyTag == "Boss"` of a field kept as a number: numbers compared (Identity.TagSearch)
            if (TagFieldCompared(b) is string comparedTags)
                return comparedTags;
            if (model.GetSymbolInfo(b).Symbol is IMethodSymbol op && (IsUnity(op.ContainingType) || IsGodot(op.ContainingType)))
            {
                string owner = op.ContainingType.Name;
                string helper = IsUnity(op.ContainingType) && owner.StartsWith("Vector", StringComparison.Ordinal) && !owner.EndsWith("Int", StringComparison.Ordinal) ? UnityVectorEquals(owner)
                    : IsBlock(op.ContainingType) ? "Tiles.Same" : owner == "Quaternion" ? Unity("UnityQuaternionEquals") : IsUnity(op.ContainingType) && owner == "Color" ? Unity("UnityColorEquals") : null;
                if (helper != null)
                {
                    var test = helper + "(" + Expression(b.Left) + ", " + Expression(b.Right) + ")";
                    return b.IsKind(SyntaxKind.EqualsExpression) ? test : "!" + test;
                }
            }
            // Two prefabs: whether they are the same one, and against null whether there is one
            if (HasPrefabs && (IsPrefabValue(b.Left, model) || IsPrefabValue(b.Right, model)))
                return PrefabSide(b.Left, b.Right) + " " + b.OperatorToken.Text + " " + PrefabSide(b.Right, b.Left);
            // The null guard of a PackedScene only a scene change is given (`if (NextLevel != null)`): the build says where the
            // Inspector sets none (Godot.Scenes). One that code instantiates is a value, tested above (Godot.Prefabs)
            if (IsGodotHost && IsNull(b.Left) != IsNull(b.Right)
                && model.GetTypeInfo(IsNull(b.Right) ? b.Left : b.Right).Type is ITypeSymbol sceneType && IsGodotPackedScene(sceneType))
                return b.IsKind(SyntaxKind.NotEqualsExpression) ? "true" : "false";
            // `box != null`, the Shape of a node's (Godot.Shapes)
            if (IsGodotHost && IsNull(b.Left) != IsNull(b.Right) && GodotShapeOf(IsNull(b.Right) ? b.Left : b.Right) is string shaped)
                return shaped + (b.IsKind(SyntaxKind.NotEqualsExpression) ? " != default" : " == default");
            if (GodotCollisionCompare(b) is string touched)
                return touched;
            // Two Transforms or GameObjects: whether they are of one entity, and whether there is one
            if (code != null && ObjectCompare(b) is string same)
                return same;
            // `d == null` of an interface: whether the entity is none of the classes that implement it (Identity.Interfaces)
            if (code != null && NamesNone(b.Left) != NamesNone(b.Right) && InterfaceThere(NamesNone(b.Right) ? b.Left : b.Right, b.IsKind(SyntaxKind.NotEqualsExpression)) is string one)
                return one;
            if (PhysicsCompare(b) is string met)
                return met;
            // `target == null`: whether there is no such entity with the component now
            if (NamesNone(b.Left) != NamesNone(b.Right) && IsThere(NamesNone(b.Right) ? b.Left : b.Right, b.IsKind(SyntaxKind.NotEqualsExpression)) is string there)
                return there;
            // `best == Mathf.Infinity`: whether a float is still the infinity it was set to (Lowerer.Small.cs)
            if (AgainstInfinity(b) is string infinite)
                return infinite;
            return Expression(b.Left) + " " + b.OperatorToken.Text + " " + Expression(b.Right);
        }

        // A lambda as a value: a Func. Its parameters' types come from where it goes, as Purr's do.
        string Lambda(LambdaExpressionSyntax lambda)
        {
            // A function as a value is this machine's own (spec, Function values): a view hands one on, and the
            // simulation's code none. (One kept in a local says so there, PCS0404 in `Declarator`.)
            // (A lambda a C# event is given, `player.Died += c => ...`, is the subscription's to speak of.)
            bool subscribed = lambda.Parent is AssignmentExpressionSyntax given && given.Right == lambda
                && (given.IsKind(SyntaxKind.AddAssignmentExpression) || given.IsKind(SyntaxKind.SubtractAssignmentExpression));
            if ((IsMatchCode() || code != null && code.Match && !code.Local) && !(lambda.Parent is EqualsValueClauseSyntax) && !subscribed)
            {
                Report(lambda, "PCS0404", "Lambdas can't be stored or passed as values in simulated code. Run the code directly, or pass an enum and `switch` on it. A [View] method can use lambdas.");
                return "default";
            }
            var body = lambda.Body as ExpressionSyntax;
            // A block that is one `return` is its expression: `x => { return x * 2; }`
            if (lambda.Body is BlockSyntax block)
            {
                if (block.Statements.Count == 1 && block.Statements[0] is ReturnStatementSyntax only && only.Expression != null)
                {
                    body = only.Expression;
                }
                else
                {
                    Report(lambda, "PCS0150", "This lambda must be a single expression, like `x => x * 2`. Move its block to a static method and call that: `x => Change(x)`.");
                    return "default";
                }
            }
            // Purr's lambdas name their parameters' types, which C# worked out from where the lambda goes.
            var symbol = model.GetSymbolInfo(lambda).Symbol as IMethodSymbol;
            string parameters = symbol == null ? "()" : "(" + string.Join(", ", symbol.Parameters.Select(p =>
                (p.RefKind == RefKind.Ref ? RefWord(p) : "") + TypeName(p.Type, lambda) + " " + p.Name)) + ")";
            return parameters + " => " + Expression(body);
        }
    }
}
