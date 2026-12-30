// The match's animator in simulated code, the package's PurrAnimator, which has Unity's Animator's members: the code's
// own entity's animator, which purr baked from the object's PurrAnimator into the Animator package's Animated
// (packages/animator). `GetComponent<PurrAnimator>()`, a field that keeps it and a
// handed parameter are that Animated, handed to the method as a component is; its members are the package's calls,
// and what can't be is refused with why and what to write.
//
// - A parameter, a state and a layer are named by a constant (folded to Unity's Animator.StringToHash, the CRC-32 of
//   the name's UTF-8 bytes, which the bake gives each of them), by a hash (`int id`), or by text worked out while the
//   game runs, which is looked up by its name. Each constant name is a fact for the bake, which checks it against the
//   controllers of the prefabs the class is on (`"animator"`); each IEvent struct a clip's Function can name is one
//   too (`"clipEvents"`).
// - A method that sets or plays runs before the package's step, as Unity's Update runs before its Animator's; one that
//   only reads runs after it, so it reads this tick's play. One that says where it runs is left where it says.
// - `GetBoneTransform(bone).position`/`.rotation` is the bone's pose in the world: the entity's place applied to the
//   model's pose, worked out when asked.
// - Unity's own Animator is this machine's: a line of simulated code that reaches it is PCS0548 (Identity.Apart),
//   which names PurrAnimator too. StateMachineBehaviour is not built; OnAnimatorIK is not offered: a tick sets IK
//   goals with Unity's setters, which the match solves (ac2), and this machine's own IK, a [View]'s, isn't built.
// - Another object's (a field the Inspector or the code fills, `GetComponentInChildren<PurrAnimator>()`, a list of them,
//   what a search gives) is a reference to the entity that has it, an `Entity<Animator.Animated>`, read through the
//   World and changed in an Edit, as a PurrRigidbody the code keeps is (Unity.Physics.Kept). A bone's place, the root's
//   motion and an IK goal are of that entity's place in the world.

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
        const string AnimatorComponent = "Animator.Animated";

        // The package's PurrAnimator (unity/dev.purrnet.cheetah/Runtime/Api/PurrAnimator.cs)
        static bool IsPurrAnimator(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PurrAnimator" && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah");

        // Unity's own Animator, this machine's
        static bool IsUnityAnimator(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Animator" && IsUnity(n);

        // The package's Animated as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for a PurrAnimator
        static bool IsAnimated(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Animated" && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Animator";

        static bool IsStateInfo(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "AnimatorStateInfo" && (IsUnity(n) || NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah"));
        static bool IsTransitionInfo(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "AnimatorTransitionInfo" && (IsUnity(n) || NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah"));
        static bool IsHumanBodyBones(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "HumanBodyBones" && IsUnity(n);

        // Unity's Animator.StringToHash: the CRC-32 of the name's UTF-8 bytes, as the bake hashes the controller's names
        internal static int AnimatorHash(string name)
        {
            uint crc = 0xFFFFFFFFu;
            foreach (var b in Encoding.UTF8.GetBytes(name ?? ""))
            {
                crc ^= b;
                for (int k = 0; k < 8; k++)
                    crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
            }
            return unchecked((int)~crc);
        }

        // A hash as Purr writes an int
        static string HashText(int hash) => hash == int.MinValue ? "(-2147483647 - 1)" : hash.ToString(CultureInfo.InvariantCulture);

        // ---- The tables: every public member of PurrAnimator and of the infos, lowered or refused (AnimatorCoverage) ----

        // What only reads the animator: the rest of the mapped members set it or play it
        static readonly HashSet<string> AnimatorReads = new HashSet<string>(StringComparer.Ordinal)
        {
            "GetFloat", "GetBool", "GetInteger", "GetLayerName", "GetLayerIndex", "GetLayerWeight",
            "GetCurrentAnimatorStateInfo", "GetNextAnimatorStateInfo", "GetAnimatorTransitionInfo", "IsInTransition", "HasState",
            "GetBoneTransform", "isHuman", "isInitialized", "layerCount", "parameterCount", "deltaPosition", "deltaRotation",
            "speed", "applyRootMotion", "StringToHash",
        };

        static readonly HashSet<string> AnimatorMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "StringToHash", "GetFloat", "GetBool", "GetInteger", "SetFloat", "SetBool", "SetInteger", "SetTrigger", "ResetTrigger",
            "GetLayerName", "GetLayerIndex", "GetLayerWeight", "SetLayerWeight",
            "GetCurrentAnimatorStateInfo", "GetNextAnimatorStateInfo", "GetAnimatorTransitionInfo", "IsInTransition", "HasState",
            "GetBoneTransform", "Play", "PlayInFixedTime", "CrossFade", "CrossFadeInFixedTime", "Rebind",
            "applyRootMotion", "isHuman", "isInitialized", "speed", "layerCount", "parameterCount", "deltaPosition", "deltaRotation",
            "SetIKPosition", "SetIKPositionWeight", "SetIKRotation", "SetIKRotationWeight", "SetIKHintPosition", "SetIKHintPositionWeight",
            "SetLookAtPosition", "SetLookAtWeight",
        };

        // The IK setters, and those of them that take a place or a turn in the world, which
        // the goal is put into the object's space from
        static readonly HashSet<string> AnimatorIK = new HashSet<string>(StringComparer.Ordinal)
        {
            "SetIKPosition", "SetIKPositionWeight", "SetIKRotation", "SetIKRotationWeight", "SetIKHintPosition", "SetIKHintPositionWeight",
            "SetLookAtPosition", "SetLookAtWeight", LookAtHead,
        };

        // Which bone looks, by its name: Godot's PurrAnimator has it, whose skeletons aren't humanoids or not. Unity's
        // looks with a humanoid's head, and has none (so it isn't in AnimatorMapped, Unity's own)
        const string LookAtHead = "SetLookAtHead";

        static bool AnimatorHas(string name) => AnimatorMapped.Contains(name) || name == LookAtHead;

        static readonly HashSet<string> AnimatorIKPlaced = new HashSet<string>(StringComparer.Ordinal)
        {
            "SetIKPosition", "SetIKRotation", "SetIKHintPosition", "SetLookAtPosition",
        };

        static readonly Dictionary<string, string> AnimatorRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["runtimeAnimatorController"] = "can't change during a match. Set it in the Inspector, and add layers or sub-state machines for other states.",
            ["avatar"] = "can't change during a match. Set it in the Inspector.",
            ["hasRootMotion"] = "isn't supported in simulated code. Read this tick's root motion from `deltaPosition` and `deltaRotation`.",
        };

        static readonly HashSet<string> StateInfoMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "IsName", "IsTag", "fullPathHash", "nameHash", "shortNameHash", "normalizedTime", "length", "speed", "speedMultiplier", "tagHash", "loop",
        };

        static readonly HashSet<string> TransitionInfoMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "IsUserName", "userNameHash", "normalizedTime", "anyState",
        };

        const string TransitionNamed = "isn't supported in simulated code. Name the transition in the Inspector and use `IsUserName(\"...\")` or `userNameHash`.";
        const string TransitionUnit = "isn't supported in simulated code. Use `normalizedTime`.";

        static readonly Dictionary<string, string> TransitionInfoRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["IsName"] = TransitionNamed, ["nameHash"] = TransitionNamed, ["fullPathHash"] = TransitionNamed,
            ["duration"] = TransitionUnit, ["durationUnit"] = TransitionUnit,
        };

        // ---- The names code uses, for the bake (facts "animator") ----

        sealed class AnimatorName
        {
            public INamedTypeSymbol Class;
            public string Kind, Name, Type;
            public string On; // Whose animator it's asked of, where it isn't the class's own object's (AnimatorOf)
            public int Layer = -1;
            public SyntaxNode At;
        }

        readonly List<AnimatorName> animatorNames = new List<AnimatorName>();

        void AnimatorNamed(ExpressionSyntax receiver, SyntaxNode at, string kind, string name, string type, int layer)
        {
            string on = AnimatorOf(receiver, 0);
            var owner = code?.Identity ?? (at.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault() is TypeDeclarationSyntax declared ? model.GetDeclaredSymbol(declared) as INamedTypeSymbol : null);
            if (owner == null || animatorNames.Any(n => Same(n.Class, owner) && n.Kind == kind && n.Name == name && n.Type == type && n.Layer == layer && n.On == on))
                return;
            animatorNames.Add(new AnimatorName { Class = owner, Kind = kind, Name = name, Type = type, On = on, Layer = kind == "state" ? layer : -1, At = at });
        }

        // Whose animator a receiver is, for the bake to find the controller its names are held to: null for the code's
        // own object's, "field <name>" for the one the Inspector sets a field of the class to, "under" or "above" for
        // what GetComponentInChildren or GetComponentInParent of the own object finds, and "elsewhere" for one only the
        // running game knows, whose names some controller of the project has to have
        string AnimatorOf(ExpressionSyntax receiver, int depth)
        {
            receiver = receiver == null ? null : Strip(receiver);
            if (receiver == null || code == null || depth > 4)
                return "elsewhere";
            if (BoundOf(receiver, code) != null)
                return null;
            if (receiver is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
            {
                if (method.Name == "Previous")
                    return AnimatorOf(ReceiverOf(call), depth + 1);
                if (IsPurrAnimator(method.ContainingType))
                    return AnimatorOf(ReceiverOf(call), depth + 1);
                return AnimatorSearched(call, model) ?? "elsewhere";
            }
            var symbol = model.GetSymbolInfo(receiver).Symbol;
            if (symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared && declared.Initializer != null
                && !(declared.FirstAncestorOrSelf<MemberDeclarationSyntax>()?.DescendantNodes().OfType<AssignmentExpressionSyntax>().Any(a => Same(model.GetSymbolInfo(Strip(a.Left)).Symbol, local)) ?? true))
                return AnimatorOf(declared.Initializer.Value, depth + 1);
            if (HeldOf(receiver, code) is Held held && (held.Kind == Hold.Lookup || held.Kind == Hold.Own))
                return null;
            if (!(symbol is IFieldSymbol field) || field.IsStatic || code.Identity == null || !InheritsOrIs(code.Identity, field.ContainingType)
                || !(receiver is IdentifierNameSyntax || receiver is MemberAccessExpressionSyntax own && IsThisOrBase(own.Expression)))
                return "elsewhere";
            var given = AnimatorsGiven(field.OriginalDefinition);
            if (given.Count == 0)
                return Serialized(field, null) ? "field " + field.Name : "elsewhere";
            return !Serialized(field, null) && given[0] != null && given.All(g => g == given[0]) ? given[0] : "elsewhere";
        }

        // What each line of the game's that gives a field an animator gives it: what a search of the own object finds
        // ("under", "above"), or null for any other
        List<string> AnimatorsGiven(IFieldSymbol field)
        {
            var given = new List<string>();
            foreach (var declared in field.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>())
                if (declared.Initializer != null && !Strip(declared.Initializer.Value).IsKind(SyntaxKind.NullLiteralExpression))
                    given.Add(null);
            foreach (var m in GameTreesOf(field).Select(ModelOf))
                foreach (var name in m.Named(field.Name).OfType<IdentifierNameSyntax>())
                {
                    if (!Same(m.GetSymbolInfo(name).Symbol, field))
                        continue;
                    ExpressionSyntax place = name.Parent is MemberAccessExpressionSyntax through && through.Name == name ? through : (ExpressionSyntax)name;
                    var at = Up(place);
                    if (at is ArgumentSyntax argument && !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword))
                        given.Add(null);
                    else if (at is AssignmentExpressionSyntax set && Strip(set.Left) == place)
                    {
                        bool mine = place is IdentifierNameSyntax && !(place.Parent is AssignmentExpressionSyntax inner && inner.Parent is InitializerExpressionSyntax)
                                    || place is MemberAccessExpressionSyntax own && IsThisOrBase(own.Expression);
                        given.Add(mine && Strip(set.Right) is InvocationExpressionSyntax search ? AnimatorSearched(search, m) : null);
                    }
                }
            return given;
        }

        // `GetComponentInChildren<PurrAnimator>()` or `GetComponentInParent<PurrAnimator>()` of the code's own object;
        // null for any other
        string AnimatorSearched(InvocationExpressionSyntax call, CachedModel m)
        {
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.TypeArguments.Length != 1 || !IsPurrAnimator(method.TypeArguments[0]) || call.ArgumentList.Arguments.Count != 0)
                return null;
            for (var on = ReceiverOf(call); on != null && !IsThisOrBase(on); on = ReceiverOf(Strip(on)))
                if (!(m.GetSymbolInfo(Strip(on)).Symbol is IPropertySymbol p) || !IsUnity(p.ContainingType) || p.Name != "gameObject" && p.Name != "transform")
                    return null;
            return method.Name == "GetComponentInChildren" ? "under" : method.Name == "GetComponentInParent" ? "above" : null;
        }

        // The name a hash is of where the code says it: a constant, `StringToHash("Punch")`, or a static readonly field
        // given one (`static readonly int Punch = Animator.StringToHash("Punch");`); null for any other
        string HashedName(ExpressionSyntax e)
        {
            e = Strip(e);
            if (model.GetConstantValue(e) is { HasValue: true, Value: string constant })
                return constant;
            if (e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol hash && hash.Name == "StringToHash"
                && (IsPurrAnimator(hash.ContainingType) || IsUnityAnimator(hash.ContainingType)) && call.ArgumentList.Arguments.Count == 1)
                return model.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string named } ? named : null;
            if (model.GetSymbolInfo(e).Symbol is IFieldSymbol field && field.IsStatic && field.IsReadOnly
                && field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declarator && declarator.Initializer != null)
            {
                var init = Strip(declarator.Initializer.Value);
                if (init is InvocationExpressionSyntax given && ModelOf(given).GetSymbolInfo(given).Symbol is IMethodSymbol made && made.Name == "StringToHash"
                    && (IsPurrAnimator(made.ContainingType) || IsUnityAnimator(made.ContainingType)) && given.ArgumentList.Arguments.Count == 1
                    && ModelOf(given).GetConstantValue(given.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string kept })
                    return kept;
            }
            return null;
        }

        // A constant int the code says, or null
        int? ConstantInt(ExpressionSyntax e) => e != null && model.GetConstantValue(Strip(e)) is { HasValue: true, Value: int value } ? value : (int?)null;

        // The facts file's names, as the bake reads them
        string AnimatorFacts(Func<string, string> path)
        {
            if (animatorNames.Count == 0)
                return "";
            var json = new StringBuilder();
            json.Append(",\n  \"animator\": [");
            for (int i = 0; i < animatorNames.Count; i++)
            {
                var n = animatorNames[i];
                var span = n.At.GetLocation().GetLineSpan();
                json.Append(i == 0 ? "\n" : ",\n").Append("    { \"class\": ").Append(Json(MetadataName(n.Class))).Append(", \"kind\": ").Append(Json(n.Kind))
                    .Append(", \"name\": ").Append(Json(n.Name)).Append(", \"type\": ").Append(n.Type == null ? "null" : Json(n.Type))
                    .Append(", \"layer\": ").Append(n.Layer.ToString(CultureInfo.InvariantCulture)).Append(n.On == null ? "" : ", \"on\": " + Json(n.On))
                    .Append(", \"at\": ").Append(Json(path(span.Path) + ":" + (span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture))).Append(" }");
            }
            json.Append("\n  ]");
            return json.ToString();
        }

        // Each IEvent struct of the game's that a clip's event can name by its Function:
        // which of its fields takes the event's Float, Int and String, or why none can. One with at most one field of
        // each of float, int and string, and no other, can; so can one with none.
        string ClipEventFacts()
        {
            var events = new List<INamedTypeSymbol>();
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<StructDeclarationSyntax>())
                    if (m.GetDeclaredSymbol(declared) is INamedTypeSymbol type && IsEvent(type) && !events.Any(e => Same(e, type)))
                        events.Add(type);
            }
            if (events.Count == 0)
                return "";
            var json = new StringBuilder();
            json.Append(",\n  \"clipEvents\": [");
            for (int i = 0; i < events.Count; i++)
            {
                var type = events[i];
                json.Append(i == 0 ? "\n" : ",\n").Append("    { \"function\": ").Append(Json(type.Name)).Append(", \"type\": ").Append(Json(Qualified(type)));
                string floats = null, ints = null, strings = null, why = null;
                foreach (var field in type.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsConst))
                {
                    string name = field.AssociatedSymbol?.Name ?? field.Name;
                    switch (field.Type.SpecialType)
                    {
                        case SpecialType.System_Single when floats == null: floats = name; continue;
                        case SpecialType.System_Int32 when ints == null: ints = name; continue;
                        case SpecialType.System_String when strings == null: strings = name; continue;
                        case SpecialType.System_Single:
                        case SpecialType.System_Int32:
                        case SpecialType.System_String:
                            string kind = field.Type.SpecialType == SpecialType.System_Single ? "float" : field.Type.SpecialType == SpecialType.System_Int32 ? "int" : "string";
                            string first = kind == "float" ? floats : kind == "int" ? ints : strings;
                            why ??= $"`{type.Name}` has two {kind} fields, `{first}` and `{name}`, but a clip event carries one {Capitalize(kind)}. Keep one and send the other in a second event.";
                            continue;
                    }
                    why ??= $"`{type.Name}.{name}` is {An(Describe(field.Type))}, but a clip event carries only a float, an int and a string. Use one of those, or send `{type.Name}` from code.";
                }
                if (why != null)
                    json.Append(", \"refused\": ").Append(Json(why));
                else
                    json.Append(", \"float\": ").Append(floats == null ? "null" : Json(floats)).Append(", \"int\": ").Append(ints == null ? "null" : Json(ints))
                        .Append(", \"string\": ").Append(strings == null ? "null" : Json(strings));
                json.Append(" }");
            }
            json.Append("\n  ]");
            return json.ToString();
        }

        // ---- The animator a PurrAnimator is ----

        string AnimatorRefusal(SyntaxNode at, string name, string why) =>
            RefuseAt(at, "PCS0533", $"`PurrAnimator.{name}` {why}");

        // The Animated a PurrAnimator is: the code's own entity's, which it is handed (a local of
        // `GetComponent<PurrAnimator>()`, the call itself, a field that keeps it, a parameter), or another's through a
        // reference, which `changes` changes; null, said, for any other
        string AnimatorOn(ExpressionSyntax receiver, SyntaxNode at, bool changes = false)
        {
            if (code != null && receiver != null && BoundOf(receiver, code) is Bound bound && IsPurrAnimator(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (!refused)
                RefuseAt(at, "PCS0533", receiver == null || code == null
                    ? "Use `GetComponent<PurrAnimator>()` in a method that runs for its entity."
                    : $"Simulated code can't use `{receiver}` here. Use `GetComponent<PurrAnimator>()` for this entity, or a reference for another, like a `public PurrAnimator` field or `GetComponentInChildren<PurrAnimator>()`.");
            return null;
        }

        // Whether a call sets or plays the animator it's called on, which through a reference is an Edit of its own (ChangesBody)
        static bool ChangesAnimator(IMethodSymbol method) =>
            IsPurrAnimator(method.ContainingType) && !method.IsStatic && AnimatorHas(method.Name) && !AnimatorReads.Contains(method.Name);

        // `anim.speed`, `anim.layerCount`, `anim.deltaPosition`: read, or set where it is the Animated's field. Null for
        // what isn't a PurrAnimator's.
        string AnimatorProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsPurrAnimator(symbol.ContainingType) || symbol.IsStatic)
                return null;
            string name = symbol.Name;
            if (AnimatorRefused.TryGetValue(name, out var why))
                return AnimatorRefusal(m, name, why);
            if (!AnimatorMapped.Contains(name))
                return AnimatorRefusal(m, name, "has no simulated version.");
            if (IsWritten(m) && name != "speed" && name != "applyRootMotion")
                return AnimatorRefusal(m, name, "is read-only.");
            string a = AnimatorOn(ReceiverOf(m), m, IsWritten(m));
            if (a == null)
                return "default";
            switch (name)
            {
                case "speed": return a + ".speed";
                case "applyRootMotion": return a + ".applyRootMotion";
                case "layerCount": return a + ".controller.layers.count";
                case "parameterCount": return a + ".controller.parameters.count";
                case "isInitialized": return "true";
                case "isHuman": return AnimatorIsHuman() + "(" + a + ".controller)";
                case "deltaPosition": return AnimatorMoved() + "(" + AnimatorWorld(m, ReceiverOf(m)) + ", " + a + ".rootPosition)";
                case "deltaRotation": return AnimatorTurned() + "(" + AnimatorWorld(m, ReceiverOf(m)) + ", " + a + ".rootRotation)";
            }
            return AnimatorRefusal(m, name, "has no simulated version.");
        }

        // The matrix in the world of the entity an animator is on: the code's own, or another's read through the World
        string AnimatorWorld(ExpressionSyntax at, ExpressionSyntax receiver)
        {
            if (BoundOf(receiver, code) != null)
                return OwnWorld(at);
            if (!(HeldOf(receiver, code) is Held held))
                return "default";
            if (held.Previous)
                return RefuseAt(at, "PCS0515", $"`{receiver}` is the animator from the start of the tick, which has no place in the world. Drop `.Previous()` for the current value.");
            return TheWorld(at) + ".LocalToWorld(" + EntityOf(held, receiver) + ")";
        }

        // The code's own entity's matrix in the world, as `transform.localToWorldMatrix` reads it (Identity.Places)
        string OwnWorld(ExpressionSyntax at)
        {
            var place = new Spot { Held = code.TransformName };
            return InWorld(place, at, "localToWorldMatrix", () => PlaceMatrix(place, at));
        }

        // A PurrAnimator's method, a static StringToHash (PurrAnimator's or Unity's Animator's), and an info's. Null for
        // any other.
        string AnimatorCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            if (method.Name == "StringToHash" && method.IsStatic && (IsPurrAnimator(owner) || IsUnityAnimator(owner)))
                return HashCall(call);
            if (IsStateInfo(owner) || IsTransitionInfo(owner))
                return InfoCall(call, method);
            if (!IsPurrAnimator(owner) || method.IsStatic)
                return null;
            string name = method.Name;
            if (AnimatorRefused.TryGetValue(name, out var why))
                return AnimatorRefusal(call, name, why);
            if (!AnimatorHas(name))
                return AnimatorRefusal(call, name, "has no simulated version.");
            if (name == "GetBoneTransform")
                return RefuseAt(call, "PCS0533", "A bone can't be stored in simulated code. Read its value directly: `GetBoneTransform(HumanBodyBones.RightHand).position`.");
            if (AnimatorIK.Contains(name))
                return AnimatorIKCall(call, method);
            string a = AnimatorOn(ReceiverOf(call), call, ChangesAnimator(method));
            if (a == null)
                return "default";
            string c = a + ".controller";
            ExpressionSyntax arg(int i) => ArgumentFor(call, method, i);
            // (one left out is the layer, 0 in Godot's)
            string value(int i) => arg(i) is ExpressionSyntax given ? Expression(given) : Convert.ToString(method.Parameters[i].ExplicitDefaultValue, CultureInfo.InvariantCulture);
            switch (name)
            {
                case "GetFloat":
                    return "Animator.Value(" + a + ", " + AnimatorParameter(call, method, a, "Float") + ")";
                case "GetBool":
                    return "(Animator.Value(" + a + ", " + AnimatorParameter(call, method, a, "Bool") + ") != 0)";
                case "GetInteger":
                    return "int(Animator.Value(" + a + ", " + AnimatorParameter(call, method, a, "Int") + "))";
                case "SetFloat":
                    // With a damp time, Unity's damper (Animator.SetValue's five), deltaTime as the code passes it
                    if (method.Parameters.Length > 2)
                        return "Animator.SetValue(" + a + ", " + AnimatorParameter(call, method, a, "Float") + ", " + value(1) + ", " + value(2) + ", " + value(3) + ")";
                    return "Animator.SetValue(" + a + ", " + AnimatorParameter(call, method, a, "Float") + ", " + value(1) + ")";
                case "SetBool":
                    return "Animator.SetValue(" + a + ", " + AnimatorParameter(call, method, a, "Bool") + ", " + AnimatorFlag() + "(" + value(1) + "))";
                case "SetInteger":
                    return "Animator.SetValue(" + a + ", " + AnimatorParameter(call, method, a, "Int") + ", float(" + value(1) + "))";
                case "SetTrigger":
                    return "Animator.SetValue(" + a + ", " + AnimatorParameter(call, method, a, "Trigger") + ", 1)";
                case "ResetTrigger":
                    return "Animator.SetValue(" + a + ", " + AnimatorParameter(call, method, a, "Trigger") + ", 0)";
                case "GetLayerName":
                    return AnimatorLayerName() + "(" + c + ", " + value(0) + ")";
                case "GetLayerIndex":
                    return AnimatorLayer(ReceiverOf(call), arg(0), c);
                case "GetLayerWeight":
                    return "Animator.LayerWeight(" + a + ", " + value(0) + ")";
                case "SetLayerWeight":
                    return "Animator.SetLayerWeight(" + a + ", " + value(0) + ", " + value(1) + ")";
                case "GetCurrentAnimatorStateInfo":
                    return "Animator.Info(" + a + ", " + value(0) + ", false)";
                case "GetNextAnimatorStateInfo":
                    return "Animator.Info(" + a + ", " + value(0) + ", true)";
                case "GetAnimatorTransitionInfo":
                    return "Animator.Transitioning(" + a + ", " + value(0) + ")";
                case "IsInTransition":
                    return "Animator.InTransition(" + a + ", " + value(0) + ")";
                case "HasState":
                {
                    if (HashedName(arg(1)) is string state)
                        AnimatorNamed(ReceiverOf(call), arg(1), "state", state, null, ConstantInt(arg(0)) ?? -1);
                    return "(Animator.StateOfHash(" + c + ", " + value(1) + ", " + value(0) + ") >= 0)";
                }
                case "Rebind":
                    return "Animator.Rebind(" + a + ")";
                case "Play":
                case "PlayInFixedTime":
                case "CrossFade":
                case "CrossFadeInFixedTime":
                    return AnimatorPlayed(call, method, a);
            }
            return AnimatorRefusal(call, name, "has no simulated version.");
        }

        // The argument a call gives a parameter, by its place or its name; null where it takes the parameter's default
        static ExpressionSyntax ArgumentFor(InvocationExpressionSyntax call, IMethodSymbol method, int index)
        {
            var parameter = method.Parameters[index];
            foreach (var argument in call.ArgumentList.Arguments)
                if (Same(ParameterOf(argument, method), parameter))
                    return argument.Expression;
            return null;
        }

        // `StringToHash("Punch")`: the hash, worked out when the code is compiled
        string HashCall(InvocationExpressionSyntax call)
        {
            var argument = call.ArgumentList.Arguments.FirstOrDefault()?.Expression;
            if (argument != null && model.GetConstantValue(argument) is { HasValue: true, Value: string name })
                return HashText(AnimatorHash(name));
            return RefuseAt(call, "PCS0538", $"`{Brief(call)}` needs a constant name in simulated code, like `StringToHash(\"Punch\")`. Otherwise pass the name itself: `SetTrigger(name)`.");
        }

        // A parameter as the package numbers it: by a constant name's hash, by a hash, or by a name worked out while the
        // game runs. `type` is what the call says it is, for the bake to check
        string AnimatorParameter(InvocationExpressionSyntax call, IMethodSymbol method, string a, string type)
        {
            var named = ArgumentFor(call, method, 0);
            string c = a + ".controller";
            if (HashedName(named) is string name)
                AnimatorNamed(ReceiverOf(call), named, "parameter", name, type, -1);
            return AnimatorNamedBy(named, "Animator.ParameterOfHash(" + c + ", ", "Animator.ParameterIndex(" + c + ", ");
        }

        // A layer by its name
        string AnimatorLayer(ExpressionSyntax receiver, ExpressionSyntax named, string c)
        {
            if (HashedName(named) is string name)
                AnimatorNamed(receiver, named, "layer", name, null, -1);
            return AnimatorNamedBy(named, AnimatorLayerOfHash() + "(" + c + ", ", "Animator.LayerIndex(" + c + ", ");
        }

        // What names something: a constant's hash, a hash as it is, or text looked up by itself
        string AnimatorNamedBy(ExpressionSyntax named, string byHash, string byName)
        {
            var text = Strip(named);
            if (model.GetConstantValue(text) is { HasValue: true, Value: string constant })
                return byHash + HashText(AnimatorHash(constant)) + ")";
            if (model.GetTypeInfo(text).Type?.SpecialType == SpecialType.System_String)
                return byName + Expression(text) + ")";
            return byHash + Expression(text) + ")";
        }

        // Play, PlayInFixedTime, CrossFade, CrossFadeInFixedTime: the state by its name's hash (or its name), with
        // Unity's defaults. A time of `float.NegativeInfinity`, Unity's "none", is the package's NaN: Play keeps the
        // state's own time where it's the one playing, CrossFade's offset is 0
        string AnimatorPlayed(InvocationExpressionSyntax call, IMethodSymbol method, string a)
        {
            string name = method.Name;
            bool fade = name.StartsWith("CrossFade", StringComparison.Ordinal), fixedTime = name.EndsWith("InFixedTime", StringComparison.Ordinal);
            var state = ArgumentFor(call, method, 0);
            int layerAt = fade ? 2 : 1;
            var layer = ArgumentFor(call, method, layerAt);
            string layerText = layer == null ? "-1" : Expression(layer);
            if (HashedName(state) is string stateName)
                AnimatorNamed(ReceiverOf(call), state, "state", stateName, null, ConstantInt(layer) ?? (layer == null ? -1 : -1));
            if (fade)
            {
                var start = ArgumentFor(call, method, 4);
                if (start != null && !(model.GetConstantValue(Strip(start)) is { HasValue: true } at && Convert.ToDouble(at.Value, CultureInfo.InvariantCulture) == 0))
                    return AnimatorRefusal(start, name, "can't start partway through a cross-fade in simulated code. Leave out `normalizedTransitionTime`.");
            }
            string time = AnimatorTimeOf(method, ArgumentFor(call, method, layerAt + 1), layerAt + 1);
            bool byName = model.GetConstantValue(Strip(state)) is { HasValue: false } && model.GetTypeInfo(Strip(state)).Type?.SpecialType == SpecialType.System_String;
            string stateText = model.GetConstantValue(Strip(state)) is { HasValue: true, Value: string constant } ? HashText(AnimatorHash(constant)) : Expression(state);
            string helper = fade ? AnimatorCrossFade(byName) : AnimatorPlay(byName);
            if (fade)
                return helper + "(" + a + ", " + stateText + ", " + Expression(ArgumentFor(call, method, 1)) + ", " + (fixedTime ? "true" : "false") + ", " + layerText + ", " + time + ")";
            return helper + "(" + a + ", " + stateText + ", " + layerText + ", " + time + ", " + (fixedTime ? "true" : "false") + ")";
        }

        // A time a call says, or its parameter's default: Unity's NegativeInfinity, "none", is the package's NaN
        string AnimatorTimeOf(IMethodSymbol method, ExpressionSyntax said, int index)
        {
            object value = said == null ? method.Parameters[index].ExplicitDefaultValue : model.GetConstantValue(Strip(said)) is { HasValue: true } constant ? constant.Value : null;
            if (value != null)
            {
                double d = Convert.ToDouble(value, CultureInfo.InvariantCulture);
                if (double.IsNegativeInfinity(d) || double.IsNaN(d))
                    return AnimatorNone() + "()";
                if (said == null)
                    return d.ToString("R", CultureInfo.InvariantCulture);
            }
            if (said == null)
                return "0";
            return value != null ? Expression(said) : AnimatorTime() + "(" + Expression(said) + ")";
        }

        // ---- IK ----

        // Unity's HumanBodyBones of the end of the limb each AvatarIKGoal names, and each AvatarIKHint is the middle of
        // (LeftFoot and LeftKnee, RightFoot and RightKnee, LeftHand and LeftElbow, RightHand and RightElbow)
        static readonly int[] IKEnds = { 5, 6, 17, 18 };

        // A setter of IK: in a tick, the match's goal, `Animator.SetIK...` handed the
        // tick's Time, solved on the pose the tick's code, the bones' colliders and the screen read. A place and a turn
        // in the world are put into the animated object's space, the space ModelPose gives: by the inverse of the
        // entity's matrix in the world, which GetBoneTransform(...).position places a bone by (its scale too), so a goal
        // at a bone's place is that bone's place. A limb is Unity's AvatarIKGoal or AvatarIKHint (a humanoid's foot or
        // hand), or its end bone's path from the object, a fact for the bake. This machine's own IK is a [View]'s, which
        // stays plain C# (PurrAnimator's setters, solved after the frame's views: PurrAnimatorsShown.Late): a call that
        // lowered code of this machine's reaches is said (and in an [On<T>, Local] method or a View lambda, which run once:
        // AnimatorIKLocal).
        string AnimatorIKCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string name = method.Name;
            if (localCode || code != null && code.Local)
                return RefuseAt(call, "PCS0533", $"`{Brief(call)}` can't set an IK goal here. Set it in a [Simulate] method for the match, or directly in a [View] method for this machine only.");
            if (IsGodotHost && model.GetEnclosingSymbol(call.SpanStart)?.ContainingType is ITypeSymbol on && (HasBody2D(on) || IsGodotFlat(on)))
                return RefuseAt(call, "PCS0533", $"`PurrAnimator.{name}` is for 3D. In 2D, turn the bone's own node in simulated code.");
            string a = AnimatorOn(ReceiverOf(call), call, true);
            if (a == null)
                return "default";
            string c = a + ".controller", time = code.TimeName;
            ExpressionSyntax arg(int i) => ArgumentFor(call, method, i);
            if (name == "SetLookAtPosition")
                return "Animator.SetLookAtPosition(" + a + ", " + time + ", " + AnimatorIKPlace() + "(" + AnimatorWorld(call, ReceiverOf(call)) + ", " + Expression(arg(0)) + "))";
            if (name == "SetLookAtWeight")
                return "Animator.SetLookAtWeight(" + a + ", " + time + string.Concat(method.Parameters.Select((_, i) => ", " + Expression(arg(i)))) + ")";
            string bone = AnimatorIKBone(ReceiverOf(call), arg(0), c);
            if (name == LookAtHead)
                return "Animator.SetLookAtHead(" + a + ", " + time + ", " + bone + ")";
            string value = Expression(arg(1));
            if (name == "SetIKPosition" || name == "SetIKHintPosition")
                value = AnimatorIKPlace() + "(" + AnimatorWorld(call, ReceiverOf(call)) + ", " + value + ")";
            else if (name == "SetIKRotation")
                value = AnimatorIKTurn() + "(" + AnimatorWorld(call, ReceiverOf(call)) + ", " + value + ")";
            return "Animator." + name + "(" + a + ", " + time + ", " + bone + ", " + value + ")";
        }

        // The end bone of a limb: a humanoid's by Unity's AvatarIKGoal or AvatarIKHint, any rig's by its path from the
        // object ("Root/Leg/Foot"), which a constant names to the bake
        string AnimatorIKBone(ExpressionSyntax receiver, ExpressionSyntax limb, string c)
        {
            var said = Strip(limb);
            var constant = model.GetConstantValue(said);
            if (model.GetTypeInfo(said).Type?.SpecialType == SpecialType.System_String)
            {
                if (constant is { HasValue: true, Value: string path })
                    AnimatorNamed(receiver, limb, "bone", path, null, -1);
                return "Animator.BoneIndex(" + c + ", " + Expression(said) + ")";
            }
            if (constant.HasValue && constant.Value != null)
            {
                int n = Convert.ToInt32(constant.Value, CultureInfo.InvariantCulture);
                return n >= 0 && n < IKEnds.Length ? "Animator.HumanBone(" + c + ", " + IKEnds[n].ToString(CultureInfo.InvariantCulture) + ")" : "-1";
            }
            return AnimatorIKEnd() + "(" + c + ", " + Expression(said) + ")";
        }

        // An IK setter in an [On<T>, Local] method or a `View(...)`'s lambda, which stay plain C# and run once: what to write
        // instead, or null for any other call, and for one in a [View] (`everyFrame`), this machine's own IK, which
        // PurrAnimator's setters keep for the frame and the runner has the package solve on the pose shown, the same
        // frame. A goal holds for the frame it is set in (the match's for a tick), so one set once would show for one.
        static string AnimatorIKLocal(InvocationExpressionSyntax call, CachedModel m, string where, bool everyFrame)
        {
            if (everyFrame || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol set) || !IsPurrAnimator(set.ContainingType) || !AnimatorIK.Contains(set.Name))
                return null;
            return $"`{Brief(call)}` sets an IK goal in {where}, which runs once, so it would show for one frame. Set it every tick in [Simulate], or every frame in [View] for this machine only.";
        }

        // ---- A bone ----

        // `anim.GetBoneTransform(HumanBodyBones.RightHand).position`: the bone's pose in the world, the code's own
        // entity's place applied to the model's pose; `.localPosition` and `.localRotation`, its pose under its parent
        // bone. Null for a member of anything else.
        string BoneMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (!(BoneCall(m.Expression, model) is InvocationExpressionSyntax call))
                return null;
            string name = symbol.Name;
            string a = AnimatorOn(ReceiverOf(call), call);
            if (a == null)
                return "default";
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", "A bone you get from `GetBoneTransform` is read-only. To move a bone, drag its `Transform` into a field and set that.");
            var bone = call.ArgumentList.Arguments.FirstOrDefault()?.Expression;
            if (bone == null)
                return "default";
            string index = "Animator.HumanBone(" + a + ".controller, " + Expression(bone) + ")";
            switch (name)
            {
                case "position":
                    return AnimatorBonePosition() + "(" + AnimatorWorld(m, ReceiverOf(call)) + ", " + a + ", " + index + ")";
                case "rotation":
                    return AnimatorBoneRotation() + "(" + AnimatorWorld(m, ReceiverOf(call)) + ", " + a + ", " + index + ")";
                case "localPosition":
                    return AnimatorBoneLocal() + "(" + a + ", " + index + ").position";
                case "localRotation":
                    return AnimatorBoneLocal() + "(" + a + ", " + index + ").rotation";
            }
            return RefuseAt(m, "PCS0533", $"`Transform.{name}` isn't available on a bone. Use `position`, `rotation`, `localPosition` or `localRotation`.");
        }

        // `x.GetBoneTransform(...)` of a PurrAnimator, or null
        static InvocationExpressionSyntax BoneCall(ExpressionSyntax e, CachedModel m) =>
            Strip(e) is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol get && get.Name == "GetBoneTransform" && IsPurrAnimator(get.ContainingType) ? call : null;

        // ---- The infos ----

        // `state.normalizedTime`, `state.shortNameHash`, `transition.anyState`: the package's StateInfo's and
        // TransitionInfo's fields. Null for any other member.
        string InfoMember(ExpressionSyntax at, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (!(at is MemberAccessExpressionSyntax m) || !(IsStateInfo(owner) || IsTransitionInfo(owner)) || symbol.IsStatic)
                return null;
            string name = symbol.Name, info = Expression(m.Expression);
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"`{owner.Name}.{name}` is read-only.");
            if (IsTransitionInfo(owner))
            {
                // Godot's is in seconds. Unity's is in what its durationUnit says
                if (IsGodotHost && name == "duration") return info + ".duration";
                if (TransitionInfoRefused.TryGetValue(name, out var why))
                    return RefuseAt(m, "PCS0533", $"`AnimatorTransitionInfo.{name}` {why}");
                switch (name)
                {
                    case "userNameHash": return info + ".nameHash";
                    case "normalizedTime": return info + ".normalizedTime";
                    case "anyState": return info + ".anyState";
                }
                return RefuseAt(m, "PCS0533", $"`AnimatorTransitionInfo.{name}` has no simulated version.");
            }
            switch (name)
            {
                case "nameHash": return info + ".fullPathHash"; // Unity's own, kept for old code: the full path's
                case "fullPathHash": case "shortNameHash": case "normalizedTime": case "length": case "speed": case "speedMultiplier": case "tagHash": case "loop":
                    return info + "." + name;
            }
            return RefuseAt(m, "PCS0533", $"`AnimatorStateInfo.{name}` has no simulated version.");
        }

        // `state.IsName("Jab")`, `state.IsTag("Attack")`, `transition.IsUserName("Dodge")`: compared by the names'
        // hashes, worked out when the code is compiled
        string InfoCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            string name = method.Name;
            if (IsTransitionInfo(owner) && TransitionInfoRefused.TryGetValue(name, out var why))
                return RefuseAt(call, "PCS0533", $"`AnimatorTransitionInfo.{name}` {why}");
            if (!(IsStateInfo(owner) ? StateInfoMapped : TransitionInfoMapped).Contains(name) || call.ArgumentList.Arguments.Count != 1 || !(ReceiverOf(call) is ExpressionSyntax receiver))
                return RefuseAt(call, "PCS0533", $"`{owner.Name}.{name}` has no simulated version.");
            var said = call.ArgumentList.Arguments[0].Expression;
            if (!(model.GetConstantValue(said) is { HasValue: true, Value: string text }))
                return RefuseAt(said, "PCS0538", $"`{name}` needs a constant name in simulated code, not `{Brief(said)}`. Write it here (`{name}(\"Jab\")`) or compare hashes (`state.shortNameHash == hash`).");
            string hash = HashText(AnimatorHash(text));
            if (name == "IsName")
            {
                AnimatorNamed(InfoAnimator(receiver), said, "state", text, null, InfoLayer(receiver));
                return AnimatorIsName() + "(" + Expression(receiver) + ", " + hash + ")";
            }
            if (name == "IsTag")
                return AnimatorIsTag() + "(" + Expression(receiver) + ", " + hash + ")";
            return "(" + Operand(receiver) + ".nameHash == " + hash + ")"; // IsUserName
        }

        // The call that asked an animator for an info: the info itself, or what a local that's written once was given
        // (`var state = anim.GetCurrentAnimatorStateInfo(0);`). null where the code doesn't say
        InvocationExpressionSyntax InfoAsked(ExpressionSyntax info)
        {
            info = Strip(info);
            if (model.GetSymbolInfo(info).Symbol is ILocalSymbol local && !Reassigned(local)
                && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared && declared.Initializer != null)
                info = Strip(declared.Initializer.Value);
            return info is InvocationExpressionSyntax asked && model.GetSymbolInfo(asked).Symbol is IMethodSymbol { Name: "GetCurrentAnimatorStateInfo" or "GetNextAnimatorStateInfo" } ? asked : null;
        }

        ExpressionSyntax InfoAnimator(ExpressionSyntax info) => InfoAsked(info) is InvocationExpressionSyntax asked ? ReceiverOf(asked) : null;

        // The layer it was asked of, where the code says it as a number
        int InfoLayer(ExpressionSyntax info) => ConstantInt(InfoAsked(info)?.ArgumentList.Arguments.FirstOrDefault()?.Expression) ?? -1;

        // ---- Unity's types and values that are the package's ----

        static bool IsAvatarIK(ITypeSymbol type) => type is INamedTypeSymbol n && (n.Name == "AvatarIKGoal" || n.Name == "AvatarIKHint") && IsUnity(n);

        static string AnimatorTypeName(INamedTypeSymbol type) =>
            IsStateInfo(type) ? "Animator.StateInfo" : IsTransitionInfo(type) ? "Animator.TransitionInfo" : IsHumanBodyBones(type) || IsAvatarIK(type) ? "int" : null;

        // A HumanBodyBones, an AvatarIKGoal or an AvatarIKHint, Unity's number for it
        static string HumanBodyBonesMember(ISymbol symbol) =>
            symbol is IFieldSymbol bone && bone.HasConstantValue && (IsHumanBodyBones(bone.ContainingType) || IsAvatarIK(bone.ContainingType))
                ? Convert.ToInt32(bone.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture) : null;

        // ---- Facts ----

        // What a method's facts take of a PurrAnimator's call: the Animated it reads or changes, and for a bone, what is
        // above the entity (Identity.Facts, Call); for an IK goal, the tick's Time, and for its place or turn in the
        // world, the entity's Transform and what is above it
        void AnimatorCallFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsPurrAnimator(method.ContainingType) || method.IsStatic || !AnimatorHas(method.Name))
                return;
            var receiver = ReceiverOf(call);
            if (BoundOf(receiver, f) is Bound bound && IsPurrAnimator(bound.Type))
                bound.Use = Max(bound.Use, AnimatorReads.Contains(method.Name) ? Access.Read : Access.Write);
            else
                BodyReached(f, call, method);
            if (!AnimatorIK.Contains(method.Name))
                return;
            f.UsesTick = true;
            if (AnimatorIKPlaced.Contains(method.Name))
                Placed(f, receiver);
        }

        // ...a member read or set: the Animated, and for a bone's or the root motion's place in the world, the entity's
        // Transform and what is above it. True where it is one.
        bool AnimatorMemberFacts(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (symbol == null || symbol.IsStatic || !(symbol is IPropertySymbol))
                return false;
            if (receiver != null && BoneCall(receiver, f.Model) is InvocationExpressionSyntax bone)
            {
                if (symbol.Name == "position" || symbol.Name == "rotation")
                    Placed(f, ReceiverOf(bone));
                return true;
            }
            if (!IsPurrAnimator(symbol.ContainingType))
                return false;
            if (symbol.Name == "deltaPosition" || symbol.Name == "deltaRotation")
                Placed(f, receiver);
            // (a reference's is a reference's: Identity.References)
            if (!(BoundOf(receiver, f) is Bound bound) || !IsPurrAnimator(bound.Type))
                return false;
            bound.Use = Max(bound.Use, IsWritten(node) ? Access.Write : Access.Read);
            return true;
        }

        // The place in the world of the entity an animator is on: the code's own Transform and what is above it, or
        // through a reference, the World's
        void Placed(Facts f, ExpressionSyntax receiver)
        {
            if (BoundOf(receiver, f) == null)
            {
                Raise(ref f.World, Access.Read);
                f.Entity |= HeldOf(receiver, f)?.Kind is Hold.Own or Hold.Lookup;
                return;
            }
            f.Transform = Max(f.Transform, Access.Read);
            f.Above = true;
        }

        // ---- Unity's own Animator in simulated code ----

        // What PCS0548 adds of a line that reaches Unity's Animator (Identity.Apart): the match's is PurrAnimator; "" for any other
        static string UnityAnimatorWords(SyntaxNode line, CachedModel m) =>
            line.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(e => IsUnityAnimator(m.GetTypeInfo(e).Type) || m.GetSymbolInfo(e).Symbol is ISymbol s && !(s is ITypeSymbol) && IsUnityAnimator(s.ContainingType) && !s.IsStatic)
                ? " For animation in the match, use `GetComponent<PurrAnimator>()`." : "";

        // A StateMachineBehaviour, put off by the owner; and OnAnimatorIK on a simulated class, which there is none of:
        // IK goals are set with Unity's setters in a tick
        static bool IsStateMachineBehaviour(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (t.Name == "StateMachineBehaviour" && IsUnity(t))
                    return true;
            return false;
        }

        // A class of the game's that names PurrAnimator: a StateMachineBehaviour, or a simulated class with an
        // OnAnimatorIK. Said at its name, where it is one.
        void AnimatorNotBuilt(ClassDeclarationSyntax syntax, INamedTypeSymbol type)
        {
            bool named = MayHave(syntax.SyntaxTree, "PurrAnimator") && syntax.Under<IdentifierNameSyntax>()
                .Any(id => id.Identifier.ValueText == "PurrAnimator" && IsPurrAnimator(model.GetSymbolInfo(id).Symbol as ITypeSymbol));
            if (!named)
                return;
            if (IsStateMachineBehaviour(type))
                Report(syntax.Identifier, "PCS0533", $"`{type.Name}` can't use PurrAnimator: " + StateMachineBehaviourWords);
            if (IsIdentity(type))
                foreach (var method in syntax.Members.OfType<MethodDeclarationSyntax>().Where(m => m.Identifier.ValueText == "OnAnimatorIK"))
                    Report(method.Identifier, "PCS0533", AnimatorIKWords);
        }

        // An expression the lowering reads of the match's animator, which no shown line is (Identity.Shown, AsksUnity):
        // a PurrAnimator, a member of one (a bone it gives), Unity's Animator.StringToHash
        static bool AnimatorReached(ExpressionSyntax e, ISymbol symbol, CachedModel m)
        {
            if (symbol is IMethodSymbol hash && hash.Name == "StringToHash" && hash.IsStatic && (IsUnityAnimator(hash.ContainingType) || IsPurrAnimator(hash.ContainingType)))
                return true;
            if (symbol is IMethodSymbol get && (get.Name == "GetNode" || get.Name == "GetNodeOrNull") && IsGodot(get.ContainingType)
                && get.TypeArguments.Length == 1 && IsPurrAnimator(get.TypeArguments[0]))
                return true;
            if (symbol != null && !(symbol is ITypeSymbol) && (IsPurrAnimator(symbol.ContainingType) || IsStateInfo(symbol.ContainingType) || IsTransitionInfo(symbol.ContainingType)))
                return true;
            if (symbol is IPropertySymbol && e is MemberAccessExpressionSyntax through && BoneCall(through.Expression, m) != null)
                return true;
            return !(symbol is ITypeSymbol) && IsPurrAnimator(m.GetTypeInfo(e).Type);
        }

        const string StateMachineBehaviourWords = "a StateMachineBehaviour isn't supported in simulated code. Check the state in a [Simulate] method (`anim.GetCurrentAnimatorStateInfo(0).IsName(\"Jab\")`) or handle a clip event (`[On<HitboxOn>]`).";
        const string AnimatorIKWords = "`OnAnimatorIK` isn't called for a PurrAnimator. Set goals every tick in a [Simulate] method: `anim.SetIKPosition(AvatarIKGoal.RightHand, target); anim.SetIKPositionWeight(AvatarIKGoal.RightHand, 1);`.";

        // ---- Coverage ----

        // Every public member of PurrAnimator, AnimatorStateInfo and AnimatorTransitionInfo is lowered or refused with
        // its reason; a name a table has that the type hasn't is listed
        public static IReadOnlyList<string> AnimatorCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            void covered(string metadata, ICollection<string> mapped, IReadOnlyDictionary<string, string> refused)
            {
                var type = compilation.GetTypeByMetadataName(metadata);
                if (type == null)
                {
                    problems.Add(metadata + " isn't referenced");
                    return;
                }
                var members = new HashSet<string>(type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                    && !(m is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary)).Select(m => m.Name), StringComparer.Ordinal);
                foreach (var name in members.OrderBy(n => n, StringComparer.Ordinal))
                {
                    bool isMapped = mapped.Contains(name);
                    if (isMapped == refused.ContainsKey(name))
                        problems.Add(isMapped ? $"{type.Name}.{name} is both mapped and refused" : $"{type.Name}.{name} is neither mapped nor refused with a reason");
                }
                foreach (var name in mapped.Concat(refused.Keys).Where(n => !members.Contains(n)).OrderBy(n => n, StringComparer.Ordinal))
                    problems.Add($"{type.Name}.{name} is in the lowering's table, and {type.Name} has none");
            }
            covered("PurrNet.Cheetah.PurrAnimator", AnimatorMapped, AnimatorRefused);
            covered("UnityEngine.AnimatorStateInfo", StateInfoMapped, new Dictionary<string, string>());
            covered("UnityEngine.AnimatorTransitionInfo", TransitionInfoMapped, TransitionInfoRefused);
            return problems;
        }

        // ---- Helpers, written once into the output ----

        string AnimatorFlag() => Use("AnimatorFlag",
            "// A bool as the animator keeps a parameter: 1 or 0.\n" +
            "float AnimatorFlag(bool on)\n" +
            "{\n" +
            "    if (on)\n" +
            "    {\n" +
            "        return 1;\n" +
            "    }\n" +
            "    return 0;\n" +
            "}\n");

        string AnimatorNone() => Use("AnimatorNone",
            "// Unity's float.NegativeInfinity of Play and CrossFade, \"no time\": the animator's NaN, which keeps the state's own.\n" +
            "float AnimatorNone()\n" +
            "{\n" +
            "    mut var none = 0.0;\n" +
            "    return float(none / none);\n" +
            "}\n");

        string AnimatorTime()
        {
            AnimatorNone();
            return Use("AnimatorTime",
                "// A time code hands Play or CrossFade: an infinity below every number, Unity's \"no time\", is the animator's NaN.\n" +
                "float AnimatorTime(float time)\n" +
                "{\n" +
                "    if (time <= -" + LargestFloat + ")\n" +
                "    {\n" +
                "        return AnimatorNone();\n" +
                "    }\n" +
                "    return time;\n" +
                "}\n");
        }

        string AnimatorLayerOfHash() => Use("AnimatorLayerOfHash",
            "// Unity's Animator.GetLayerIndex: a layer by its name's hash, -1 for none.\n" +
            "int AnimatorLayerOfHash(Animator.Controller c, int hash)\n" +
            "{\n" +
            "    for (var i = 0; i < c.layers.count; i++)\n" +
            "    {\n" +
            "        if (c.layers[i].hash == hash)\n" +
            "        {\n" +
            "            return i;\n" +
            "        }\n" +
            "    }\n" +
            "    return -1;\n" +
            "}\n");

        string AnimatorLayerName() => Use("AnimatorLayerName",
            "// Unity's Animator.GetLayerName: \"\" for a layer the controller hasn't.\n" +
            "string AnimatorLayerName(Animator.Controller c, int layer)\n" +
            "{\n" +
            "    if (layer < 0 || layer >= c.layerNames.count)\n" +
            "    {\n" +
            "        return \"\";\n" +
            "    }\n" +
            "    return c.layerNames[layer];\n" +
            "}\n");

        string AnimatorIsHuman() => Use("AnimatorIsHuman",
            "// Unity's Animator.isHuman: whether the avatar gives any of HumanBodyBones a bone.\n" +
            "bool AnimatorIsHuman(Animator.Controller c)\n" +
            "{\n" +
            "    for (var i = 0; i < c.human.count; i++)\n" +
            "    {\n" +
            "        if (c.human[i] >= 0)\n" +
            "        {\n" +
            "            return true;\n" +
            "        }\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n");

        string AnimatorIsName() => Use("AnimatorIsName",
            "// Unity's AnimatorStateInfo.IsName: the state's name or its full path, by its hash.\n" +
            "bool AnimatorIsName(Animator.StateInfo info, int hash)\n" +
            "{\n" +
            "    return info.state >= 0 && (info.shortNameHash == hash || info.fullPathHash == hash);\n" +
            "}\n");

        string AnimatorIsTag() => Use("AnimatorIsTag",
            "// Unity's AnimatorStateInfo.IsTag, by the tag's hash.\n" +
            "bool AnimatorIsTag(Animator.StateInfo info, int hash)\n" +
            "{\n" +
            "    return info.state >= 0 && info.tagHash == hash;\n" +
            "}\n");

        // Play and PlayInFixedTime: the state by its hash (or by its name, `byName`) in a layer (-1, the state's own), at a
        // normalized time or, `fixedTime`, at seconds into it
        string AnimatorPlay(bool byName)
        {
            string name = byName ? "AnimatorPlayNamed" : "AnimatorPlay";
            return Use(name,
                "// Unity's Animator.Play and PlayInFixedTime" + (byName ? ", the state by its name" : ", the state by its name's hash") + ": a time that isn't a number\n" +
                "// keeps the state's own where it's the one playing.\n" +
                "void " + name + "(mut Animator.Animated a, " + (byName ? "string state" : "int state") + ", int layer, float time, bool fixedTime)\n" +
                "{\n" +
                "    Animator.Start(a);\n" +
                "    var c = a.controller;\n" +
                "    var s = " + (byName ? "Animator.StateIndex(c, state, layer)" : "Animator.StateOfHash(c, state, layer)") + ";\n" +
                "    var at = Animator.PlayedLayer(c, s, layer);\n" +
                "    if (at < 0)\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    mut var t = time;\n" +
                "    if (fixedTime && time == time)\n" +
                "    {\n" +
                "        var length = Animator.StateLength(c, a, at, s);\n" +
                "        t = length > 0 ? time / length : 0;\n" +
                "    }\n" +
                "    Animator.Play(a, s, at, t);\n" +
                "}\n");
        }

        // CrossFade and CrossFadeInFixedTime: into the state over a time (normalized, or seconds with `fixedTime`), from
        // an offset into it (normalized, or seconds with `fixedTime`; not a number for none)
        string AnimatorCrossFade(bool byName)
        {
            string name = byName ? "AnimatorCrossFadeNamed" : "AnimatorCrossFade";
            return Use(name,
                "// Unity's Animator.CrossFade and CrossFadeInFixedTime" + (byName ? ", the state by its name" : ", the state by its name's hash") + ": an offset that isn't a number\n" +
                "// is none.\n" +
                "void " + name + "(mut Animator.Animated a, " + (byName ? "string state" : "int state") + ", float duration, bool fixedTime, int layer, float offset)\n" +
                "{\n" +
                "    Animator.Start(a);\n" +
                "    var c = a.controller;\n" +
                "    var s = " + (byName ? "Animator.StateIndex(c, state, layer)" : "Animator.StateOfHash(c, state, layer)") + ";\n" +
                "    var at = Animator.PlayedLayer(c, s, layer);\n" +
                "    if (at < 0)\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    mut var into = offset;\n" +
                "    if (fixedTime && offset == offset)\n" +
                "    {\n" +
                "        var length = Animator.StateLength(c, a, at, s);\n" +
                "        into = length > 0 ? offset / length : 0;\n" +
                "    }\n" +
                "    Animator.CrossFade(a, s, duration, fixedTime, at, into);\n" +
                "}\n");
        }

        string AnimatorBoneLocal() => Use("AnimatorBoneLocal",
            "// A bone's pose under its parent bone, as Unity's GetBoneTransform(bone).localPosition and .localRotation read it;\n" +
            "// where the avatar has no such bone, none.\n" +
            "Animator.BonePose AnimatorBoneLocal(Animator.Animated a, int bone)\n" +
            "{\n" +
            "    if (bone < 0 || bone >= a.controller.bones.count)\n" +
            "    {\n" +
            "        return Animator.BonePose { };\n" +
            "    }\n" +
            "    return Animator.LocalPose(a, bone);\n" +
            "}\n");

        string AnimatorBoneModel() => Use("AnimatorBoneModel",
            "// A bone's pose in the animated object's space; where the avatar has no such bone, the object's own place.\n" +
            "Animator.BonePose AnimatorBoneModel(Animator.Animated a, int bone)\n" +
            "{\n" +
            "    if (bone < 0 || bone >= a.controller.bones.count)\n" +
            "    {\n" +
            "        return Animator.BonePose { };\n" +
            "    }\n" +
            "    return Animator.ModelPose(a, bone);\n" +
            "}\n");

        string AnimatorBonePosition()
        {
            AnimatorBoneModel();
            return Use("AnimatorBonePosition",
                "// Unity's GetBoneTransform(bone).position: the bone's place in the object, placed in the world by the object's matrix.\n" +
                "float3 AnimatorBonePosition(float4x4 world, Animator.Animated a, int bone)\n" +
                "{\n" +
                "    return Math.Mul(world, float4(AnimatorBoneModel(a, bone).position, 1)).xyz;\n" +
                "}\n");
        }

        string AnimatorBoneRotation()
        {
            AnimatorBoneModel();
            UnityRotationOf();
            return Use("AnimatorBoneRotation",
                "// Unity's GetBoneTransform(bone).rotation: the bone's rotation in the object, turned by the object's in the world.\n" +
                "quaternion AnimatorBoneRotation(float4x4 world, Animator.Animated a, int bone)\n" +
                "{\n" +
                "    return Math.Mul(UnityRotationOf(world), AnimatorBoneModel(a, bone).rotation);\n" +
                "}\n");
        }

        string AnimatorMoved() => Use("AnimatorMoved",
            "// Unity's Animator.deltaPosition: this tick's root motion, in the object's space, as the world sees it.\n" +
            "float3 AnimatorMoved(float4x4 world, float3 moved)\n" +
            "{\n" +
            "    return Math.Mul(world, float4(moved, 0)).xyz;\n" +
            "}\n");

        string AnimatorTurned()
        {
            UnityRotationOf();
            return Use("AnimatorTurned",
                "// Unity's Animator.deltaRotation: this tick's root motion's turn, in the object's space, as the world sees it.\n" +
                "quaternion AnimatorTurned(float4x4 world, quaternion turned)\n" +
                "{\n" +
                "    var r = UnityRotationOf(world);\n" +
                "    return Math.Mul(Math.Mul(r, turned), Math.Inverse(r));\n" +
                "}\n");
        }

        string AnimatorIKPlace() => Use("AnimatorIKPlace",
            "// An IK goal's place in the world, as Unity's SetIKPosition takes it, in the animated object's space, as the animator's:\n" +
            "// where GetBoneTransform(bone).position, the object's matrix on the bone's place, is that place.\n" +
            "float3 AnimatorIKPlace(float4x4 world, float3 position)\n" +
            "{\n" +
            "    return Math.Transform(Math.Inverse(world), position);\n" +
            "}\n");

        string AnimatorIKTurn()
        {
            UnityRotationOf();
            return Use("AnimatorIKTurn",
                "// An IK goal's rotation in the world, as Unity's SetIKRotation takes it, in the animated object's space, as the\n" +
                "// animator's: where GetBoneTransform(bone).rotation, the object's turn on the bone's, is that rotation.\n" +
                "quaternion AnimatorIKTurn(float4x4 world, quaternion rotation)\n" +
                "{\n" +
                "    return Math.Mul(Math.Inverse(UnityRotationOf(world)), rotation);\n" +
                "}\n");
        }

        string AnimatorIKEnd() => Use("AnimatorIKEnd",
            "// The end bone of the humanoid's limb Unity's AvatarIKGoal names, or AvatarIKHint the middle of; -1 where the avatar has none.\n" +
            "int AnimatorIKEnd(Animator.Controller c, int limb)\n" +
            "{\n" +
            "    if (limb == 0)\n" +
            "    {\n" +
            "        return Animator.HumanBone(c, 5);\n" +
            "    }\n" +
            "    if (limb == 1)\n" +
            "    {\n" +
            "        return Animator.HumanBone(c, 6);\n" +
            "    }\n" +
            "    if (limb == 2)\n" +
            "    {\n" +
            "        return Animator.HumanBone(c, 17);\n" +
            "    }\n" +
            "    if (limb == 3)\n" +
            "    {\n" +
            "        return Animator.HumanBone(c, 18);\n" +
            "    }\n" +
            "    return -1;\n" +
            "}\n");
    }
}
