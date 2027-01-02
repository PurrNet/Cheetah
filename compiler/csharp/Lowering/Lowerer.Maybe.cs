// What C# writes for "there may be none": `x?.field`, `x?.M()`, `x ?? y`, `x ??= y;`, and a comparison with one of
// them. For a reference to another entity (of its class, its body or its wheel, a Transform or a GameObject) each is
// what `if (x != null)` is: the World asked whether the entity has the component now, or for a Transform whether the
// object is there, and the value read where it is. For a value that may be missing (`int?`) it is Purr's `T?`.
//
// Purr's `null` takes its type from a typed place (`int? best = null;`), so nothing here writes `test ? value : null`:
// a `?.` that is given its other value (`?? 0`) or compared (`> 0`) is one expression with the test in it, and one
// that is kept as it is (`int? hp = target?.hp;`, `best = target?.hp;`, `return target?.hp;`) is two statements.
// Arithmetic on what may be missing (`target?.hp + 1`, C#'s lifted operators) is the same with the sum as its value,
// and one that goes where nothing takes it at once (an argument, `is int found`) is those two statements written
// before the line, with the local they make named in it. Nothing here is in purrc or the runtime.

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
        // What may be missing where it is read.
        sealed class Maybe
        {
            public string There;        // The test that it is there; null where the code holds it, so it always is
            public string Missing;      // The test that it isn't
            public string Read;         // Its value, where it is there
            public bool Named;          // Whether that is a name the test makes
        }

        static bool IsNullable(ITypeSymbol type) => type is INamedTypeSymbol n && n.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T;

        // ---- `x?.member` ----

        // `x?.member` with its test and its value apart. Null where it is no form Purr has a place for.
        Maybe MaybeAccess(ConditionalAccessExpressionSyntax maybe)
        {
            var on = maybe.Expression;
            var type = model.GetTypeInfo(on).Type;
            // What is asked of it: its members from the `?.` on, or a call of its own method
            var asked = maybe.WhenNotNull is ConditionalAccessExpressionSyntax further ? further.Expression : maybe.WhenNotNull;
            var first = First(asked);
            if (first == null || !(model.GetSymbolInfo(first).Symbol is ISymbol member))
                return null;
            Maybe value;
            string named = null; // What the test calls it, where it gives it a name
            if (NoneTag(type) != null) // An object of a class of the game's, or none (Lowerer.Nulls.cs)
            {
                value = NamedObject(on);
                var inside = maybe.WhenNotNull as ConditionalAccessExpressionSyntax;
                var held = new Maybe { Read = value.Read };
                Maybe more = null;
                string read = AfterAsked(on, held, inside == null ? maybe.WhenNotNull : null, () => more = MaybeAccess(inside));
                if (inside == null)
                    return new Maybe { There = value.There, Missing = value.Missing, Read = read };
                if (more == null || more.There == null)
                    return more == null ? null : new Maybe { There = value.There, Missing = value.Missing, Read = more.Read };
                return new Maybe { There = value.There + " && " + more.There, Missing = "!(" + value.There + " && " + more.There + ")", Read = more.Read };
            }
            if (IsReference(type) || IsAnyCollider(type))
            {
                // A method of the identity is handed the component the code holds: one read through the World for
                // the code's own entity is no component it holds
                if (code == null || member is IMethodSymbol && HeldOf(on, code) is Held held && held.Kind == Hold.Own && held.Bound == null)
                    return null;
                value = Named(on);
                if (value == null || value.Read != null)
                    return value;
            }
            else if (IsNullable(type) && (IsPlace(on) || on is MemberBindingExpressionSyntax) && Calm(on) && !(member is IMethodSymbol))
            {
                value = Kept(on);
                named = value.Named ? value.Read : null;
            }
            else if (IsAsset(type) && Calm(on)) // An asset, or none (ScriptableObjects, Unity.Tilemaps)
            {
                string asset = OperandText(Expression(on)), once = OnceRead(on, ref asset);
                value = Tested(once + asset + " != default", once == "" ? asset + " == default" : "!(" + once + asset + " != default)");
                named = once == "" ? null : asset;
            }
            else
            {
                return null;
            }
            if (named != null)
            {
                value.Read = named;
                string read = null;
                Maybe more = null;
                if (maybe.WhenNotNull is ConditionalAccessExpressionSyntax within)
                    AfterAsked(on, value, null, () => more = MaybeAccess(within));
                else
                    read = AfterAsked(on, value, maybe.WhenNotNull);
                if (read == null && more == null)
                    return null;
                string there = value.There + (more?.There == null ? "" : " && " + more.There);
                return new Maybe { There = there, Missing = more?.There == null ? value.Missing : "!(" + there + ")", Read = read ?? more.Read };
            }
            if (maybe.WhenNotNull is ConditionalAccessExpressionSyntax inner)
            {
                // `a?.b?.c`: there where both are, the second asked only where the first is
                var rest = MaybeAccess(inner);
                if (rest == null)
                    return null;
                if (rest.There != null)
                    value = value.There == null ? Tested(rest.There, rest.Missing) : Tested(value.There + " && " + rest.There, "!(" + value.There + " && " + rest.There + ")");
                value.Read = rest.Read;
                return value;
            }
            value.Read = Expression(maybe.WhenNotNull);
            return value;
        }

        static Maybe Tested(string there, string missing) => new Maybe { There = there, Missing = missing };

        // Whether what is of this type names an entity, or none: an identity, its body or its wheel (Unity.Physics.Kept),
        // its viewer or its mesh, and the entity as a Transform or a GameObject (Identity.Objects).
        static bool IsReference(ITypeSymbol type) =>
            type is INamedTypeSymbol named && (IsIdentity(named) || IsKeptBody(named) || IsPurrChunkViewer(named) || IsPurrMeshCollider(named) || IsEntityObject(named));

        // The test that a reference names something: none (`There` null) for what the code holds, which is always
        // there; `Read` is "default" where it was refused, which is said. Null where there is no test to name.
        Maybe Named(ExpressionSyntax on)
        {
            if (code == null)
                return null;
            on = Strip(on);
            if (HeldOf(on, code) is Held held)
            {
                if (Twice(on, held) is Maybe twice)
                    return twice;
                string there = ThereOf(on, held);
                return there == null ? null : there == "true" ? new Maybe() : Tested(there, "!" + there);
            }
            // A collider a query gave, or gave none: whether it names an object, as `!= null` asks. The code's own does
            if (IsAnyCollider(model.GetTypeInfo(on).Type))
            {
                if (IsOwnPart(on, model))
                    return new Maybe();
                if (!Calm(on))
                    return KeptByTest(on, null, on);
                string part = Expression(on);
                return Tested(ObjectThere(on, part, true), ObjectThere(on, part, false));
            }
            // A Transform or a GameObject: whether it is of an entity, as `!= null` asks. The code's own is
            if (!IsEntityObject(model.GetTypeInfo(on).Type) || HasPrefabs && IsPrefabValue(on, model))
                return null;
            if (IsSelfTransform(on, code) || IsSelfGameObject(on, code) || TransformOf(on, code) is Held moved && EditingOf(moved) != null)
                return new Maybe();
            if (!Calm(on))
                return KeptByTest(on, null, on);
            return ObjectEntity(on) is string entity ? Tested(ObjectThere(on, entity, true), ObjectThere(on, entity, false)) : null;
        }

        // What a `?.` gives where that is itself a reference (`other?.target`): there where all of it is, and what it
        // names is too.
        Maybe NamedAfter(ConditionalAccessExpressionSyntax maybe)
        {
            var value = MaybeAccess(maybe);
            var type = model.GetTypeInfo(maybe).Type;
            bool prefab = HasPrefabs && IsPrefabValue(maybe, model);
            string tag = NoneTag(type);
            if (value == null || value.Read == "default" || !IsReference(type) && !prefab && tag == null)
                return value;
            // (its Transform or its object is the entity itself)
            if (IsEntityObject(type) && LastAsked(maybe).WhenNotNull is MemberBindingExpressionSyntax own && model.GetSymbolInfo(own).Symbol?.Name is "transform" or "gameObject")
                return value;
            // (what does something to give it, `other?.Pick() ?? spare`, is worked out once: in the test, which names it)
            string first = "";
            if (code != null && !Calm(LastAsked(maybe).WhenNotNull))
            {
                string name = Fresh(char.ToLowerInvariant(type.Name[0]) + type.Name.Substring(1));
                code.Taken.Add(name);
                first = Keeps() + "(" + value.Read + ", out var " + name + ") && ";
                value.Read = name;
            }
            string there = first + (tag != null ? value.Read + "." + tag + " != 0" : prefab ? value.Read + " != default" : IsEntityObject(type) ? ObjectThere(maybe, value.Read, true) : TheWorld(maybe) + ".Has<" + TypeText(new Held { Kind = Hold.Reference, Type = (INamedTypeSymbol)type, Entity = maybe }) + ">(" + value.Read + ")");
            return new Maybe
            {
                There = value.There == null ? there : value.There + " && " + there,
                Missing = value.There != null || first != "" || prefab || tag != null ? "!(" + (value.There == null ? "" : value.There + " && ") + there + ")" : IsEntityObject(type) ? ObjectThere(maybe, value.Read, false) : "!" + there,
                Read = value.Read,
            };
        }

        // `x?.member` where only whether it has a value is asked. What `x?.Take(1)` does is done all the same, where x is
        // there; and a member that may be missing itself is asked for too.
        Maybe AskedAlone(ConditionalAccessExpressionSyntax maybe)
        {
            var value = NamedAfter(maybe);
            if (value == null || value.Read == "default" || IsReference(model.GetTypeInfo(maybe).Type) || NoneTag(model.GetTypeInfo(maybe).Type) != null)
                return value;
            var last = LastAsked(maybe).WhenNotNull;
            string also = IsNullable(model.GetTypeInfo(last).Type) ? value.Read + " != null"
                : Calm(last) ? null
                : Use("Done", "// Works out a value where only that it's worked out matters.\nbool Done<T>(T value) { return true; }\n") + "(" + value.Read + ")";
            if (also == null)
                return value;
            also = value.There == null ? also : value.There + " && " + also;
            return new Maybe { There = also, Missing = "!(" + also + ")", Read = value.Read };
        }

        // `(int?)age` where only what may be missing could be asked: `.HasValue`, `.Value`, `== null`, `is null`
        bool AskedIfThere(CastExpressionSyntax cast)
        {
            SyntaxNode at = cast;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return IsReadFrom(cast) || at.Parent is IsPatternExpressionSyntax || at.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && IsNull(b.Left) != IsNull(b.Right);
        }

        // A reference is named twice where it may name nothing: where the World is asked, and where it is read. C#
        // works out what names it once, so that is something the same worked out twice (a field, a local, a
        // GetComponent), or a local the test itself makes: `deck.Pick() ?? fallback` is
        //     (UnityKept((Deck_Pick() at hand.deck), out var card) && world.Has<Card>(card) ? card : hand.fallback)
        Maybe Twice(ExpressionSyntax on, Held held) =>
            held.Kind != Hold.Reference || EditingOf(held) != null || Calm(on) && !MakesName(held.Variable == null ? Strip(held.Entity) : on) ? null : KeptByTest(held.Variable == null ? Strip(held.Entity) : on, held, on);

        // (...or where what names it makes a name itself, which can't be written twice: OnceRead)
        bool MakesName(ExpressionSyntax names) =>
            names.DescendantNodes().Any(n => n is ConditionalAccessExpressionSyntax || n.IsKind(SyntaxKind.CoalesceExpression)) && EntityText(names)?.IndexOf(", out ", StringComparison.Ordinal) >= 0;

        Maybe KeptByTest(ExpressionSyntax names, Held held, ExpressionSyntax on)
        {
            if (!(NamedByTest(names) is string name))
            {
                string value = held != null ? EntityText(names) : IsAnyCollider(model.GetTypeInfo(on).Type) ? Expression(on) : ObjectEntity(on);
                if (value == null || value == "default")
                    return value == null ? null : new Maybe { Read = "default" };
                var type = (held?.Type ?? model.GetTypeInfo(on).Type).Name;
                name = Fresh(char.ToLowerInvariant(type[0]) + type.Substring(1));
                code.Taken.Add(name);
                string first = Keeps() + "(" + value + ", out var " + name + ") && ";
                keptByTest[names] = (first, name, code);
            }
            string there = keptByTest[names].First + (held == null ? ObjectThere(on, name, true) : TheWorld(on) + (held.Previous ? ".HasPrevious<" : ".Has<") + TypeText(held) + ">(" + name + ")");
            return Tested(there, "!(" + there + ")");
        }

        // What names each of those: the first part of its test, and its local in the code it is lowered for
        readonly Dictionary<ExpressionSyntax, (string First, string Name, Facts In)> keptByTest = new Dictionary<ExpressionSyntax, (string, string, Facts)>();

        string NamedByTest(ExpressionSyntax e) => keptByTest.Count > 0 && keptByTest.TryGetValue(e, out var kept) && kept.In == code ? kept.Name : null;

        // The `.member` a chain after a `?.` starts with: `.hp`, `.transform.localPosition`, `.Take(1)`, `.pos.x`.
        static MemberBindingExpressionSyntax First(ExpressionSyntax asked)
        {
            while (true)
            {
                switch (asked)
                {
                    case MemberBindingExpressionSyntax binding: return binding;
                    case MemberAccessExpressionSyntax access: asked = access.Expression; continue;
                    case InvocationExpressionSyntax call: asked = call.Expression; continue;
                    case ElementAccessExpressionSyntax element: asked = element.Expression; continue;
                    case ParenthesizedExpressionSyntax p: asked = p.Expression; continue;
                    default: return null;
                }
            }
        }

        // The test that the identity before a `?.` or a `??` is there: asked of the World for a reference, for a
        // component of the code's own entity that it may lack (`var body = GetComponent<Body>();`, or the call where
        // it's written), and known ("true") for one the code holds. Null where it has no test to name.
        string ThereOf(ExpressionSyntax on, Held held)
        {
            if (ComponentValue(on, code) is Presence own)
            {
                own.Present = true;
                return PresenceText(own);
            }
            // TryGetComponent's `out` is named by its own test, and nowhere after
            if (held.Kind == Hold.Lookup)
                return null;
            return IsThere(on, true);
        }

        // The value of a `T?` that is there
        string ThereText(ExpressionSyntax on) => valued.TryGetValue(on, out string named) ? named : Expression(on) + "!";

        // `.member` after a `?.`: the member of what the `?.` asked of.
        string Binding(MemberBindingExpressionSyntax binding)
        {
            var maybe = binding.Ancestors().OfType<ConditionalAccessExpressionSyntax>().FirstOrDefault(c => c.WhenNotNull.Span.Contains(binding.Span));
            var symbol = model.GetSymbolInfo(binding).Symbol;
            if (maybe == null || symbol == null)
            {
                Report(binding, "PCS0138", $"`{binding}` is ambiguous or doesn't exist.");
                return "default";
            }
            var on = maybe.Expression;
            var owner = symbol.ContainingType;
            if (GodotNodeMember(binding, symbol) is string node)
                return node;
            if (GodotLoaded(binding, model) is string path)
                return GodotLoadedName(path);
            if (NoneTag(model.GetTypeInfo(on).Type) != null && !symbol.IsStatic && (symbol is IFieldSymbol || symbol is IPropertySymbol))
                return OperandText(Expression(on)) + "." + Word(symbol.Name);
            if (model.GetTypeInfo(on).Type is INamedTypeSymbol asset && IsAsset(asset) && !symbol.IsStatic && (symbol is IFieldSymbol || symbol is IPropertySymbol))
                return AssetReadOf(binding, symbol, asset, Expression(on));
            if (code != null && IsReference(model.GetTypeInfo(on).Type) && ReachedMember(binding, symbol) is string reached)
                return reached;
            // (a collider's Transform and its GameObject are the object it is on)
            if (code != null && IsAnyCollider(model.GetTypeInfo(on).Type) && IsUnityObject(owner) && symbol.Name is "transform" or "gameObject")
                return EntityText(on);
            if (code != null && IsReference(model.GetTypeInfo(on).Type) && HeldOf(on, code) is Held held)
            {
                if (IsIdentityBase(owner) && symbol.Name == "entity")
                    return EntityText(on);
                if (IsIdentityBase(owner) && symbol.Name == "owner")
                    return code.WorldName + (PreviousOf(on, code) ? ".GetPrevious<Owner>(" : ".Get<Owner>(") + EntityText(on) + ").player";
                if (IsIdentityBase(owner) && symbol.Name == "isOwner")
                    return IsOwnerRefused(binding);
                if (IsIdentity(owner) && (symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic)
                {
                    // A property a class under overrides is the entity's class's (Identity.Inherit), and a field of a class
                    // above is that class's component's
                    if (InheritedProperty(binding, symbol, on, held) is string picked)
                        return picked;
                    var of = Rebase(held, owner, code) ?? NotOnRow(binding, held, owner);
                    // The read is behind the `?.`: where it is, is the binding
                    string component = held.Kind == Hold.Reference ? ReferenceComponent(of, binding)
                        // The code's own entity's, asked for where it's written: read through the World
                        : held.Kind == Hold.Own && held.Bound == null ? code.WorldName + ".Get<" + ComponentName(of.Type) + ">(" + OwnEntity(binding) + ")"
                        : ComponentText(of, on);
                    return IdentityField(binding, symbol, component);
                }
                if (IsUnityObject(owner))
                    return RefuseAt(binding, "PCS0510", $"`{owner.Name}.{symbol.Name}` is a {(IsGodotHost ? "Godot" : "Unity")} API and isn't available in simulated code. {PlainInstead}");
            }
            // One of Unity's structs that may be missing (`aim?.magnitude`): the member as it is of one that is there
            if (IsNullable(model.GetTypeInfo(on).Type) && !symbol.IsStatic && symbol is IPropertySymbol && (IsUnity(owner) || IsMathematics(owner)))
                return UnityMember(binding, symbol, ThereText(on));
            // A value that may be missing, and a field of the value it is where it is one
            if (IsNullable(model.GetTypeInfo(on).Type) && !symbol.IsStatic && (symbol is IFieldSymbol
                || symbol is IPropertySymbol && owner.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(owner)))
                return ThereText(on) + "." + symbol.Name;
            Report(binding, "PCS0132", $"`?.{symbol.Name}` isn't supported here. Check first with `if ({on} != null)`, then read `{on}{(IsNullable(model.GetTypeInfo(on).Type) ? ".Value" : "")}.{symbol.Name}`.");
            return "default";
        }

        // A member of the entity a reference names that isn't the class's own: its Transform's (`muzzle?.position`), its
        // object, its body's or its wheel's (`target?.mass`), and the rest `IdentityMember` has. Null for any other.
        string ReachedMember(MemberBindingExpressionSyntax binding, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (symbol.IsStatic || !(symbol is IFieldSymbol || symbol is IPropertySymbol))
                return null;
            if (IsUnity(owner) && owner.Name == "Transform")
                return TransformProperty(binding, symbol);
            // Its Transform or its GameObject as a value is the entity
            if (IsUnityObject(owner) && (symbol.Name == "transform" || symbol.Name == "gameObject"))
                return EntityText(binding);
            return AnimatorProperty(binding, symbol) ?? ControllerProperty(binding, symbol) ?? WheelProperty(binding, symbol) ?? CarProperty(binding, symbol) ?? AgentProperty(binding, symbol)
                ?? (IsKeptBody(owner) ? Rigidbody2DProperty(binding, symbol) ?? RigidbodyProperty(binding, symbol) : null)
                ?? LayerProperty(binding, symbol) ?? ActiveProperty(binding, symbol) ?? ChunksMember(binding, symbol) ?? GameObjectRefusal(binding, symbol);
        }

        // ---- A `?.` where it is written ----

        string ConditionalAccess(ConditionalAccessExpressionSyntax maybe)
        {
            if (ConditionalCall(maybe) is string asked)
                return asked;
            var on = maybe.Expression;
            if (NoneTag(model.GetTypeInfo(on).Type) != null && MaybeAccess(maybe) is Maybe one)
            {
                if (AsStatement(maybe))
                    return "if (" + one.There + ") " + one.Read;
                if (NoneTag(model.GetTypeInfo(maybe).Type) != null)
                    return "(" + one.There + " ? " + one.Read + " : default)";
            }
            var named = model.GetSymbolInfo(on).Symbol;
            var type = model.GetTypeInfo(on).Type;
            if (named is IEventSymbol || type?.TypeKind == TypeKind.Delegate)
            {
                string name = named?.Name ?? "Changed", kind = named is IEventSymbol ? "a C# event" : "a delegate";
                Report(maybe.OperatorToken, "PCS0132", $"`{on}` is {kind}, which simulated code can't call. Declare `public struct {name} : IEvent`, send it with `{EntityWord}.Send(new {name} {{ ... }})`, and listen with `[On<{name}>] void On{name}({name} e)`.");
                return "default";
            }
            // A reference read through another is the entity that is none where the first names nothing
            if ((IsReference(model.GetTypeInfo(maybe).Type) || HasPrefabs && IsPrefabValue(maybe, model)) && MaybeAccess(maybe) is Maybe other)
                return other.There == null ? other.Read : "(" + other.There + " ? " + other.Read + " : default)";
            // A method called for a component the code's own entity may lack: the test is one a method has at its top
            if (code != null && ComponentValue(on, code) is Presence own && First(maybe.WhenNotNull) is MemberBindingExpressionSyntax called
                && model.GetSymbolInfo(called).Symbol is IMethodSymbol method)
            {
                // A write through a local that may be missing is said where the local is declared (PCS0511)
                if (own.Variable != null && code.Lookups.TryGetValue(own.Variable, out var looked) && looked.Refused != null)
                    return "default";
                string component = own.Type.Name, local = own.Variable?.Name ?? char.ToLowerInvariant(component[0]) + component.Substring(1);
                Report(maybe.OperatorToken, "PCS0132", $"`?.` can't call `{method.Name}` on a component. Use `if (TryGetComponent(out {component} {local})) {local}.{method.Name}(...);`.");
                return "default";
            }
            // A statement that goes further than `x?.Method(...);`
            if (AsStatement(maybe) && IsReference(type))
            {
                Report(maybe.OperatorToken, "PCS0132", $"`?.` isn't supported in this statement. Use `if ({on} != null) ...` and replace `?.` with `.`.");
                return "default";
            }
            // A method of a value that may be missing: only a field of one is read through `?.`
            if (IsNullable(type) && First(maybe.WhenNotNull) is MemberBindingExpressionSyntax of && model.GetSymbolInfo(of).Symbol is IMethodSymbol asks)
            {
                Report(maybe.OperatorToken, "PCS0132", $"`?.{asks.Name}(...)` isn't supported on a `T?`. Use `if ({on} != null)`, then call `{on}.Value.{asks.Name}(...)`.");
                return "default";
            }
            // Its value where nothing takes it at once (an argument, `is int found`): kept before the statement
            if (IsNullable(model.GetTypeInfo(maybe).Type) && KeptFirst(maybe) is string kept)
                return kept;
            if (HasPrefabs && IsPrefabValue(on, model))
            {
                Report(maybe.OperatorToken, "PCS0132", $"`?.` isn't supported on a scene. Use `if ({Short(on)} != null)`, then `{Short(on)}.` in it.");
                return "default";
            }
            if (IsAsset(type) && !Calm(on))
            {
                Report(maybe.OperatorToken, "PCS0132", $"Store `{on}` in a local first: `var {Lower(type.Name)} = {on};`, then use `{Lower(type.Name)}?.` here.");
                return "default";
            }
            if (AskedInterfaceAdvice(on, model) is string face)
                return RefuseAt(on, "PCS0504", face);
            Report(maybe.OperatorToken, "PCS0132", IsAsset(type) || IsReference(type) && Named(on)?.There != null
                ? "This `?.` may give no value. Add a default (`target?.health ?? 0`), store it (`int? health = target?.health;`), or check `if (target != null)` first."
                : IsNullable(type)
                    ? "This `?.` may give no value. Add a default (`aim?.x ?? 0`), store it (`float? x = aim?.x;`), or check `if (aim != null)` and read `aim.Value.x`."
                    : "This value is never `null` in simulated code, so `?.` isn't needed. Use `.`.");
            return "default";
        }

        // ---- `x ?? y` ----

        // `target?.health ?? 0` and `target ?? other`: the value where there is one, the other where there isn't.
        // Null for a `T?`'s own `??`, which is Purr's.
        string Coalesce(BinaryExpressionSyntax b)
        {
            var left = Strip(b.Left);
            // `(int?)age ?? 0`: what's before the `??` is always there, and C# never works the rest out
            if (left is CastExpressionSyntax given && IsNullable(model.GetTypeInfo(given).Type) && model.GetTypeInfo(given.Expression).Type is ITypeSymbol always && !IsNullable(always))
            {
                LeftOut(b.Right, "what's before the `??` is always there");
                return Expression(left);
            }
            // `Enum.GetName(typeof(Kind), kind) ?? "none"`: a number with no name gives no text (Lowerer.Enums.cs)
            if (left is InvocationExpressionSyntax asked && model.GetSymbolInfo(asked).Symbol is IMethodSymbol { Name: "GetName", ContainingType: { SpecialType: SpecialType.System_Enum } })
            {
                if (model.GetConstantValue(b.Right) is { HasValue: true, Value: "" })
                    return Expression(left);
                if (Calm(b.Right))
                    return Use("TextOr", "// The text, or the other where it is empty.\nstring TextOr(string text, string other) { return text.length > 0 ? text : other; }\n") + "(" + Expression(left) + ", " + Expression(b.Right) + ")";
                return RefuseAt(b.Right, "PCS0552", $"Store `{Short(b.Right)}` in a local before this line.");
            }
            if (left is ConditionalAccessExpressionSyntax access)
            {
                var maybe = NamedAfter(access);
                if (maybe == null)
                    return null;
                // `target?.aim ?? 0f`, `aim` a `float?`: the member is asked for too
                var last = LastAsked(access).WhenNotNull;
                if (maybe.Read != "default" && IsNullable(model.GetTypeInfo(last).Type))
                {
                    if (!Calm(last))
                        return RefuseAt(left, "PCS0132", $"Store `{left}` in a local before this line, then use the local.");
                    string its = maybe.Read + " != null";
                    maybe = new Maybe { There = maybe.There == null ? its : maybe.There + " && " + its, Read = maybe.Read + "!" };
                }
                return maybe.There == null ? maybe.Read : "(" + maybe.There + " ? " + maybe.Read + " : " + Arm(b.Right) + ")";
            }
            if (IsLifted(left))
            {
                var maybe = MaybeOf(left);
                if (maybe == null)
                    return null;
                return maybe.There == null ? "(" + maybe.Read + ")" : "(" + maybe.There + " ? " + maybe.Read + " : " + Expression(b.Right) + ")";
            }
            // Text is never null in the match: one with no value is empty, as what `FirstOrDefault()` finds none of is
            if (IsText(model.GetTypeInfo(left).Type))
            {
                if (model.GetConstantValue(b.Right) is { HasValue: true, Value: "" }
                    || model.GetSymbolInfo(Strip(b.Right)).Symbol is IFieldSymbol { Name: "Empty", ContainingType: { SpecialType: SpecialType.System_String } })
                    return Expression(left);
                return RefuseAt(b, "PCS0103", $"Text is never `null` in simulated code: with no value it is empty. {(Calm(left) && IsPlace(left) ? $"Use `{left}.Length > 0 ? {left} : {Short(b.Right)}`" : $"Store `{Short(left)}` in a local, then use its `Length`: `found.Length > 0 ? found : {Short(b.Right)}`")}.");
            }
            // Nor is a list, a map, a set or an array, which starts empty
            if (model.GetTypeInfo(left).Type is ITypeSymbol kept && IsShared(kept))
            {
                string kind = CollectionKind(kept), size = kept is IArrayTypeSymbol ? "Length" : "Count";
                return RefuseAt(b, "PCS0103", $"{(kind == "array" ? "An" : "A")} {kind} is never `null` in simulated code: it starts empty. "
                    + (Calm(left) && IsPlace(left) ? $"Use `{left}.{size} > 0 ? {left} : {Short(b.Right)}`." : $"Store `{Short(left)}` in a local, then use its `{size}`: `found.{size} > 0 ? found : {Short(b.Right)}`."));
            }
            // An object, or another where there is none (Lowerer.Nulls.cs)
            if (NamedObject(left) is Maybe held)
                return "(" + held.There + " ? " + held.Read + " : " + Arm(b.Right) + ")";
            // An asset, or another where it's none
            if (IsAsset(model.GetTypeInfo(left).Type))
            {
                if (!Calm(left))
                    return RefuseAt(left, "PCS0132", $"Store `{left}` in a local first: `var found = {left};`, then write `found ?? {Short(b.Right)}`.");
                string asset = OperandText(Expression(left));
                return "(" + asset + " != default ? " + asset + " : " + Arm(b.Right) + ")";
            }
            if (code == null || !IsReference(model.GetTypeInfo(left).Type) || !(Named(left) is Maybe named))
                return null;
            if (named.Read != null)
                return named.Read;
            string entity = ObjectEntity(left) ?? EntityText(left);
            return named.There == null ? entity : "(" + named.There + " ? " + Arm(left, entity) + " : " + Arm(b.Right, ObjectEntity(b.Right)) + ")";
        }

        // `null` where text goes, which is said with what to write: text is never null in the match, and Unity shows a
        // field that has none as empty, so nothing could tell the two apart. False where it isn't text's.
        bool TextNull(LiteralExpressionSyntax none)
        {
            SyntaxNode at = none;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is PostfixUnaryExpressionSyntax || at.Parent is CastExpressionSyntax)
                at = at.Parent;
            var info = model.GetTypeInfo(none);
            if (at.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)))
            {
                var text = b.Left == at ? b.Right : b.Left;
                if (!IsText(model.GetTypeInfo(text).Type))
                    return false;
                TextNever(b, text, b.IsKind(SyntaxKind.NotEqualsExpression));
                return true;
            }
            if (!IsText(ConvertedTo(info) ?? info.Type))
                return false;
            RefuseAt(none, "PCS0103", at.Parent is PatternSyntax || at.Parent is SwitchLabelSyntax
                ? "Text is never `null` in simulated code: with no value it is empty. Test for `\"\"` instead."
                : "Text is never `null` in simulated code. Use `\"\"` for no text.");
            return true;
        }

        // `n == null` of a number, a bool or a vector, which C# takes and answers "no": said with what to write. False for others.
        bool NumberNull(LiteralExpressionSyntax none)
        {
            if (!(none.Parent is BinaryExpressionSyntax b) || !b.IsKind(SyntaxKind.EqualsExpression) && !b.IsKind(SyntaxKind.NotEqualsExpression))
                return false;
            var other = Strip(b.Left == none ? b.Right : b.Left);
            var type = model.GetTypeInfo(other).Type;
            if (type == null || !type.IsValueType || IsNullable(type) || type.SpecialType == SpecialType.None && type.TypeKind != TypeKind.Enum && !(type is INamedTypeSymbol named && (InUnity(named) || IsGodot(named))) || other is ConditionalAccessExpressionSyntax)
                return false;
            RefuseAt(b, "PCS0103", $"`{Short(other)}` is {An(Describe(type))}, which is never `null`. To allow no value, make it {An(Describe(type) + "?")}.");
            return true;
        }

        string TextNever(SyntaxNode at, ExpressionSyntax text, bool present) =>
            RefuseAt(at, "PCS0103", $"Text is never `null` in simulated code: with no value it is empty. Use `{(present ? "!" : "")}string.IsNullOrEmpty({Short(Strip(text))})`.");

        // `target ??= other;`: set where the reference names nothing (a `T?`: where it has none). A statement in
        // Purr, so as a value it is refused.
        string CoalesceAssignment(AssignmentExpressionSyntax a)
        {
            var type = model.GetTypeInfo(a.Left).Type;
            // A field the class keeps its own body in is set in a statement of its own (Unity.Physics.Kept)
            if (KeptBodyAssigned(a) is string own)
                return own;
            // A Godot scene's name is a value that may be none (Godot.Prefabs)
            bool reference = IsReference(type), scene = IsGodotHost && IsPrefabValue(a.Left, model), asset = IsAsset(type), made = NoneTag(type) != null;
            if (!reference && !scene && !asset && !made && !IsNullable(type))
            {
                Report(a.OperatorToken, "PCS0103", $"`{a.Left}` is never `null` in simulated code. {(IsShared(type) ? $"The {CollectionKind(type)} starts empty, so remove this line." : "Remove this line, or store a `bool` for whether it was set.")}");
                return "default";
            }
            if (!AsStatement(a) && made && IsPlace(a.Left) && Calm(a.Left))
                return ValueOf(new List<string> { "if (" + NamedObject(a.Left).Missing + ") " + Expression(a.Left) + " = " + Expression(a.Right) + ";" }, Expression(a.Left));
            if (!AsStatement(a) || !IsPlace(a.Left))
            {
                Report(a.OperatorToken, "PCS0132", $"`??=` must be its own statement: write `{a.Left} ??= ...;` on its own line, then read `{a.Left}`.");
                return "default";
            }
            // (a call that gives data, which a local would copy: any other is kept by CoalesceStatement)
            if (!Calm(a.Left))
            {
                Report(a.OperatorToken, "PCS0132", $"`??=` reads `{a.Left}` and then sets it, and working out where that is does something each time. Write `{FoundFrom(a.Left)}` on a line before, in a local, and use the local here.");
                return "default";
            }
            string missing = made ? NamedObject(a.Left).Missing : scene ? PrefabText(a.Left) + " == default" : asset ? Expression(a.Left) + " == default" : reference ? (Named(a.Left) is Maybe named ? named.There == null ? "false" : named.Missing : null) : Expression(a.Left) + " == null";
            if (missing == null)
            {
                Report(a.OperatorToken, "PCS0132", $"`??=` isn't supported on `{a.Left}`. Use `if ({a.Left} == null)`.");
                return "default";
            }
            string target = Expression(a.Left);
            // A reference a static keeps is typed (Identity.Statics)
            return "if (" + missing + ") " + target + " = " + (statics.Count > 0 ? StaticReferenceValue(a.Left, Expression(a.Right)) : Expression(a.Right));
        }

        // `lanes[Next()] ??= first;`, `Nearest().Target ??= other;`: C# works out once where the value goes, from the left, and
        // both the test and what sets it are of that place. So what finds it is kept in locals first, where that does something
        bool CoalesceStatement(ExpressionSyntax e, int depth)
        {
            if (!(e is AssignmentExpressionSyntax a) || !a.IsKind(SyntaxKind.CoalesceAssignmentExpression) || !AsStatement(a) || !IsPlace(a.Left) || Calm(a.Left))
                return false;
            var finds = FoundBy(a.Left).ToList();
            var kept = new List<ExpressionSyntax>();
            for (int i = 0; i < finds.Count; i++)
            {
                var find = finds[i];
                // (what only reads is kept where something after it may change what it reads)
                if (Calm(find) && (finds.Skip(i + 1).All(Calm) || IsSteady(find) || model.GetSymbolInfo(Strip(find)).Symbol is ILocalSymbol or IParameterSymbol { RefKind: RefKind.None }))
                    continue;
                bool of = !(find.Parent is ArgumentSyntax);
                string name = FormLocal(find, of ? "found" : "at");
                LineOf(depth, find, () => "var " + name + " = " + (of ? EntityText(find) : Expression(find)) + ";");
                kept.Add(find);
                chainKept[find] = name;
                foundOnce.Add(find);
            }
            if (kept.Count == 0)
                return false;
            ExpressionStatement(e, depth);
            foreach (var find in kept)
            {
                chainKept.Remove(find);
                foundOnce.Remove(find);
            }
            return true;
        }

        // What a `??=` has kept of its place, while it is written
        readonly HashSet<ExpressionSyntax> foundOnce = new HashSet<ExpressionSyntax>();

        // What finds a place, in the order C# works it out: the object each part is read from, where that is a reference, and
        // each index
        IEnumerable<ExpressionSyntax> FoundBy(ExpressionSyntax place)
        {
            switch (Strip(place))
            {
                case MemberAccessExpressionSyntax m when !(m.Expression is ThisExpressionSyntax || m.Expression is BaseExpressionSyntax) && !(model.GetSymbolInfo(m.Expression).Symbol is INamedTypeSymbol or INamespaceSymbol):
                    if (IsReference(model.GetTypeInfo(m.Expression).Type))
                        yield return Strip(m.Expression);
                    else
                        foreach (var find in FoundBy(m.Expression))
                            yield return find;
                    break;
                case ElementAccessExpressionSyntax element:
                    foreach (var find in FoundBy(element.Expression))
                        yield return find;
                    foreach (var argument in element.ArgumentList.Arguments)
                        yield return argument.Expression;
                    break;
            }
        }

        // Whether an expression is a statement of its own: its value goes nowhere.
        bool AsStatement(ExpressionSyntax e) =>
            e.Parent is ExpressionStatementSyntax
            || e.Parent is ArrowExpressionClauseSyntax arrow && arrow.Parent is BaseMethodDeclarationSyntax method && model.GetDeclaredSymbol(method) is IMethodSymbol declared && declared.ReturnsVoid;

        // ---- Comparisons ----

        // A comparison with what may be missing, as C# has it: with `null` it asks whether there is a value; with a
        // value, `==` is true where both are there and equal (or neither is there), `!=` the reverse, and `<`, `>`,
        // `<=`, `>=` are false where either is missing. Null for any other comparison.
        string Compared(BinaryExpressionSyntax b)
        {
            bool equal = b.IsKind(SyntaxKind.EqualsExpression), unequal = b.IsKind(SyntaxKind.NotEqualsExpression);
            if (!equal && !unequal && !b.IsKind(SyntaxKind.LessThanExpression) && !b.IsKind(SyntaxKind.LessThanOrEqualExpression)
                && !b.IsKind(SyntaxKind.GreaterThanExpression) && !b.IsKind(SyntaxKind.GreaterThanOrEqualExpression))
                return null;
            if (lifting.Contains(b))
                return null;
            ExpressionSyntax l = Strip(b.Left), r = Strip(b.Right);
            // (`other?.prefab`: a prefab that may be none, as any other: Identity.Prefabs)
            if (HasPrefabs && (IsPrefabValue(l, model) || IsPrefabValue(r, model)))
                return null;
            if ((equal || unequal) && IsNull(l) != IsNull(r))
            {
                var side = IsNull(r) ? l : r;
                if (side is ConditionalAccessExpressionSyntax || IsLifted(side))
                    return (side is ConditionalAccessExpressionSyntax asked ? AskedAlone(asked) : MaybeOf(side)) is Maybe one ? one.There == null ? (unequal ? "true" : "false") : unequal ? one.There : one.Missing : null;
                // A `T?` against null is Purr's own test, whatever `==` its type has
                return IsNullable(model.GetTypeInfo(side).Type) ? Expression(side) + (equal ? " == null" : " != null") : null;
            }
            // Two objects, of which a `?.` may give none: whether they are one (Equality)
            if ((equal || unequal) && IsObject(l) && IsObject(r))
                return null;
            // ...of two of the game's classes, where none is none: `row?.spare == gem`
            if ((equal || unequal) && NoneTag(model.GetTypeInfo(l).Type) != null && NoneTag(model.GetTypeInfo(r).Type) != null && !(model.GetSymbolInfo(b).Symbol is IMethodSymbol { MethodKind: MethodKind.UserDefinedOperator }))
                return null;
            bool leftMaybe = l is ConditionalAccessExpressionSyntax || IsNullable(model.GetTypeInfo(l).Type);
            bool rightMaybe = r is ConditionalAccessExpressionSyntax || IsNullable(model.GetTypeInfo(r).Type);
            if (!leftMaybe && !rightMaybe)
                return null;
            // A place read twice (tested, then read), and nothing that changes or rolls: where the test says the
            // values aren't compared, C# would still have worked both out
            foreach (var side in new[] { (At: l, Maybe: leftMaybe), (At: r, Maybe: rightMaybe) })
            {
                if (side.At is ConditionalAccessExpressionSyntax || IsLifted(side.At) ? leftMaybe && rightMaybe && !Calm(side.At) : side.Maybe ? !IsPlace(side.At) || !Calm(side.At) : !Calm(side.At))
                {
                    Report(side.At, "PCS0132", $"Store `{side.At}` in a local before this line, then compare the local.");
                    return "default";
                }
            }
            Maybe left = leftMaybe ? MaybeOperand(l) : null, right = rightMaybe ? MaybeOperand(r) : null;
            if (leftMaybe && left == null || rightMaybe && right == null)
                return null;
            string lt = left?.There, rt = right?.There;
            string values = model.GetSymbolInfo(b).Symbol is IMethodSymbol { MethodKind: MethodKind.UserDefinedOperator } ? ByOperator(b, left, right)
                : (left != null ? left.Read : Expression(b.Left)) + " " + b.OperatorToken.Text + " " + (right != null ? right.Read : Expression(b.Right));
            if (lt == null && rt == null)
                return values;
            if (equal)
                return lt != null && rt != null ? "(" + lt + " ? " + rt + " && " + values + " : " + right.Missing + ")" : "(" + (lt ?? rt) + " && " + values + ")";
            if (unequal)
                return lt != null && rt != null ? "(" + lt + " ? " + right.Missing + " || " + values + " : " + rt + ")" : "(" + (left?.Missing ?? right.Missing) + " || " + values + ")";
            return "(" + (lt != null ? lt + " && " : "") + (rt != null ? rt + " && " : "") + values + ")";
        }

        bool IsObject(ExpressionSyntax e) => model.GetTypeInfo(e).Type is ITypeSymbol type && (IsReference(type) || IsAnyCollider(type));

        // A comparison by the operator of its type (a Vector3's `==`), where both sides are there
        string ByOperator(BinaryExpressionSyntax b, Maybe left, Maybe right)
        {
            var sides = new[] { (At: b.Left, Value: left), (At: b.Right, Value: right) }.Where(side => side.Value != null).ToList();
            foreach (var side in sides)
                valued[side.At] = side.Value.Read;
            lifting.Add(b);
            try
            {
                return Expression(b);
            }
            finally
            {
                foreach (var side in sides)
                    valued.Remove(side.At);
                lifting.Remove(b);
            }
        }

        // One side of a comparison that may be missing: a `?.`, or a `T?` where it is kept.
        Maybe MaybeOperand(ExpressionSyntax e)
        {
            if (e is ConditionalAccessExpressionSyntax access)
                return MaybeAccess(access);
            if (IsLifted(e))
                return MaybeOf(e);
            return Kept(e);
        }

        // A `T?` where it is kept: tested, then read.
        Maybe Kept(ExpressionSyntax e)
        {
            string place = Expression(e);
            // (one in which a name is made can't be written twice: OnceRead)
            if (place.IndexOf(", out ", StringComparison.Ordinal) >= 0)
            {
                string found = FormLocal(e, "found"), test = Use("UnityValued", "// A value that may be none: whether there is one, and which.\nbool UnityValued<T>(T? value, out T found)\n{\n    found = value ?? default;\n    return value != null;\n}\n") + "(" + place + ", out var " + found + ")";
                code?.Taken.Add(found);
                return new Maybe { There = test, Missing = "!" + test, Read = found, Named = true };
            }
            return new Maybe { There = place + " != null", Missing = place + " == null", Read = place + "!" };
        }

        // ---- What may be missing, worked on: `target?.hp + 1`, `-best`, `(aim?.x + 1) * 2` ----

        // What a `?.` or a `T?` is read as while the arithmetic it is in is written for where all of it is there
        readonly Dictionary<ExpressionSyntax, string> valued = new Dictionary<ExpressionSyntax, string>();
        // The arithmetic that is being written so
        readonly HashSet<ExpressionSyntax> lifting = new HashSet<ExpressionSyntax>();
        // The lines the statement being written puts before itself: null where it can put none (a loop's test, an
        // `else if`'s)
        List<string> keptFirst;
        // ...and what of the statement is being written
        SyntaxNode keptIn;

        // C#'s arithmetic on what may be missing, which is missing where either side is.
        bool IsLifted(ExpressionSyntax e) =>
            (e.IsKind(SyntaxKind.AddExpression) || e.IsKind(SyntaxKind.SubtractExpression) || e.IsKind(SyntaxKind.MultiplyExpression) || e.IsKind(SyntaxKind.DivideExpression)
                || e.IsKind(SyntaxKind.ModuloExpression) || e.IsKind(SyntaxKind.UnaryMinusExpression) || e.IsKind(SyntaxKind.UnaryPlusExpression))
            && !lifting.Contains(e) && IsNullable(model.GetTypeInfo(e).Type);

        // What may be missing, with its test and its value apart: a `?.`, a `T?` where it is kept, and arithmetic
        // on those, which is there where each of them is. Null where it is none of these; its `Read` is "default"
        // with no test where a part of it was refused, which is said.
        Maybe MaybeOf(ExpressionSyntax e)
        {
            var whole = Strip(e);
            if (whole is ConditionalAccessExpressionSyntax access)
                return MaybeAccess(access);
            if (!IsLifted(whole))
                return IsNullable(model.GetTypeInfo(whole).Type) && IsPlace(whole) && Calm(whole) ? Kept(whole) : null;
            var parts = new List<KeyValuePair<ExpressionSyntax, Maybe>>();
            var within = new List<ExpressionSyntax>();
            bool said = false;
            if (!Parts(whole, parts, within, ref said))
                return said ? new Maybe { Read = "default" } : null;
            foreach (var part in parts)
                valued[part.Key] = part.Value.Read;
            lifting.UnionWith(within);
            string read;
            try
            {
                read = Expression(whole);
            }
            finally
            {
                foreach (var part in parts)
                    valued.Remove(part.Key);
                lifting.ExceptWith(within);
            }
            var tests = parts.Where(p => p.Value.There != null).Select(p => p.Value.There).Distinct().ToList();
            if (tests.Count == 0)
                return new Maybe { Read = read };
            string there = string.Join(" && ", tests);
            return new Maybe { There = there, Missing = tests.Count == 1 ? parts.First(p => p.Value.There != null).Value.Missing : "!(" + there + ")", Read = read };
        }

        // The parts of arithmetic that may be missing, each with its test. False where one is nothing the simulation
        // has a place for; `said` where that was reported here: what stands beside a part C# works out whether or
        // not the part is there, and the simulation only where it is.
        bool Parts(ExpressionSyntax lifted, List<KeyValuePair<ExpressionSyntax, Maybe>> parts, List<ExpressionSyntax> within, ref bool said)
        {
            within.Add(lifted);
            var sides = lifted is BinaryExpressionSyntax b ? new[] { b.Left, b.Right } : new[] { ((PrefixUnaryExpressionSyntax)lifted).Operand };
            foreach (var side in sides)
            {
                var at = Strip(side);
                if (!(at is ConditionalAccessExpressionSyntax) && !IsNullable(model.GetTypeInfo(at).Type))
                {
                    if (Calm(at))
                        continue;
                    Report(at, "PCS0132", $"Store `{at}` in a local before this line, then use the local.");
                    said = true;
                    return false;
                }
                if (IsLifted(at))
                {
                    if (!Parts(at, parts, within, ref said))
                        return false;
                    continue;
                }
                var value = at is ConditionalAccessExpressionSyntax access ? MaybeAccess(access) : IsPlace(at) && Calm(at) ? Kept(at) : null;
                if (value == null)
                    return false;
                if (value.There == null && value.Read == "default")
                {
                    said = true;
                    return false;
                }
                parts.Add(new KeyValuePair<ExpressionSyntax, Maybe>(at, value));
            }
            return true;
        }

        // What may be missing where no typed place takes it at once (an argument, `is int found`), kept as a person
        // would keep it: in a local of its own before the statement, which is named here. Only where the statement
        // can put lines before itself and only reads, so that what is read early is what would have been read; and
        // where it names nothing the statement itself declares. Null where it isn't kept (nothing is said).
        string KeptFirst(ExpressionSyntax e)
        {
            var type = model.GetTypeInfo(e).Type;
            bool lifted = !(e is ConditionalAccessExpressionSyntax);
            if (keptFirst == null || keptIn == null || !Calm(e) || !OnlyReads(keptIn)
                || e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => model.GetSymbolInfo(id).Symbol is ILocalSymbol local
                    && local.DeclaringSyntaxReferences.Any(r => r.SyntaxTree == keptIn.SyntaxTree && keptIn.Span.Contains(r.Span))))
                return lifted ? NoPlace(e) : null;
            var value = MaybeOf(e);
            if (value == null)
                return lifted ? NoPlace(e) : null;
            if (value.There == null)
                return value.Read;
            string name = Fresh(lifted ? "kept" : LastName(e) ?? "kept");
            code?.Taken.Add(name);
            keptFirst.Add("mut " + TypeName(type, e) + " " + name + " = null;");
            keptFirst.Add("if (" + value.There + ") " + name + " = " + value.Read + ";");
            return name;
        }

        string NoPlace(ExpressionSyntax e)
        {
            Report(e, "PCS0132", $"`{e}` may have no value. Add a default (`({e}) ?? 0`), or store it on the line before: `var kept = {e};`.");
            return "default";
        }

        // Whether working `e` out changes nothing and rolls nothing, so that it is the same worked out or not.
        bool Calm(SyntaxNode e)
        {
            // (what the line before a `??=` has worked out is a local's name here)
            foreach (var node in e.DescendantNodesAndSelf(at => foundOnce.Count == 0 || !(at is ExpressionSyntax one && foundOnce.Contains(one))))
            {
                if (foundOnce.Count > 0 && node is ExpressionSyntax kept && foundOnce.Contains(kept))
                    continue;
                switch (node)
                {
                    case AssignmentExpressionSyntax _:
                    case AwaitExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                        return false;
                    case InvocationExpressionSyntax call when !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsQuiet(method):
                        return false;
                    case MemberAccessExpressionSyntax member when model.GetSymbolInfo(member).Symbol is IPropertySymbol rolled && rolled.IsStatic && rolled.ContainingType.Name == "Random":
                        return false;
                }
            }
            return true;
        }

        // ---- What may be missing, kept as it is: statements ----

        // The value a statement keeps that may be missing, where Purr makes it with statements: a `?.` whose value
        // is a `T?`, or `test ? value : null`, declared (`int? hp = target?.hp;`), assigned to a place of the code's
        // own (`best = target?.hp;`) or returned. Null for any other statement.
        ExpressionSyntax MaybeSource(StatementSyntax s)
        {
            ExpressionSyntax value;
            switch (s)
            {
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count == 1 && d.Declaration.Variables[0].Initializer != null:
                    value = d.Declaration.Variables[0].Initializer.Value;
                    break;
                case ExpressionStatementSyntax e when e.Expression is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression):
                    if (!IsMaybeSource(a.Right) || !IsPlace(a.Left) || !Calm(a.Left) || code != null && WriteOf(a) != null)
                        return null;
                    return a.Right;
                case ReturnStatementSyntax r when r.Expression != null:
                    value = r.Expression;
                    break;
                default:
                    return null;
            }
            return IsMaybeSource(value) ? value : null;
        }

        // By its shape first: this is asked of every statement
        bool IsMaybeSource(ExpressionSyntax value)
        {
            var shape = Strip(value);
            if (!(shape is ConditionalAccessExpressionSyntax || IsLifted(shape) || shape is ConditionalExpressionSyntax choice && IsNull(choice.WhenTrue) != IsNull(choice.WhenFalse)))
                return false;
            var info = model.GetTypeInfo(value);
            return IsNullable(ConvertedTo(info) ?? info.Type);
        }

        Maybe MaybeValue(ExpressionSyntax source)
        {
            source = Strip(source);
            if (source is ConditionalAccessExpressionSyntax access)
                return MaybeAccess(access);
            if (IsLifted(source))
                return MaybeOf(source);
            var choice = (ConditionalExpressionSyntax)source;
            bool whenTrue = !IsNull(choice.WhenTrue);
            string test = Condition(choice.Condition);
            var value = Strip(whenTrue ? choice.WhenTrue : choice.WhenFalse);
            // `(int?)5` says the type C# needed, which the place it goes to says in Purr
            if (value is CastExpressionSyntax cast && IsNullable(model.GetTypeInfo(cast).Type))
                value = cast.Expression;
            return new Maybe { There = whenTrue ? test : "!(" + test + ")", Missing = whenTrue ? "!(" + test + ")" : test, Read = Expression(value) };
        }

        // `pick++;` of an `int? pick`: what it steps, null for any other statement. One of another entity's is that
        // entity's Edit, where it is refused with what to write (`StepsMaybe`).
        ExpressionSyntax MaybeStepped(StatementSyntax s) =>
            s is ExpressionStatementSyntax e && StepsMaybe(e.Expression, out var stepped) && !(e.Expression is AssignmentExpressionSyntax)
            && ((INamedTypeSymbol)model.GetTypeInfo(stepped).Type).TypeArguments[0].SpecialType
                is SpecialType.System_Int32 or SpecialType.System_Int64 or SpecialType.System_Single or SpecialType.System_Double
            && IsPlace(stepped) && Calm(stepped) && (code == null || WriteOf(e.Expression) == null) ? stepped : null;

        // `pick++`, `--pick`, `pick += 2` where `pick` may be missing: C# leaves a missing one missing. Purr steps only
        // a value that is there.
        bool StepsMaybe(ExpressionSyntax e, out ExpressionSyntax stepped)
        {
            stepped = e switch
            {
                PostfixUnaryExpressionSyntax post when post.IsKind(SyntaxKind.PostIncrementExpression) || post.IsKind(SyntaxKind.PostDecrementExpression) => post.Operand,
                PrefixUnaryExpressionSyntax pre when pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression) => pre.Operand,
                AssignmentExpressionSyntax set when !set.IsKind(SyntaxKind.SimpleAssignmentExpression) && !set.IsKind(SyntaxKind.CoalesceAssignmentExpression) => set.Left,
                _ => null,
            };
            return stepped != null && IsNullable(model.GetTypeInfo(stepped).Type);
        }

        string StepRefused(ExpressionSyntax e, ExpressionSyntax stepped)
        {
            string by = e is AssignmentExpressionSyntax set ? set.OperatorToken.Text.TrimEnd('=') + " " + set.Right
                : e.IsKind(SyntaxKind.PostIncrementExpression) || e.IsKind(SyntaxKind.PreIncrementExpression) ? "+ 1" : "- 1";
            Report(e, "PCS0132", $"`{stepped}` may have no value, so `{e}` can't change it in place. Write `{stepped} = {stepped} {by};` on its own line.");
            return "default";
        }

        // `test ? pick + 1 : 0`: a side that may be missing, which Purr's `? :` can't give. (`test ? pick : null` kept as
        // it is, is two statements: `MaybeValue`)
        string EitherRefused(ConditionalExpressionSyntax c)
        {
            if (IsNull(c.WhenTrue) || IsNull(c.WhenFalse))
                return null;
            foreach (var side in new[] { c.WhenTrue, c.WhenFalse })
            {
                var at = Strip(side);
                if (NamesNone(at) || !(at is ConditionalAccessExpressionSyntax) && !IsNullable(model.GetTypeInfo(at).Type)
                    || at is ConditionalAccessExpressionSyntax && !IsNullable(ConvertedTo(model.GetTypeInfo(at)) ?? model.GetTypeInfo(at).Type))
                    continue;
                Report(at, "PCS0132", $"`{at}` may have no value, which `? :` can't give in simulated code. Use `if` and `else` with an assignment in each, or read a value that is there: `best.Value` after `best.HasValue`, or `best ?? 0`.");
                return "default";
            }
            return null;
        }

        bool MaybeStatement(StatementSyntax s, int depth)
        {
            if (MaybeStepped(s) is ExpressionSyntax stepped)
            {
                string place = Expression(stepped);
                var step = ((ExpressionStatementSyntax)s).Expression;
                Line(depth, "if (" + place + " != null) " + place + " = " + place + "! "
                    + (step.IsKind(SyntaxKind.PostIncrementExpression) || step.IsKind(SyntaxKind.PreIncrementExpression) ? "+" : "-") + " 1;");
                return true;
            }
            var source = MaybeSource(s);
            if (source == null)
                return false;
            switch (s)
            {
                case LocalDeclarationStatementSyntax d:
                {
                    var v = d.Declaration.Variables[0];
                    if (!(model.GetDeclaredSymbol(v) is ILocalSymbol local) || !(MaybeValue(source) is Maybe value))
                        return false;
                    string type = TypeName(local.Type, d.Declaration.Type), name = v.Identifier.ValueText;
                    if (value.There == null)
                    {
                        Line(depth, (mutableLocals.Contains(local) ? "mut " : "") + type + " " + name + " = " + value.Read + ";");
                        return true;
                    }
                    Line(depth, "mut " + type + " " + name + " = null;");
                    Line(depth, "if (" + value.There + ") " + name + " = " + value.Read + ";");
                    return true;
                }
                case ExpressionStatementSyntax e:
                {
                    var a = (AssignmentExpressionSyntax)e.Expression;
                    string place = Expression(a.Left);
                    if (!(MaybeValue(source) is Maybe value))
                        return false;
                    if (value.There == null)
                    {
                        Line(depth, place + " = " + value.Read + ";");
                        return true;
                    }
                    Line(depth, "if (" + value.There + ") " + place + " = " + value.Read + ";");
                    Line(depth, "else " + place + " = null;");
                    return true;
                }
                case ReturnStatementSyntax r:
                    return MaybeReturn(r.Expression, depth);
            }
            return false;
        }

        // `return target?.hp;`: the value where there is one, and nothing after.
        bool MaybeReturn(ExpressionSyntax returned, int depth)
        {
            if (!IsMaybeSource(returned) || !(MaybeValue(returned) is Maybe value))
                return false;
            if (value.There == null)
            {
                Line(depth, "return " + value.Read + ";");
                return true;
            }
            Line(depth, "if (" + value.There + ") return " + value.Read + ";");
            Line(depth, "return null;");
            return true;
        }
    }
}
