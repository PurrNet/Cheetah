// What the simulation's code asks of the player's camera and screen
//
// `Camera.main.ScreenPointToRay(Input.mousePosition)` in a [Simulate] method asks this machine's camera about this
// machine's pointer: neither is the match's, and the simulation can't read them in a tick. So the lowering does what a
// developer would otherwise write by hand: it finds the largest expression that is only the camera's, the pointer's,
// the screen's and constants (a root), and makes it a field of the player's input. Unity's side works the expression
// out every frame on the player's machine (the generator writes it as plain C#, Generator.Screen.cs), keeps it in a
// local singleton (`UnityScreen`), the input's `Sample` copies it, and the simulation's code reads it from its owner's
// input, as it reads a key from its owner's devices: `input.screen0`. Two roots that ask the same thing share a field.
//
// Whose it is follows the devices' rule, with nothing new: the owner's for an owned object, the host's for one nobody
// owns. A [View] method keeps reading this machine's own, this frame's; a shown line keeps its own lines.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    // A value the simulation's code asks of the player's camera and screen: a field of the player's input. The
    // generator writes Unity's side of each (Generator.Screen.cs).
    internal sealed class ScreenField
    {
        public string Name;     // Its name in the input and in the local singleton: screen0
        public string Purr;     // Its Purr type: float3, float2, float, int or bool
        public string CSharp;   // What Unity's side works it out with: C# whose every name is whole (`global::`), the camera `camera`
        public string Type;     // ...and its C# type, whole
        public string Written;  // The C# as the game wrote it, for a comment
        public string Where;    // The file and line it was first written at
        public string Reads;    // Its [Reads]: Written, told apart from the others'
        public bool Camera;     // It asks Camera.main
        public string[] Numbers; // What the value is as numbers, in the local singleton's order: `.x`, ...; "" for the value itself
    }

    public sealed partial class Lowerer
    {
        // The local singleton that keeps what this machine's camera and screen say, and the input made for it where the
        // game has none of its own
        internal const string ScreenSingleton = "UnityScreen";
        const string ScreenInput = "UnityInput";

        // ...a Godot game's, as the GDScript front end names them (purr_lower.gd): the runner writes the one by its name
        string ScreenSingletonName => IsGodotHost ? GodotScreenSingleton : ScreenSingleton;
        string ScreenInputName => IsGodotHost ? GodotScreenInput : ScreenInput;

        // ---- What is only this machine's and Unity's ----

        // What an expression made only of the camera, the pointer, the screen and constants is
        sealed class Screenish
        {
            public bool Leaf;    // It reads the pointer, the screen or a camera (a constant reads none)
            public bool Camera;  // ...a camera
            public bool Pointer; // ...where the pointer is
            public bool Sized;   // ...how large the screen is (`Screen.width`)
            public bool Object;  // It is a camera, a device or a control of the Input System's: no value
            public bool Device;  // ...a device that has a pointer (Mouse.current, Pointer.current)
            public bool Control; // ...a control of one (`.position`, `.position.x`)
            public bool Field;   // ...a camera kept in a field of the class, which is no name for `Camera.main` (CameraFieldMain)
            public IFieldSymbol Kept; // ...that field
            public bool Finger;  // ...a finger by a number written in the code (`Input.GetTouch(0)`: Identity.Touch)
            public bool Place;   // ...a camera's Transform (`Camera.main.transform`): where the camera is and how it's turned
            public string Spin;  // It is exactly what a rotation or a direction says (`forward`, `right`, `up`, `rotation`, `eulerAngles`), sent as angles (AnglesOf)
            public string SpinOf; // ...the rotation or the direction, as the C# Unity's side reads it by
            public string Part;  // ...or a number of it (`eulerAngles.y`)
            public bool Turned;  // Some of it is such a read
            public bool Other;   // ...and some is none
            public bool Viewport; // ...Godot's viewport (`GetViewport()`: Identity.Screen.Godot)
            public bool Rect;     // ...a rectangle of it, whose `Size` is the screen's
            public bool Act;      // It reads an action of the Input System's, or is part of what names one (Identity.Actions)
            public ActionRead Read; // ...and is exactly that read
            public bool Mixed => Act && !Camera && !Sized && !Pointer; // ...with nothing of the screen's: each read is a root of its own
        }

        static readonly Screenish ScreenConstant = new Screenish();

        // The camera's own asks of a place on the screen or in the world: what they answer is the camera's alone
        static readonly HashSet<string> CameraAsks = new HashSet<string>(StringComparer.Ordinal)
        {
            "ScreenPointToRay", "ScreenToWorldPoint", "ScreenToViewportPoint", "ViewportToWorldPoint", "ViewportPointToRay",
            "ViewportToScreenPoint", "WorldToScreenPoint", "WorldToViewportPoint",
        };

        // ...and what it is that is no object of Unity's
        static readonly HashSet<string> CameraValues = new HashSet<string>(StringComparer.Ordinal)
        {
            "pixelWidth", "pixelHeight", "aspect", "nearClipPlane", "farClipPlane", "orthographicSize", "fieldOfView", "orthographic",
        };

        // What a camera's Transform says of where it is: values, read off the player's machine as the rest is
        static readonly HashSet<string> CameraPlaces = new HashSet<string>(StringComparer.Ordinal)
        {
            "position", "rotation", "eulerAngles", "forward", "right", "up", "localPosition", "localRotation", "localEulerAngles", "localScale", "lossyScale",
        };

        // ...the ones that are how it's turned, which angles say
        static readonly HashSet<string> SpinNames = new HashSet<string>(StringComparer.Ordinal)
        {
            "rotation", "eulerAngles", "forward", "right", "up", "localRotation", "localEulerAngles",
        };

        // ...and what it works out of a value of that machine's
        static readonly HashSet<string> CameraPlaceAsks = new HashSet<string>(StringComparer.Ordinal)
        {
            "TransformPoint", "InverseTransformPoint", "TransformVector", "InverseTransformVector",
        };

        // Whether `e` or a part of it is set where it stands (`Camera.main.transform.position = at;`, `....position.y = 2f;`):
        // the camera itself changed, which is Unity's object and no read of it
        static bool PlaceWritten(ExpressionSyntax e)
        {
            while (e.Parent is MemberAccessExpressionSyntax part && part.Expression == e || e.Parent is ParenthesizedExpressionSyntax)
                e = (ExpressionSyntax)e.Parent;
            return IsWritten(e);
        }

        // `Camera.main.transform.TransformDirection(move)`: here the camera's Transform is the rotation that turns the
        // vector, which the input sends as its angles, and the turn is the simulation's own (ScreenTurn)
        static bool TurnedBy(ExpressionSyntax transform) =>
            transform.Parent is MemberAccessExpressionSyntax asked && asked.Expression == transform && asked.Parent is InvocationExpressionSyntax call && call.Expression == asked
            && (asked.Name.Identifier.ValueText == "TransformDirection" || asked.Name.Identifier.ValueText == "InverseTransformDirection");

        // Which of a rotation's three angles (1 about x, 2 about y, 4 about z) say what is read of it: `forward` and a
        // ray's direction are two, as a roll doesn't turn them; `eulerAngles.y` one
        static int AnglesOf(string spin, string part)
        {
            switch (spin)
            {
                case "forward": return 3;
                case "eulerAngles" when part != null: return part == "x" ? 1 : part == "y" ? 2 : 4;
            }
            return 7;
        }

        // A part of a vector, a rotation or a ray that is a value of its own
        static readonly HashSet<string> ScreenParts = new HashSet<string>(StringComparer.Ordinal)
        {
            "x", "y", "z", "w", "normalized", "magnitude", "sqrMagnitude", "origin", "direction",
        };

        // Unity's math whose statics take values and give one
        static readonly HashSet<string> ScreenMath = new HashSet<string>(StringComparer.Ordinal) { "Mathf", "Vector2", "Vector3" };

        static bool IsCameraType(ITypeSymbol type) => type is INamedTypeSymbol t && t.Name == "Camera" && IsUnity(t);

        // The types a root may have, each a field the input carries
        static string ScreenPurrType(ITypeSymbol type)
        {
            switch (type?.SpecialType)
            {
                case SpecialType.System_Single: return "float";
                case SpecialType.System_Int32: return "int";
                case SpecialType.System_Boolean: return "bool";
            }
            if (type is INamedTypeSymbol t && IsUnity(t))
                switch (t.Name)
                {
                    case "Vector2": return "float2";
                    case "Vector3": return "float3";
                    case "Ray": return "UnityRay";
                    case "Quaternion": return "quaternion";
                }
            if (type is INamedTypeSymbol g && IsGodot(g))
                switch (g.Name)
                {
                    case "Vector2": return "float2";
                    case "Vector3": return "float3";
                }
            return null;
        }

        readonly Dictionary<SyntaxNode, Screenish> screenish = new Dictionary<SyntaxNode, Screenish>();

        // What `e` is to the screen, or null where it is anything else too (a field of the simulation's, the clock)
        Screenish Screened(ExpressionSyntax e, CachedModel m)
        {
            if (e == null)
                return null;
            if (screenish.TryGetValue(e, out var known))
                return known;
            screenish[e] = null; // A local whose value names itself is none
            var found = ScreenedNew(e, m);
            if (found != null && found.Place && TurnedBy(e))
                found = new Screenish { Leaf = true, Camera = true, Turned = true, Spin = "rotation", SpinOf = ScreenCSharp(e, m) + ".rotation", Field = found.Field, Kept = found.Kept };
            // A vector or a rotation made of nothing but such reads is the simulation's to make: the angles say it all, in
            // fewer numbers, and every other use of them is free
            if (found != null && found.Turned && !found.Other && found.Spin == null && !found.Object && !(ScreenPurrType(m.GetTypeInfo(e).Type) is "float" or "int" or "bool"))
                found = null;
            screenish[e] = found;
            return found;
        }

        static Screenish ScreenValue(params Screenish[] parts)
        {
            var value = new Screenish();
            foreach (var part in parts)
            {
                if (part == null || part.Object)
                    return null;
                value.Leaf |= part.Leaf;
                value.Camera |= part.Camera;
                value.Pointer |= part.Pointer;
                value.Sized |= part.Sized;
                value.Turned |= part.Turned;
                value.Act |= part.Act;
                value.Other |= part.Other || part.Leaf && !part.Turned;
                // What a kept camera worked out stays refused as a part (`ray.direction` of `var ray = eye.ScreenPointToRay(...)`)
                if (part.Field)
                {
                    value.Field = true;
                    value.Kept = value.Kept ?? part.Kept;
                }
            }
            return value;
        }

        Screenish ScreenArguments(BaseArgumentListSyntax arguments, CachedModel m, Screenish with)
        {
            var parts = new List<Screenish>();
            if (with != null)
                parts.Add(new Screenish { Leaf = with.Leaf, Camera = with.Camera, Pointer = with.Pointer, Sized = with.Sized, Turned = with.Turned, Other = with.Other, Act = with.Act });
            foreach (var argument in arguments?.Arguments ?? default)
            {
                if (!argument.RefKindKeyword.IsKind(SyntaxKind.None))
                    return null;
                parts.Add(Screened(argument.Expression, m));
            }
            var value = ScreenValue(parts.ToArray());
            if (value != null && with != null && with.Field)
            {
                value.Field = true;
                value.Kept = with.Kept;
            }
            return value;
        }

        Screenish ScreenedNew(ExpressionSyntax e, CachedModel m)
        {
            switch (e)
            {
                case ParenthesizedExpressionSyntax p:
                    return Screened(p.Expression, m);
                case CastExpressionSyntax c:
                    return ScreenPurrType(m.GetTypeInfo(c).Type) != null ? ScreenValue(Screened(c.Expression, m)) : null;
            }
            if (m.GetConstantValue(e).HasValue)
                return ScreenConstant;
            var symbol = m.GetSymbolInfo(e).Symbol;
            // An action's read, and what names the action (Identity.Actions)
            if (ActionsAny())
            {
                if (ActionReadOf(e, m) is ActionRead read)
                    return ActionRefused(read, m) == null ? new Screenish { Leaf = true, Act = true, Read = read } : null;
                if (!(symbol is ITypeSymbol) && !(symbol is INamespaceSymbol) && ActionPart(e, m))
                    return new Screenish { Object = true, Act = true };
            }
            switch (e)
            {
                case IdentifierNameSyntax _ when symbol is ILocalSymbol local:
                {
                    // `var mouse = Mouse.current;`, `var cam = Camera.main;`, `Vector3 at = Input.mousePosition;`: what it names
                    var named = InInputSystem(local.Type) ? DeviceNamed(local) : IsUnityTouch(local.Type) ? FingerLocal(local, out _) : ScreenLocal(local);
                    return named == null ? null : Screened(named, ModelOf(named));
                }
                // `cam`, where the class gives it nothing but `Camera.main`: that, here; any other camera kept is refused where it is asked
                case IdentifierNameSyntax _ when symbol is IFieldSymbol field && !field.IsStatic && IsCameraType(field.Type) && IsIdentity(field.ContainingType):
                    return CameraFieldMain(field, out _, out _) is ExpressionSyntax main
                        ? Screened(main, ModelOf(main))
                        : new Screenish { Leaf = true, Camera = true, Object = true, Field = true, Kept = field };
                // ...and a Transform the class gives nothing but `Camera.main.transform`; one it never gives it is an entity's (Identity.Objects)
                case IdentifierNameSyntax _ when symbol is IFieldSymbol place && IsCameraPlaceField(place):
                    return CameraFieldMain(place, out _, out _) is ExpressionSyntax its
                        ? Screened(its, ModelOf(its))
                        : new Screenish { Leaf = true, Camera = true, Object = true, Place = true, Field = true, Kept = place };
                case MemberAccessExpressionSyntax access:
                    return ScreenMember(access, symbol, m);
                // `Input.GetTouch(0)`, `Input.touches[0]`: a finger by a number written in the code (Identity.Touch)
                case InvocationExpressionSyntax _:
                case ElementAccessExpressionSyntax _:
                    if (IsUnityTouch(m.GetTypeInfo(e).Type))
                        return FingerScreenNumber(e, m) != null ? new Screenish { Object = true, Finger = true } : null;
                    if (e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax asked && symbol is IMethodSymbol method)
                        return ScreenCall(call, asked, method, m);
                    // `GetViewport()`, `GetGlobalMousePosition()`: the node's own, which is this machine's
                    if (IsGodotHost && e is InvocationExpressionSyntax bare && bare.Expression is IdentifierNameSyntax && symbol is IMethodSymbol own && IsGodot(own.ContainingType))
                        return GodotScreenCall(bare, null, own, m);
                    return null;
                case ObjectCreationExpressionSyntax made when made.Initializer == null && m.GetTypeInfo(made).Type is INamedTypeSymbol t && (IsUnity(t) || IsGodot(t)) && (t.Name == "Vector2" || t.Name == "Vector3"):
                    return ScreenArguments(made.ArgumentList, m, null);
                case BinaryExpressionSyntax b when !b.IsKind(SyntaxKind.CoalesceExpression) && !b.IsKind(SyntaxKind.AsExpression) && !b.IsKind(SyntaxKind.IsExpression):
                    return ScreenValue(Screened(b.Left, m), Screened(b.Right, m));
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.UnaryMinusExpression) || u.IsKind(SyntaxKind.UnaryPlusExpression) || u.IsKind(SyntaxKind.LogicalNotExpression):
                    return ScreenValue(Screened(u.Operand, m));
                case ConditionalExpressionSyntax c:
                    return ScreenValue(Screened(c.Condition, m), Screened(c.WhenTrue, m), Screened(c.WhenFalse, m));
            }
            return null;
        }

        Screenish ScreenMember(MemberAccessExpressionSyntax access, ISymbol symbol, CachedModel m)
        {
            if (symbol?.ContainingType is INamedTypeSymbol godot && IsGodot(godot))
                return GodotScreenMember(access, symbol, m);
            if (symbol != null && symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol owner)
            {
                if (IsUnityInput(owner) && symbol.Name == "mousePosition")
                    return new Screenish { Leaf = true, Pointer = true };
                if (IsUnity(owner) && owner.Name == "Screen" && (symbol.Name == "width" || symbol.Name == "height" || symbol.Name == "dpi"))
                    return new Screenish { Leaf = true, Sized = true };
                if (IsUnity(owner) && owner.Name == "Camera" && symbol.Name == "main")
                    return new Screenish { Leaf = true, Camera = true, Object = true };
                if (InInputSystem(owner) && symbol.Name == "current" && (owner.Name == "Mouse" || owner.Name == "Pointer" || owner.Name == "Touchscreen"))
                    return new Screenish { Object = true, Device = true };
                // `Vector3.up`, `Vector2.zero`: a value of Unity's math, the same on every machine
                if (IsUnity(owner) && ScreenMath.Contains(owner.Name) && (symbol is IPropertySymbol || symbol is IFieldSymbol))
                    return ScreenConstant;
                return null;
            }
            // `this.cam`: the field, as `cam`
            if (access.Expression is ThisExpressionSyntax && symbol is IFieldSymbol)
                return Screened(access.Name, m);
            var on = Screened(access.Expression, m);
            if (on == null || symbol == null)
                return null;
            if (on.Object)
            {
                if (on.Camera && !on.Place && symbol is IPropertySymbol its && its.Name == "transform" && IsTransformType(its.Type))
                    return new Screenish { Leaf = true, Camera = true, Object = true, Place = true, Field = on.Field, Kept = on.Kept };
                if (on.Place && SpinNames.Contains(symbol.Name) && !PlaceWritten(access))
                {
                    bool local = symbol.Name.StartsWith("local", StringComparison.Ordinal);
                    return new Screenish
                    {
                        Leaf = true, Camera = true, Turned = true, Field = on.Field, Kept = on.Kept,
                        Spin = symbol.Name == "localRotation" ? "rotation" : symbol.Name == "localEulerAngles" ? "eulerAngles" : symbol.Name,
                        SpinOf = ScreenCSharp(access.Expression, m) + (local ? ".localRotation" : ".rotation"),
                    };
                }
                if (on.Camera && symbol is IPropertySymbol asked && (on.Place ? CameraPlaces : CameraValues).Contains(asked.Name) && !PlaceWritten(access))
                    return new Screenish { Leaf = true, Camera = true, Field = on.Field, Kept = on.Kept };
                if (on.Device && symbol.Name == "position")
                    return new Screenish { Object = true, Control = true, Pointer = true };
                // A touch screen's primary touch, whose `position` is where it is; a finger's place (Identity.Touch)
                if (on.Device && symbol.Name == "primaryTouch")
                    return new Screenish { Object = true, Device = true };
                if (on.Finger && (symbol.Name == "position" || symbol.Name == "rawPosition"))
                    return new Screenish { Leaf = true, Pointer = true };
                if (on.Control && (symbol.Name == "x" || symbol.Name == "y"))
                    return new Screenish { Object = true, Control = true, Pointer = true };
                return null;
            }
            // `rotation.eulerAngles`, and a number of a vector the angles say (`forward.y`)
            if (on.Spin == "rotation" && symbol.Name == "eulerAngles")
                return new Screenish { Leaf = true, Camera = on.Camera, Pointer = on.Pointer, Sized = on.Sized, Turned = true, Field = on.Field, Kept = on.Kept, Spin = "eulerAngles", SpinOf = on.SpinOf };
            if (on.Spin != null && on.Spin != "rotation" && on.Part == null && (symbol.Name == "x" || symbol.Name == "y" || symbol.Name == "z"))
                return new Screenish { Leaf = true, Camera = on.Camera, Pointer = on.Pointer, Sized = on.Sized, Turned = true, Field = on.Field, Kept = on.Kept, Spin = on.Spin, SpinOf = on.SpinOf, Part = symbol.Name };
            // A ray's direction is as long as one: two angles
            if (symbol.Name == "direction" && symbol.ContainingType is INamedTypeSymbol cast && cast.Name == "Ray" && IsUnity(cast))
                return new Screenish { Leaf = true, Camera = on.Camera, Pointer = on.Pointer, Sized = on.Sized, Turned = true, Field = on.Field, Kept = on.Kept, Spin = "forward", SpinOf = ScreenCSharp(access.Expression, m) + ".direction" };
            if ((symbol is IPropertySymbol || symbol is IFieldSymbol) && ScreenParts.Contains(symbol.Name) && symbol.ContainingType is INamedTypeSymbol part && IsUnity(part)
                && (part.Name == "Vector2" || part.Name == "Vector3" || part.Name == "Quaternion" || part.Name == "Ray"))
                return ScreenValue(on);
            return null;
        }

        Screenish ScreenCall(InvocationExpressionSyntax call, MemberAccessExpressionSyntax asked, IMethodSymbol method, CachedModel m)
        {
            if (IsGodot(method.ContainingType))
                return GodotScreenCall(call, asked.Expression, method, m);
            if (method.IsStatic)
                return method.ContainingType is INamedTypeSymbol owner && IsUnity(owner) && ScreenMath.Contains(owner.Name) ? ScreenArguments(call.ArgumentList, m, null) : null;
            var on = Screened(asked.Expression, m);
            if (on == null)
                return null;
            if (on.Object && on.Camera && (on.Place ? CameraPlaceAsks : CameraAsks).Contains(method.Name))
                return ScreenArguments(call.ArgumentList, m, on);
            if (on.Control && method.Name == "ReadValue" && call.ArgumentList.Arguments.Count == 0)
                return new Screenish { Leaf = true, Pointer = true };
            if (!on.Object && method.Name == "GetPoint" && method.ContainingType is INamedTypeSymbol ray && ray.Name == "Ray" && IsUnity(ray))
                return ScreenArguments(call.ArgumentList, m, on);
            return null;
        }

        readonly Dictionary<ILocalSymbol, ExpressionSyntax> screenLocals = new Dictionary<ILocalSymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);

        // What a local that names the camera, the pointer or the screen was given (`Vector3 at = Input.mousePosition;`,
        // `Camera cam = Camera.main;`), where that is all it is ever given: it is a name for that expression. Null for
        // any other local.
        ExpressionSyntax ScreenLocal(ILocalSymbol local)
        {
            if (screenLocals.TryGetValue(local, out var known))
                return known;
            screenLocals[local] = null;
            bool camera = IsCameraType(local.Type) || IsTransformType(local.Type) || IsGodotScreenObject(local.Type);
            if (!camera && ScreenPurrType(local.Type) == null || !(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared)
                || declared.Initializer == null || !(declared.Parent?.Parent is LocalDeclarationStatementSyntax))
                return null;
            var tree = ModelOf(declared);
            var value = declared.Initializer.Value;
            var what = Screened(value, tree);
            if (what == null || !what.Leaf)
                return null;
            // An action's read is named by its own local; what is worked out of one is the simulation's, unless the camera
            // is asked with it
            if (what.Mixed && (what.Read == null || !Same(tree.GetTypeInfo(value).Type, local.Type) && !OnlyForCamera(local, declared, tree)))
                return null;
            // What angles say is worked out once, in a local of the simulation's; `angles.y` alone stays one number
            if (what.Spin != null && !(what.Spin == "eulerAngles" && Same(tree.GetTypeInfo(value).Type, local.Type)))
                return null;
            var body = declared.Ancestors().FirstOrDefault(a => a is BaseMethodDeclarationSyntax || a is AccessorDeclarationSyntax || a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax);
            if (AssignedAgain(local, body ?? declared.Parent, tree))
                return null;
            // A camera or its Transform kept in a local is a name for it where it is only read; one that is changed, passed
            // on or compared is Unity's object, as `Camera.main` is there
            if (camera && !OnlyAsked(local, body ?? declared.Parent, tree))
                return null;
            screenLocals[local] = value;
            return value;
        }

        // `Vector3 at = point.ReadValue<Vector2>();`, another type than the action's: whether it is only what the camera is asked
        bool OnlyForCamera(ILocalSymbol local, SyntaxNode declared, CachedModel m)
        {
            var uses = ActionBody(declared)?.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local)).ToList();
            return uses != null && uses.Count > 0 && uses.All(id => id.Parent is ArgumentSyntax && ScreenUp(id) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax asked }
                && CameraAsks.Contains(asked.Name.Identifier.ValueText) && IsCameraType(m.GetTypeInfo(asked.Expression).Type));
        }

        // Whether every use of a local that keeps a camera or its Transform reads a value of it (`cam.aspect`,
        // `cam.transform.forward`), or names its Transform by another such local (`var eye = cam.transform;`)
        static bool OnlyAsked(ILocalSymbol local, SyntaxNode body, CachedModel m)
        {
            bool reads(ExpressionSyntax e, bool place)
            {
                if (!(e.Parent is MemberAccessExpressionSyntax asked && asked.Expression == e))
                    return place && e.Parent is EqualsValueClauseSyntax given && given.Parent is VariableDeclaratorSyntax named
                        && m.GetDeclaredSymbol(named) is ILocalSymbol other && !Same(other, local) && IsTransformType(other.Type) && OnlyAsked(other, body, m);
                string name = asked.Name.Identifier.ValueText;
                if (place)
                    return CameraPlaceAsks.Contains(name) || CameraPlaces.Contains(name) && !PlaceWritten(asked);
                return CameraAsks.Contains(name) || CameraValues.Contains(name) && !PlaceWritten(asked) || GodotScreenAsk(name) || name == "transform" && reads(asked, true);
            }
            return body.Under<IdentifierNameSyntax>().All(id => id.Identifier.ValueText != local.Name
                || !Same(m.GetSymbolInfo(id).Symbol, local) || reads(id, IsTransformType(local.Type)));
        }

        // Unity's methods that change the vector or the rotation they're called on
        static readonly HashSet<string> InPlace = new HashSet<string>(StringComparer.Ordinal) { "Normalize", "Set", "Scale", "SetLookRotation", "SetFromToRotation" };

        // Whether anything changes a local after it is declared: a set of it or of a part of it, `++`, `ref`, `out`, or
        // a method of the vector's that changes it in place (`forward.Normalize();`)
        static bool AssignedAgain(ILocalSymbol local, SyntaxNode body, CachedModel m)
        {
            bool isIt(ExpressionSyntax target)
            {
                var root = Strip(target);
                while (root is MemberAccessExpressionSyntax part)
                    root = Strip(part.Expression);
                return root is IdentifierNameSyntax id && id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local);
            }
            foreach (var node in body.DescendantNodes())
            {
                switch (node)
                {
                    case AssignmentExpressionSyntax set when isIt(set.Left) && !IsCallback(set, m):
                    case PrefixUnaryExpressionSyntax pre when (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression)) && isIt(pre.Operand):
                    case PostfixUnaryExpressionSyntax post when isIt(post.Operand):
                    case ArgumentSyntax given when !given.RefKindKeyword.IsKind(SyntaxKind.None) && isIt(given.Expression):
                    case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax asked && InPlace.Contains(asked.Name.Identifier.ValueText) && isIt(asked.Expression):
                        return true;
                }
            }
            return false;
        }

        readonly Dictionary<IFieldSymbol, (ExpressionSyntax main, string why, string how)> cameraFields = new Dictionary<IFieldSymbol, (ExpressionSyntax, string, string)>(SymbolEqualityComparer.Default);

        // The `Camera.main` a camera field of a simulated class is a name for, as tutorials keep it (`Camera cam;`,
        // `void Start() { cam = Camera.main; }`): where every assignment the game's code makes to it is `Camera.main`
        // (anywhere, `if (cam == null) cam = Camera.main;` and `cam ??= Camera.main;` among them), so it is that camera
        // or none. One Unity's Inspector shows (public, [SerializeField]) may be given another camera there, which the
        // code keeps unless its class's `Awake` or `Start` gives the field `Camera.main` as a statement of its own. Null for
        // any other, with `why` the field is no such name and `how` it becomes one, as the refusal says them.
        ExpressionSyntax CameraFieldMain(IFieldSymbol field, out string why, out string how)
        {
            if (!cameraFields.TryGetValue(field, out var found))
                cameraFields[field] = found = CameraFieldMainNew(field);
            why = found.why;
            how = found.how ?? $"set `{field.Name}` only to `{MainOf(field)}` (`{field.Name} = {MainOf(field)};` in `Start`)";
            return found.main;
        }

        static string MainOf(IFieldSymbol field) => IsTransformType(field.Type) ? "Camera.main.transform" : "Camera.main";

        readonly Dictionary<IFieldSymbol, bool> cameraPlaceFields = new Dictionary<IFieldSymbol, bool>(SymbolEqualityComparer.Default);

        // Whether the game's code gives a Transform field of a simulated class the camera's (`cam = Camera.main.transform;`)
        // anywhere: such a field is the camera's and no entity, as a camera field is. Refused where the simulation
        // reads it if it may be given another too (CameraFieldMain).
        bool IsCameraPlaceField(ISymbol symbol)
        {
            if (!(symbol is IFieldSymbol field) || field.IsStatic || !IsTransformType(field.Type) || !IsIdentity(field.ContainingType) || !ScreenAny())
                return false;
            if (cameraPlaceFields.TryGetValue(field, out var known))
                return known;
            cameraPlaceFields[field] = false;
            return cameraPlaceFields[field] = GameTreesOf(field).Any(tree => tree.All<AssignmentExpressionSyntax>().Any(set =>
                (Strip(set.Left) as IdentifierNameSyntax ?? (Strip(set.Left) as MemberAccessExpressionSyntax)?.Name as IdentifierNameSyntax)?.Identifier.ValueText == field.Name
                && Same(ModelOf(tree).GetSymbolInfo(Strip(set.Left)).Symbol, field) && IsCameraPlace(set.Right)));
        }

        // `Camera.main.transform`, and a name for it
        bool IsCameraPlace(ExpressionSyntax value) => Screened(Strip(value), ModelOf(value)) is Screenish what && what.Place;

        (ExpressionSyntax main, string why, string how) CameraFieldMainNew(IFieldSymbol field)
        {
            string at(SyntaxNode node)
            {
                var span = node.GetLocation().GetLineSpan();
                return System.IO.Path.GetFileName(span.Path) + " line " + (span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture);
            }
            bool isMain(ExpressionSyntax value) => IsTransformType(field.Type) ? IsCameraPlace(value) && !Screened(Strip(value), ModelOf(value)).Field : ModelOf(value).GetSymbolInfo(Strip(value)).Symbol is IPropertySymbol main && main.IsStatic && main.Name == "main"
                && main.ContainingType is INamedTypeSymbol owner && IsUnity(owner) && owner.Name == "Camera";
            bool serialized = Serialized(field, null);
            ExpressionSyntax first = null;
            bool replaced = false; // An Inspector's camera is replaced before the object's first frame
            string kept = null;    // ...or kept where it was given one: the first assignment that leaves it
            foreach (var declared in field.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>())
                if (declared.Initializer != null)
                    return (null, $"it's set to `{Brief(declared.Initializer.Value)}` where it's declared ({at(declared)})", null);
            foreach (var tree in GameTreesOf(field))
            {
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, ArgumentSyntax>())
                {
                    ExpressionSyntax target = node is AssignmentExpressionSyntax set ? set.Left : node is ArgumentSyntax given && !given.RefKindKeyword.IsKind(SyntaxKind.None) ? given.Expression : null;
                    if (target == null || !Same(m.GetSymbolInfo(Strip(target)).Symbol, field))
                        continue;
                    if (!(node is AssignmentExpressionSyntax assigned) || !(assigned.IsKind(SyntaxKind.SimpleAssignmentExpression) || assigned.IsKind(SyntaxKind.CoalesceAssignmentExpression)))
                        return (null, $"it's passed to code that can set it (`{Brief(node.Parent?.Parent as ExpressionSyntax ?? target)}`, {at(node)})", null);
                    if (Strip(assigned.Right).IsKind(SyntaxKind.NullLiteralExpression))
                        return (null, $"it's set to null (`{Brief(assigned)}`, {at(assigned)})", null);
                    if (!isMain(assigned.Right))
                        return (null, $"it's set to `{Brief(assigned.Right)}` ({at(assigned)})", null);
                    first = first ?? assigned.Right;
                    if (assigned.IsKind(SyntaxKind.SimpleAssignmentExpression) && StartGives(assigned, field, m))
                        replaced = true;
                    else if (kept == null)
                        kept = (assigned.Ancestors().TakeWhile(a => !(a is MemberDeclarationSyntax)).OfType<IfStatementSyntax>().FirstOrDefault() is IfStatementSyntax test
                            ? $"`if ({Brief(test.Condition)})`" : $"`{Brief(assigned)}`") + $" ({at(assigned)})";
                }
            }
            if (first == null)
                return (null, serialized ? "only the Inspector sets it" : "nothing sets it", null);
            if (serialized && !replaced)
                return (null, $"the Inspector can set it ({(field.DeclaredAccessibility == Accessibility.Public ? "it is public" : "it is [SerializeField]")}), and the code only sets it in {kept}",
                    $"hide `{field.Name}` from the Inspector ([NonSerialized] or private), or set it directly in `Start` (`{field.Name} = {MainOf(field)};`)");
            return (first, null, null);
        }

        // `Awake` or `Start` of the field's own class (marked or not) giving it a camera as a statement of its own: what
        // Unity runs before the object's first frame, whatever the Inspector gave it. Their forms, the class's [On<T>]
        // method of `EarlySpawned` or `Spawned` (`[On<Events.Spawned>] void OnSpawned()`, Identity.Forms), run as the entity
        // is spawned too. Wrapped where it stands, `View(() => cam = Camera.main);` as PCS0548's fix writes it in simulated
        // code, it is the View's statement (Identity.Apart)
        static bool StartGives(AssignmentExpressionSyntax assigned, IFieldSymbol field, CachedModel m)
        {
            SyntaxNode own = assigned;
            if ((assigned.Parent is LambdaExpressionSyntax alone && alone.ExpressionBody == assigned
                    || assigned.Parent is ExpressionStatementSyntax wrapped && wrapped.Parent is BlockSyntax body && body.Parent is LambdaExpressionSyntax)
                && assigned.FirstAncestorOrSelf<LambdaExpressionSyntax>().Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax view
                && IsViewCall(view, m, out _))
                own = view;
            var method = own.Parent is ExpressionStatementSyntax statement && statement.Parent is BlockSyntax block ? block.Parent as MethodDeclarationSyntax
                : own.Parent is ArrowExpressionClauseSyntax arrow ? arrow.Parent as MethodDeclarationSyntax : null;
            if (method == null || method.Modifiers.Any(SyntaxKind.StaticKeyword)
                || !(m.GetDeclaredSymbol(method) is IMethodSymbol declared) || !SymbolEqualityComparer.Default.Equals(declared.ContainingType, field.ContainingType))
                return false;
            if (method.ParameterList.Parameters.Count == 0)
                return method.Identifier.ValueText == "Awake" || method.Identifier.ValueText == "Start"
                    || OnEventType(declared) is INamedTypeSymbol zero && zero.Name is "EarlySpawned" or "Spawned" && IsPurrApi(zero);
            return declared.Parameters.Length == 1 && OnEventType(declared) is INamedTypeSymbol heard && heard.Name is "EarlySpawned" or "Spawned" && IsPurrApi(heard);
        }

        // What holds `e` as one of its parts, past the arguments it is among, and past the method's name it is asked
        // through (`Camera.main.ScreenPointToRay(...)` holds `Camera.main`)
        static ExpressionSyntax ScreenUp(ExpressionSyntax e)
        {
            SyntaxNode up = e.Parent;
            while (up is ArgumentSyntax || up is ArgumentListSyntax)
                up = up.Parent;
            if (up is MemberAccessExpressionSyntax asked && asked.Expression == e && asked.Parent is InvocationExpressionSyntax call && call.Expression == asked)
                return call;
            return up as ExpressionSyntax;
        }

        // Whether `e` is a screen local's value, which is no root: each use of the local is one
        bool IsScreenLocalValue(ExpressionSyntax e, CachedModel m) =>
            e.Parent is EqualsValueClauseSyntax given && given.Parent is VariableDeclaratorSyntax declared
            && m.GetDeclaredSymbol(declared) is ILocalSymbol local && ScreenLocal(local) == e;

        // Whether `e` is a root: the largest expression of the camera, the pointer and the screen, with a value the
        // input can carry
        bool IsScreenRoot(ExpressionSyntax e, CachedModel m)
        {
            var what = Screened(e, m);
            if (what == null || !what.Leaf || what.Object || what.Spin == null && ScreenPurrType(m.GetTypeInfo(e).Type) == null)
                return false;
            if (what.Mixed)
            {
                if (what.Read == null || e.Parent is ParenthesizedExpressionSyntax)
                    return false;
                SyntaxNode whole = e;
                for (var out_ = ScreenUp(e); out_ != null && Screened(out_, m) is Screenish of; out_ = ScreenUp(out_))
                {
                    if (!of.Mixed)
                        return false;
                    whole = out_;
                }
                return whole != e || !IsScreenLocalValue(e, m);
            }
            var up = ScreenUp(e);
            if (up != null && Screened(up, m) != null)
                return false;
            return !IsScreenLocalValue(e, m);
        }

        // Whether `e` is part of what this machine's camera and screen say (a root, or a screen local's value), which
        // the lowering reads its own way: the root it is in, or null where it is a local's value
        bool InScreen(ExpressionSyntax e, CachedModel m, out ExpressionSyntax root)
        {
            root = null;
            if (Screened(e, m) == null)
                return false;
            var top = e;
            for (var up = ScreenUp(top); up != null && Screened(up, m) != null; up = ScreenUp(top))
                top = up;
            if (IsScreenRoot(top, m))
            {
                root = top;
                return true;
            }
            if (Screened(top, m).Mixed)
                for (var part = e; part != null && Screened(part, m) != null; part = ScreenUp(part))
                {
                    if (IsScreenRoot(part, m))
                    {
                        root = part;
                        return true;
                    }
                    if (part.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax named } && m.GetDeclaredSymbol(named) is ILocalSymbol names && NamesAction(names))
                        return true;
                }
            return IsScreenLocalValue(top, m);
        }

        bool? screenAny;

        static readonly HashSet<string> ScreenWords = new HashSet<string>(StringComparer.Ordinal)
        {
            "mousePosition", "Camera", "Screen", "current", "GetTouch", "touches", "GetViewport", "GetGlobalMousePosition", "GetViewportRect",
        };

        // Whether the game's code names anything a root is made of: a game that doesn't is asked nothing more
        bool ScreenAny()
        {
            if (screenAny == null)
                screenAny = ActionsAny() || GameTrees(ScreenWords).Any(tree => tree.GetRoot().DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && ScreenWords.Contains(t.ValueText)));
            return screenAny.Value;
        }

        // Whether a member the study meets may be part of what the screen says: what a root is made of, and a local
        bool MayBeScreen(ISymbol member) =>
            member is ILocalSymbol || ReadsDevices(member) || ActionsAny() && member != null && !(member is INamespaceOrTypeSymbol)
            || member is IPropertySymbol read && read.IsStatic && read.ContainingType is INamedTypeSymbol owner && IsUnity(owner) && (owner.Name == "Screen" || owner.Name == "Camera")
            || member is IFieldSymbol field && (IsCameraType(field.Type) || IsTransformType(field.Type))
            || member?.ContainingType is INamedTypeSymbol godot && IsGodot(godot) && GodotMayBeScreen(member);

        // What to write for what `Camera.main.transform` is asked that the input doesn't carry; null where it's asked nothing
        string CameraPlaceAdvice(SyntaxNode asked, CachedModel m)
        {
            if (IsGodotHost || !ScreenAny())
                return null;
            var on = asked.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().FirstOrDefault(a => Screened(a.Expression, m) is Screenish what && what.Place);
            if (on == null)
                return null;
            string its = on.Expression.ToString(), value = (on.Parent as InvocationExpressionSyntax)?.ArgumentList.Arguments is { Count: 1 } one ? one[0].ToString() : "value";
            switch (on.Name.Identifier.ValueText)
            {
                case "TransformPoint": return $"Write `{its}.position + {its}.TransformDirection({value})`, which leaves the camera's scale out.";
                case "InverseTransformPoint": return $"Write `{its}.InverseTransformDirection({value} - {its}.position)`, which leaves the camera's scale out.";
                case "TransformVector": return $"Write `{its}.TransformDirection({value})`, which leaves the camera's scale out.";
                case "InverseTransformVector": return $"Write `{its}.InverseTransformDirection({value})`, which leaves the camera's scale out.";
            }
            return $"Of `{its}`, simulated code can read `position`, `rotation`, `eulerAngles`, `forward`, `right`, `up`, their `local` forms and the scales, and call `TransformDirection` and `InverseTransformDirection`.";
        }

        // Whether a member is of the player's camera or its Transform, `receiver` what it is asked of
        bool OfPlayersCamera(ExpressionSyntax node, ExpressionSyntax receiver, CachedModel m) =>
            !IsGodotHost && ScreenAny() && (Screened(node, m)?.Camera == true || receiver != null && Screened(receiver, m) is Screenish on && on.Camera && (on.Place || on.Spin != null));

        readonly Dictionary<ILocalSymbol, bool> devicesForScreen = new Dictionary<ILocalSymbol, bool>(SymbolEqualityComparer.Default);

        // Whether a local that names a device (`var mouse = Mouse.current;`) is used for nothing but what the screen
        // says (`mouse.position.ReadValue()` asked of the camera): no device is read through it
        bool DeviceForScreen(ILocalSymbol local)
        {
            if (devicesForScreen.TryGetValue(local, out var known))
                return known;
            devicesForScreen[local] = false;
            bool only = false;
            if (DeviceNamed(local) is ExpressionSyntax named && named.Ancestors().FirstOrDefault(a => a is BaseMethodDeclarationSyntax || a is AccessorDeclarationSyntax
                    || a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax) is SyntaxNode body)
            {
                var m = ModelOf(named);
                var uses = body.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local)).ToList();
                only = uses.Count > 0 && uses.All(id => InScreen(id, m, out _));
            }
            devicesForScreen[local] = only;
            return only;
        }

        // ---- The study: who asks, and who is handed the input ----

        // A member the study meets (Identity.Facts, Member): part of what the screen says, which no device read is
        bool LearnScreen(Facts f, SyntaxNode at, ISymbol member)
        {
            if (!MayBeScreen(member) || !(at is ExpressionSyntax e) || !ScreenAny())
                return false;
            // A method's name is judged with its call (`position.ReadValue` with `position.ReadValue()`)
            if (e.Parent is InvocationExpressionSyntax call && call.Expression == e)
                e = call;
            // `var mouse = Mouse.current;` whose every use is part of what the screen says reads no device itself
            if (e.Parent is EqualsValueClauseSyntax && e.Parent.Parent is VariableDeclaratorSyntax declared && f.Model.GetDeclaredSymbol(declared) is ILocalSymbol device
                && InInputSystem(device.Type))
                return DeviceForScreen(device);
            if (!InScreen(e, f.Model, out var root))
                return false;
            if (root != null)
            {
                f.ReadsScreen = true;
                f.ReadsActions |= Screened(root, f.Model).Mixed;
                f.ScreenAt = f.ScreenAt ?? root;
            }
            return true;
        }

        // Settle (Identity.Facts): the simulation's code is handed the input where it can be handed any devices; a
        // [View] method reads this machine's devices as it always has
        void SettleScreen(Facts f)
        {
            if (!f.ReadsScreen)
                return;
            if (f.Local && !f.Match)
            {
                f.ReadsDevices = true;
                f.DevicesAt = f.DevicesAt ?? f.ScreenAt;
                return;
            }
            // Code both a [View] method and the simulation's call is refused where it asks (ScreenRead)
            f.Screen = f.Screen || f.Match && !f.Local && NoDevices(f) == null;
        }

        // Reach (Identity.Facts): what a callee asks of the screen its caller hands on, as it does the devices
        bool ReachScreen(Facts f, Facts callee, CallSite site)
        {
            if (!callee.Screen || callee.Entry || callee.InputParameter != null || f.Screen || !f.Match || f.Local || NoDevices(f) != null || ForAnother(site, f))
                return false;
            f.Screen = true;
            f.ReadsActions |= callee.ReadsActions;
            return true;
        }

        // ---- The fields ----

        List<ScreenField> screenFields;

        // What each root reads of the input, `\u0001` where the input's name goes: a field (`\u0001.screen0`), a number of
        // one, or what its angles say
        Dictionary<SyntaxNode, string> screenReadAt;

        const string InputHere = "\u0001";

        readonly HashSet<string> readsSaid = new HashSet<string>(StringComparer.Ordinal);

        // The [Reads] of a field made for what the code reads, which a script that plays the game in its replay file calls
        // the field by: as the game wrote it, and where, when it wrote the same elsewhere for another
        string Reads(string written, string where)
        {
            string first = written.Length <= 160 ? written : written.Substring(0, char.IsHighSurrogate(written[159]) ? 159 : 160) + "...", said = first;
            for (int again = 1; !readsSaid.Add(said); again++)
                said = first + " (" + where + (again == 1 ? ")" : ", " + again.ToString(CultureInfo.InvariantCulture) + ")");
            return "[Reads(\"" + said.Replace("\\", "\\\\").Replace("\"", "\\\"") + "\")] ";
        }

        // An action's read, or the local that names one: where the read is written
        ExpressionSyntax ActionReadGiven(ExpressionSyntax e, CachedModel m) =>
            Strip(e) is IdentifierNameSyntax named && m.GetSymbolInfo(named).Symbol is ILocalSymbol local && ScreenLocal(local) is ExpressionSyntax given ? given : e;

        // Every root of the simulation's code, each the field it reads: found once, in the order of the files and of
        // the code in them, so the lowering and the generator name each alike. No number is sent twice: what a
        // rotation says in any of its forms is the angles those need, together, and a number of a vector that is sent
        // whole is read of it.
        void ScreenScan()
        {
            if (screenFields != null)
                return;
            screenFields = new List<ScreenField>();
            screenReadAt = new Dictionary<SyntaxNode, string>();
            var order = new Dictionary<SyntaxTree, int>();
            for (int i = 0; i < trees.Count; i++)
                order[trees[i]] = i;
            var roots = new List<(ExpressionSyntax At, Screenish What, CachedModel Model, string Text)>();
            foreach (var f in facts.Values.Where(f => f.Screen && f.Syntax != null)
                .OrderBy(f => order.TryGetValue(f.Syntax.SyntaxTree, out var i) ? i : int.MaxValue).ThenBy(f => f.Syntax.SpanStart))
            {
                var taken = new List<TextSpan>();
                foreach (var node in Seen(f))
                {
                    if (!(node is ExpressionSyntax e) || taken.Any(t => t.Contains(e.Span) && e.SyntaxTree == f.Syntax.SyntaxTree) || !IsScreenRoot(e, f.Model))
                        continue;
                    taken.Add(e.Span);
                    var what = Screened(e, f.Model);
                    if (what.Field || PixelKept(e, what, f.Model) != null)
                        continue;
                    if (what.Mixed)
                    {
                        var read = ActionReadGiven(e, f.Model);
                        screenReadAt[e] = ActionReadAt(what.Read, ModelOf(read), read);
                        continue;
                    }
                    // A Godot game's is worked out by the runner's GDScript (GodotScreenSampler)
                    roots.Add((e, what, f.Model, what.Spin != null ? null : IsGodotHost ? ScreenGd(e, f.Model) : ScreenCSharp(e, f.Model)));
                }
            }
            SampledScan(order); // What an input's own `Sample` reads of Godot's actions (Godot.InputMap)

            // The angles each rotation sends: those its whole reads need, and those its vectors' numbers need where the
            // angles are no more than the numbers would be (`forward.y` alone is one number, beside `forward` none)
            var angles = new Dictionary<string, int>(StringComparer.Ordinal);
            int AnglesSent(string of) => angles.TryGetValue(of, out var sent) ? sent : 0;
            // The camera's own rotation is all three, in every input already (PlayerCameraRead)
            if (!IsGodotHost) angles[CameraRotation] = 7;
            foreach (var (_, what, _, _) in roots)
                if (what.Spin != null && (what.Part == null || what.Spin == "eulerAngles"))
                    angles[what.SpinOf] = AnglesSent(what.SpinOf) | AnglesOf(what.Spin, what.Part);
            foreach (var (at, what, m, text) in roots)
                if (what.Spin == null && m.GetTypeInfo(at).Type?.Name == "Ray")
                    angles[text + ".direction"] = 3;
            foreach (var parts in roots.Where(r => r.What.Part != null && r.What.Spin != "eulerAngles").GroupBy(r => r.What.SpinOf).ToList())
            {
                int all = AnglesSent(parts.Key) | parts.Aggregate(0, (sum, r) => sum | AnglesOf(r.What.Spin, r.What.Part));
                if (Bits(all) - Bits(AnglesSent(parts.Key)) <= parts.Select(r => r.What.Spin + r.What.Part).Distinct().Count())
                    angles[parts.Key] = all;
            }

            var byText = new Dictionary<string, ScreenField>(StringComparer.Ordinal);
            var whole = new HashSet<string>(roots.Where(r => r.What.Spin == null && ScreenPurrType(r.Model.GetTypeInfo(r.At).Type) is "float2" or "float3").Select(r => r.Text), StringComparer.Ordinal);
            whole.UnionWith(roots.Where(r => r.What.Spin == null && r.Model.GetTypeInfo(r.At).Type?.Name == "Ray").Select(r => r.Text + ".origin"));
            foreach (var (e, what, m, text) in roots)
            {
                var span = e.GetLocation().GetLineSpan();
                string field(string csharp, string key, string purr, string type, string[] numbers)
                {
                    if (PlayerCameraRead(csharp) is string sent)
                        return sent;
                    if (!byText.TryGetValue(key, out var found))
                    {
                        found = new ScreenField
                        {
                            Name = "screen" + screenFields.Count.ToString(CultureInfo.InvariantCulture),
                            Purr = purr,
                            CSharp = csharp,
                            Type = type,
                            Written = string.Join(" ", e.ToString().Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)) + (key.EndsWith("#", StringComparison.Ordinal) ? ", as angles" : ""),
                            Where = System.IO.Path.GetFileName(span.Path) + " line " + (span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture),
                            Camera = what.Camera,
                            Numbers = numbers,
                        };
                        found.Reads = Reads(found.Written, found.Where);
                        byText[key] = found;
                        screenFields.Add(found);
                    }
                    return InputHere + "." + found.Name;
                }
                // The angles `of` sends: the field, with which it holds
                string turned(string of, out int sent)
                {
                    sent = AnglesSent(of);
                    string worked = "global::PurrNet.Cheetah.ScreenSampling.Angles(" + of + ")";
                    const string vector = "global::UnityEngine.Vector3";
                    if (Bits(sent) == 1)
                        return field(worked + (sent == 1 ? ".x" : sent == 2 ? ".y" : ".z"), of + "#", "float", "float", new[] { "" });
                    if (sent == 3)
                        return field(worked, of + "#", "float2", vector, new[] { ".x", ".y" });
                    sent = 7;
                    return field(worked, of + "#", "float3", vector, new[] { ".x", ".y", ".z" });
                }
                string forward(string of)
                {
                    string at = turned(of, out int sent);
                    return AnglesForward() + "(" + (sent == 3 ? at : at + ".xy") + ")";
                }
                if (what.Spin != null)
                {
                    string part = what.Part == null ? "" : "." + what.Part;
                    if (what.Part != null && what.Spin != "eulerAngles" && (AnglesSent(what.SpinOf) & AnglesOf(what.Spin, what.Part)) != AnglesOf(what.Spin, what.Part))
                    {
                        string number = (what.Spin == "forward" ? what.SpinOf.EndsWith(".direction", StringComparison.Ordinal) ? what.SpinOf : "(" + what.SpinOf + " * global::UnityEngine.Vector3.forward)"
                            : "(" + what.SpinOf + " * global::UnityEngine.Vector3." + what.Spin + ")") + part;
                        screenReadAt[e] = field(number, number, "float", "float", new[] { "" });
                        continue;
                    }
                    if (what.Spin == "forward")
                    {
                        screenReadAt[e] = forward(what.SpinOf) + part;
                        continue;
                    }
                    string said = turned(what.SpinOf, out int held);
                    string rotation = "quaternion.Euler(" + said + " * 0.017453292)";
                    screenReadAt[e] = what.Spin == "eulerAngles" ? Bits(held) == 1 ? said : said + part
                        : what.Spin == "rotation" ? rotation
                        : "Math.Rotate(" + rotation + ", " + (what.Spin == "right" ? "float3(1.0, 0.0, 0.0)" : "float3(0.0, 1.0, 0.0)") + ")" + part;
                    continue;
                }
                var its = m.GetTypeInfo(e).Type;
                string named = its.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
                string kind = ScreenPurrType(its);
                if (kind == "UnityRay")
                {
                    string origin = field(text + ".origin", text + ".origin", "float3", "global::UnityEngine.Vector3", ScreenNumbers("float3"));
                    UnityRayType(); // The physics' queries take it as it is (Lowerer.Unity.Physics.Queries)
                    screenReadAt[e] = "UnityRay { origin = " + origin + ", direction = " + forward(text + ".direction") + " }";
                    continue;
                }
                int dot = text.LastIndexOf('.');
                if (kind == "float" && dot > 0 && whole.Contains(text.Substring(0, dot)) && text.Substring(dot) is ".x" or ".y" or ".z")
                {
                    string of = text.Substring(0, dot);
                    var vector = Strip(e) is MemberAccessExpressionSyntax number ? m.GetTypeInfo(number.Expression).Type : null;
                    if (vector != null && ScreenPurrType(vector) is string vectorKind && vectorKind != "UnityRay")
                    {
                        screenReadAt[e] = field(of, of, vectorKind, vector.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat), ScreenNumbers(vectorKind)) + text.Substring(dot);
                        continue;
                    }
                }
                screenReadAt[e] = field(text, text, kind, named, ScreenNumbers(kind));
            }
        }

        // What the sampler would ask of the camera that every input carries already: read of
        // that, the owner's input's purrCamera, so it isn't sent twice. Rounded to a tenth of a millimetre and
        // 1/16777216 of a turn. A Godot game's are what the runner's sampler would work out
        // (ScreenGd): the 3D camera's clip planes, `Fov` and `Size`, as a camera kept by its height has them (Godot's
        // default): `Fov` vertical, `Size` the whole height where the input sends half (GDScript's _camera_sent is the same).
        const string CameraRotation = "camera.transform.rotation";
        string PlayerCameraRead(string csharp)
        {
            string of = InputHere + ".purrCamera)";
            if (IsGodotHost)
                switch (csharp)
                {
                    case "camera_3d.near": return "PurrCameraNear(" + of;
                    case "camera_3d.far": return "PurrCameraFar(" + of;
                    case "camera_3d.fov": return "PurrCameraFieldOfView(" + of;
                    case "camera_3d.size": return "(PurrCameraSize(" + of + " * 2.0)";
                    default: return null;
                }
            string Part(string whole, string purr)
            {
                if (csharp == whole)
                    return purr + of;
                if (csharp.Length == whole.Length + 2 && csharp.StartsWith(whole, StringComparison.Ordinal) && csharp[whole.Length] == '.'
                    && csharp[whole.Length + 1] is 'x' or 'y' or 'z')
                    return purr + of + csharp.Substring(whole.Length);
                return null;
            }
            switch (csharp)
            {
                case "camera.fieldOfView": return "PurrCameraFieldOfView(" + of;
                case "camera.aspect": return "PurrCameraAspect(" + of;
                case "camera.nearClipPlane": return "PurrCameraNear(" + of;
                case "camera.farClipPlane": return "PurrCameraFar(" + of;
                case "camera.orthographicSize": return "PurrCameraSize(" + of;
                case "camera.orthographic": return "PurrCameraOrthographic(" + of;
            }
            return Part("camera.transform.position", "PurrCameraPlace(")
                ?? Part("global::PurrNet.Cheetah.ScreenSampling.Angles(" + CameraRotation + ")", "PurrCameraDegrees(");
        }

        static int Bits(int angles) => (angles & 1) + (angles >> 1 & 1) + (angles >> 2 & 1);

        // The way two angles say: pitch and yaw in degrees, as Unity's `Quaternion.Euler(x, y, 0f) * Vector3.forward`
        string AnglesForward()
        {
            const string name = "UnityAnglesForward";
            if (!helpers.ContainsKey(name))
                helpers[name] = "// The way a pitch and a yaw in degrees look, as Unity's `Quaternion.Euler(x, y, 0f) * Vector3.forward`.\n"
                    + "float3 " + name + "(float2 angles)\n{\n    float2 turn = angles * 0.017453292;\n    float level = Math.Cos(turn.x);\n"
                    + "    return float3(Math.Sin(turn.y) * level, -Math.Sin(turn.x), Math.Cos(turn.y) * level);\n}\n";
            return name;
        }

        static string[] ScreenNumbers(string purr)
        {
            switch (purr)
            {
                case "float3": return new[] { ".x", ".y", ".z" };
                case "float2": return new[] { ".x", ".y" };
            }
            return new[] { "" };
        }

        // Where a place in the screen's pixels, with no camera between, is kept in the simulation's state: why that
        // means nothing there, and what to keep instead; null elsewhere
        static string PixelKept(ExpressionSyntax root, Screenish what, CachedModel m)
        {
            if (what.Camera || what.Sized || !what.Pointer || !(ScreenPurrType(m.GetTypeInfo(root).Type) is string type) || type != "float2" && type != "float3")
                return null;
            if (!(ScreenUp(root) is AssignmentExpressionSyntax set) || set.Right != root || !(m.GetSymbolInfo(Strip(set.Left)).Symbol is ISymbol kept) || !(kept is IFieldSymbol || kept is IPropertySymbol))
                return null;
            if (IsGodot(m.GetTypeInfo(root).Type))
                return $"`{root}` is in pixels of this player's screen, so `{kept.Name}` would mean nothing on other machines. "
                    + "Store a world position (`GetViewport().GetCamera3D().ProjectPosition(GetViewport().GetMousePosition(), 10f)`, or `GetGlobalMousePosition()` in 2D) or a fraction of the screen (`GetViewport().GetMousePosition() / GetViewport().GetVisibleRect().Size`).";
            return $"`{root}` is in pixels of this player's screen, so `{kept.Name}` would mean nothing on other machines. "
                + "Store a world position (`Camera.main.ScreenToWorldPoint(new Vector3(Input.mousePosition.x, Input.mousePosition.y, 10f))`) or a fraction of the screen (`Camera.main.ScreenToViewportPoint(Input.mousePosition)`).";
        }

        // ---- What Unity's side works out: the root as C# whose every name is whole ----

        string ScreenCSharp(ExpressionSyntax e, CachedModel m)
        {
            var constant = m.GetConstantValue(e);
            if (constant.HasValue)
                return ScreenConstantText(constant.Value);
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (ActionReadOf(e, m) is ActionRead acted)
                return ActionCSharp(acted, m);
            switch (e)
            {
                case ParenthesizedExpressionSyntax p:
                    return "(" + ScreenCSharp(p.Expression, m) + ")";
                case CastExpressionSyntax c:
                    return "((" + m.GetTypeInfo(c).Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ")" + ScreenCSharp(c.Expression, m) + ")";
                case IdentifierNameSyntax _ when symbol is ILocalSymbol local:
                {
                    var named = InInputSystem(local.Type) ? DeviceNamed(local) : IsUnityTouch(local.Type) ? FingerLocal(local, out _) : ScreenLocal(local);
                    var given = ModelOf(named);
                    // `Vector2 at = Input.mousePosition;`: the value as the local's type has it, whole where it is one
                    string value = ScreenCSharp(named, given);
                    if (!(named is InvocationExpressionSyntax || named is MemberAccessExpressionSyntax || named is ObjectCreationExpressionSyntax || named is ParenthesizedExpressionSyntax
                            || named is IdentifierNameSyntax || named is LiteralExpressionSyntax))
                        value = "(" + value + ")";
                    return Same(given.GetTypeInfo(named).Type, local.Type) || IsCameraType(local.Type)
                        ? value
                        : "((" + local.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ")" + value + ")";
                }
                // A camera field that is a name for `Camera.main` (CameraFieldMain)
                case IdentifierNameSyntax _ when symbol is IFieldSymbol kept && IsCameraType(kept.Type):
                    return "camera";
                case IdentifierNameSyntax _ when symbol is IFieldSymbol place && IsTransformType(place.Type):
                    return "camera.transform";
                case MemberAccessExpressionSyntax access when access.Expression is ThisExpressionSyntax && symbol is IFieldSymbol:
                    return ScreenCSharp(access.Name, m);
                case MemberAccessExpressionSyntax access when symbol != null && symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol owner:
                    if (IsUnityInput(owner) && symbol.Name == "mousePosition")
                        return "global::PurrNet.Cheetah.ScreenSampling.mousePosition";
                    if (IsUnity(owner) && owner.Name == "Camera" && symbol.Name == "main")
                        return "camera";
                    return owner.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + "." + symbol.Name;
                // A finger's place, as the runner read it this frame: the nth finger on the screen, the first to touch first (Identity.Touch)
                case MemberAccessExpressionSyntax access when symbol is IPropertySymbol finger && IsUnityTouch(finger.ContainingType):
                    return "global::PurrNet.Cheetah.ScreenSampling.TouchPosition(" + FingerScreenNumber(access.Expression, m).Value.ToString(CultureInfo.InvariantCulture) + ")";
                case MemberAccessExpressionSyntax access:
                    return ScreenCSharp(access.Expression, m) + "." + symbol.Name;
                case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax asked && symbol is IMethodSymbol method:
                {
                    // `Mouse.current.position.ReadValue()` and its parts: where the pointer is, as the runner read it
                    if (method.Name == "ReadValue" && Screened(asked.Expression, m) is Screenish control && control.Control)
                        return PointerText(asked.Expression, m);
                    string on = method.IsStatic ? method.ContainingType.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) : ScreenCSharp(asked.Expression, m);
                    return on + "." + method.Name + "(" + string.Join(", ", call.ArgumentList.Arguments.Select(a => ScreenCSharp(a.Expression, m))) + ")";
                }
                case ObjectCreationExpressionSyntax made:
                    return "new " + m.GetTypeInfo(made).Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + "(" + string.Join(", ", made.ArgumentList.Arguments.Select(a => ScreenCSharp(a.Expression, m))) + ")";
                case BinaryExpressionSyntax b:
                    return ScreenCSharp(b.Left, m) + " " + b.OperatorToken.Text + " " + ScreenCSharp(b.Right, m);
                case PrefixUnaryExpressionSyntax u:
                    return u.OperatorToken.Text + ScreenCSharp(u.Operand, m);
                case ConditionalExpressionSyntax c:
                    return ScreenCSharp(c.Condition, m) + " ? " + ScreenCSharp(c.WhenTrue, m) + " : " + ScreenCSharp(c.WhenFalse, m);
            }
            throw new InvalidOperationException("a part of the screen's expression that has no C#: " + e);
        }

        // `Mouse.current.position`, `Pointer.current.position.x`: where the runner read the pointer this frame
        string PointerText(ExpressionSyntax control, CachedModel m)
        {
            var e = Strip(control);
            if (e is IdentifierNameSyntax && m.GetSymbolInfo(e).Symbol is ILocalSymbol local && DeviceNamed(local) is ExpressionSyntax named)
                return PointerText(named, ModelOf(named));
            if (e is MemberAccessExpressionSyntax part && (part.Name.Identifier.ValueText == "x" || part.Name.Identifier.ValueText == "y"))
                return PointerText(part.Expression, m) + "." + part.Name.Identifier.ValueText;
            if (e is MemberAccessExpressionSyntax position && Strip(position.Expression) is ExpressionSyntax device)
            {
                if (device is IdentifierNameSyntax && m.GetSymbolInfo(device).Symbol is ILocalSymbol deviceLocal && DeviceNamed(deviceLocal) is ExpressionSyntax given)
                    device = given;
                var asked = ModelOf(device).GetSymbolInfo(device).Symbol as IPropertySymbol;
                // A touch screen's place is its primary touch's (Identity.Touch)
                string of = asked?.Name == "primaryTouch" ? "Touchscreen" : asked?.ContainingType.Name;
                return of == "Mouse" ? "((global::UnityEngine.Vector2)global::PurrNet.Cheetah.ScreenSampling.mousePosition)"
                    : of == "Touchscreen" ? "global::PurrNet.Cheetah.ScreenSampling.primaryTouchPosition"
                    : "global::PurrNet.Cheetah.ScreenSampling.pointerPosition";
            }
            throw new InvalidOperationException("a pointer's control that has no C#: " + control);
        }

        static string ScreenConstantText(object value)
        {
            switch (value)
            {
                case float f: return f.ToString("R", CultureInfo.InvariantCulture) + "f";
                case double d: return d.ToString("R", CultureInfo.InvariantCulture) + "d";
                case bool b: return b ? "true" : "false";
                case int i: return i.ToString(CultureInfo.InvariantCulture);
            }
            return Convert.ToString(value, CultureInfo.InvariantCulture);
        }

        // ---- A root, written ----

        // The game's own inputs (structs that implement IInput)
        List<INamedTypeSymbol> gameInputs;

        List<INamedTypeSymbol> GameInputs()
        {
            if (gameInputs != null)
                return gameInputs;
            gameInputs = new List<INamedTypeSymbol>();
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<StructDeclarationSyntax>())
                    if (m.GetDeclaredSymbol(declared) is INamedTypeSymbol type && Implements(type, "IInput") && !gameInputs.Any(known => Same(known, type)))
                        gameInputs.Add(type);
            }
            return gameInputs;
        }

        // The input the screen's fields go in: the game's own one, or, where it has none or several, the one made for them
        INamedTypeSymbol GameInput() => GameInputs().Count == 1 ? GameInputs()[0] : null;

        string ScreenInputType() => GameInput() is INamedTypeSymbol own ? Reference(own) : ScreenInputName;

        // The parameter a method the simulation runs or calls is handed the input by, where it reads the screen and
        // declares no input of its own
        string ScreenParameter(Facts f) => SampledNow(f) ? GodotActionSingleton + " " + SampledName : f.Screen && f.InputParameter == null ? ScreenInputType() + " " + f.ScreenName : null;

        // ...whether a call of one from the code being written is handed it, and what the call passes
        bool ScreenHanded(Facts callee) => SampledNow(code) ? callee.SampledReads : callee.Screen && callee.InputParameter == null;

        string ScreenPassed(Facts callee, SyntaxNode at)
        {
            if (SampledNow(code))
                return SampledName;
            if (code.Screen)
                return code.ScreenName;
            string reads = callee.ReadsActions ? "player input" : "the player's camera and screen";
            RefuseAt(at, "PCS0510", NoDevices(code) is string why
                ? $"`{callee.Method.Name}` reads {reads}, and `{code.Method.Name}` {why}"
                : $"`{callee.Method.Name}` reads {reads}, which `{code.Method.Name}` can't pass to it. Read them in `{callee.Method.Name}`'s caller and pass the value in.");
            return "default";
        }

        // A root of the simulation's code: the field of the input it reads. Null for any other expression, and for a
        // root a [View] method reads (this machine's own, this frame's)
        string ScreenRead(ExpressionSyntax e)
        {
            if (!ScreenAny() || !IsScreenRoot(e, model))
                return null;
            string what = Brief(e);
            bool acts = Screened(e, model).Mixed;
            if (code == null && acts)
                return ReadOutside(e, what);
            if (code == null)
                return RefuseAt(e, "PCS0521", $"`{what}` reads the player's camera and screen, which only a method can do. Move it into a method, out of the property, operator or constant.");
            if (OnThisMachine)
                return null;
            var asked = Screened(e, model);
            if (acts && SampledNow(code))
                return SampledRead(e, what);
            if (acts && ActionReadRefused(e, what) is string refused)
                return RefuseAt(e, "PCS0510", refused);
            if (asked.Field)
            {
                CameraFieldMain(asked.Kept, out var notMain, out var mainBy);
                return RefuseAt(e, "PCS0510", $"Simulated code can only read `Camera.main`, and `{asked.Kept.Name}` may be another camera: {notMain}. Use `Camera.main`, or {mainBy}.");
            }
            if (code.Entry && Has(code.Method, "Command"))
                return RefuseAt(e, "PCS0510", $"`{what}` can't be read in a [Command]. Read it where you call the command and pass it in: `{code.Method.Name}({what})`, with `[Command] void {code.Method.Name}({model.GetTypeInfo(e).Type?.Name} place, [Sender] PlayerID sender = default)`.");
            if (NoDevices(code) is string why)
                return RefuseAt(e, "PCS0510", $"`{what}` reads the player's camera and screen, and `{code.Method.Name}` {why}");
            if (code.Local)
                return RefuseAt(e, "PCS0510", $"`{code.Method.Name}` is called by both a [View] method and simulated code, so it can't read `{what}`. Read it in each caller and pass the value in.");
            if (!code.Screen)
                return RefuseAt(e, "PCS0510", $"`{what}` can't be read here. Read it in the body of `{code.Method.Name}` and keep it in a local.");
            if (PixelKept(e, asked, model) is string kept)
                return RefuseAt(e, "PCS0510", kept);
            ScreenScan();
            if (!screenReadAt.TryGetValue(e, out var read))
                return RefuseAt(e, "PCS0510", $"`{what}` can't be read here. Read it in the body of `{code.Method.Name}` and keep it in a local.");
            ScreenDeclarations();
            return read.Replace(InputHere, code.ScreenName);
        }

        // `Camera.main.transform.TransformDirection(move)` of a value of the simulation's: turned by the rotation the
        // input sends (TurnedBy). Null for any other call.
        string ScreenTurn(InvocationExpressionSyntax call)
        {
            if (!ScreenAny() || !(call.Expression is MemberAccessExpressionSyntax asked) || !(Screened(asked.Expression, model) is Screenish on) || on.Spin == null)
                return null;
            string turn = ScreenRead(asked.Expression);
            if (turn == null)
                return null;
            var given = call.ArgumentList.Arguments;
            string vector = given.Count == 1 ? Expression(given[0].Expression) : "float3(" + string.Join(", ", given.Select(a => Expression(a.Expression))) + ")";
            return "Math.Rotate(" + (asked.Name.Identifier.ValueText == "TransformDirection" ? turn : "Math.Inverse(" + turn + ")") + ", " + vector + ")";
        }

        // `Vector3 at = Input.mousePosition;`: a name for what the screen says, no statement of the simulation's
        bool ScreenStatement(StatementSyntax s) =>
            s is LocalDeclarationStatementSyntax d && ScreenAny() && d.Declaration.Variables.Count == 1 && model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol local
            && (InInputSystem(local.Type) ? DeviceForScreen(local) : ScreenLocal(local) != null || NamesAction(local));

        // ---- The declarations ----

        bool screenDeclared;

        // The local singleton that keeps what this machine's camera and screen say, and the input made for it where the
        // game has none of its own (the game's own gets the fields: ScreenFieldsOf)
        void ScreenDeclarations()
        {
            if (screenDeclared)
                return;
            screenDeclared = true;
            ScreenScan();
            if (screenFields.Count > 0)
                ScreenSingletonText();
            if (actionFields.Count > 0)
                ActionSingletonText();
            // (actions only a `Sample` reads are of the game's own inputs, and none is made for them)
            if (GameInput() != null || screenFields.Count == 0 && actionFields.Count > 0 && !SentActions.Any())
                return;
            var input = new StringBuilder();
            input.Append(!SentActions.Any() ? "// The player's input, made for what the code asks of the camera and the screen: each where it is, so a guess keeps it.\n"
                : "// The player's input, made for what the code reads of the Input " + (IsGodotHost ? "Map" : "System") + "'s actions" + (screenFields.Count == 0 ? ".\n" : " and asks of the camera and the screen.\n"));
            input.Append("input " + ScreenInputName + "\n{\n");
            foreach (var field in screenFields)
                input.Append("    " + field.Reads + "[Absolute] " + field.Purr + " " + field.Name + ";\n");
            foreach (var line in SentActions.SelectMany(ActionInput))
                input.Append("    " + line + "\n");
            input.Append("\n    Sample(" + ScreenSources("screen", "actions") + ")\n    {\n");
            foreach (var field in screenFields)
                input.Append("        " + field.Name + " = screen." + field.Name + ";\n");
            foreach (var line in SentActions.SelectMany(field => ActionSample(field, "actions")))
                input.Append("        " + line + "\n");
            input.Append("    }\n}\n");
            helpers[ScreenInputName] = input.ToString();
        }

        // What a Sample is handed of this machine's, by the names given
        string ScreenSources(string screen, string actions) =>
            string.Join(", ", new[] { screenFields.Count > 0 ? ScreenSingletonName + " " + screen : null, SentActions.Any() ? ActionSingletonName + " " + actions : null }.Where(s => s != null));

        void ScreenSingletonText()
        {
            var text = new StringBuilder();
            text.Append("// What the simulation's code asks of the player's camera and screen, worked out on the player's machine each frame\n");
            text.Append(IsGodotHost ? "// (the runner's sampler, godot.json's \"screen\") and sent as the player's input: the owner's for an\n"
                : "// (Unity's side: what the generator writes, ScreenSampling) and sent as the player's input: the owner's for an\n");
            text.Append("// object a player owns, the host's for one nobody owns.\n");
            text.Append("local singleton " + ScreenSingletonName + "\n{\n");
            foreach (var field in screenFields)
                text.Append("    // " + field.Written.Replace("\n", " ") + " (" + field.Where + ")" + (IsGodotHost ? ", worked out as `" + field.CSharp + "`" : "")
                    + "\n    " + field.Purr + " " + field.Name + ";\n");
            text.Append("}\n");
            helpers[ScreenSingletonName] = text.ToString();
        }

        // The game's own input, declared (Declarations, Data): whether it carries the screen's fields, which it has
        // even where it has nothing else
        bool ScreenFieldsIn(INamedTypeSymbol type, string kind) => kind == "input" && Same(type, GameInput()) && ScreenAsked();

        // ...the fields after its own, and a Sample that copies them where it has none
        void ScreenFieldsOf(INamedTypeSymbol type, string kind, bool hasSample)
        {
            if (!ScreenFieldsIn(type, kind))
                return;
            if (screenFields.Count > 0)
                Line(1, "// What the code asks of the player's camera and screen (" + ScreenSingletonName + ")");
            foreach (var field in screenFields)
                Line(1, field.Reads + "[Absolute] " + field.Purr + " " + field.Name + ";");
            if (SentActions.Any())
                Line(1, "// The Input " + (IsGodotHost ? "Map" : "System") + "'s actions the code reads (" + ActionSingletonName + ")");
            foreach (var line in SentActions.SelectMany(ActionInput))
                Line(1, line);
            if (hasSample)
                return;
            output.Append('\n');
            Line(1, "Sample(" + ScreenSources("purrScreen", "purrActions") + ")");
            Line(1, "{");
            foreach (var field in screenFields)
                Line(2, field.Name + " = purrScreen." + field.Name + ";");
            foreach (var line in SentActions.SelectMany(field => ActionSample(field, "purrActions")))
                Line(2, line);
            Line(1, "}");
        }

        // ...its own Sample, handed the local singletons too: those the fields are copied of, and the actions it reads itself
        string ScreenSampled(INamedTypeSymbol type, IMethodSymbol method, string parameters)
        {
            if (method.Name != "Sample")
                return parameters;
            string sources = ScreenFieldsIn(type, "input") ? ScreenSources("purrScreen", SampledName) : "", own = GodotActionSingleton + " " + SampledName;
            if (code != null && SampledNow(code) && !sources.EndsWith(own, StringComparison.Ordinal))
                sources += (sources.Length == 0 ? "" : ", ") + own;
            return sources.Length == 0 ? parameters : (parameters.Length == 0 ? "" : parameters + ", ") + sources;
        }

        // ...which copies the fields first: `body` is where its lines start, the first its opening brace
        void ScreenSampleCopies(INamedTypeSymbol type, IMethodSymbol method, int body)
        {
            if (method.Name != "Sample" || !ScreenFieldsIn(type, "input"))
                return;
            int after = -1;
            for (int i = body; i < output.Length; i++)
                if (output[i] == '\n')
                {
                    after = i + 1;
                    break;
                }
            var copies = new StringBuilder();
            foreach (var field in screenFields)
                copies.Append("        " + field.Name + " = purrScreen." + field.Name + ";\n");
            foreach (var line in SentActions.SelectMany(field => ActionSample(field, "purrActions")))
                copies.Append("        " + line + "\n");
            WriteOver(after, 0, copies.ToString());
        }

        // Whether the simulation's code asks the screen anything: the fields are found, and declared
        bool ScreenAsked()
        {
            ScreenScan();
            if (screenFields.Count == 0 && !SentActions.Any())
                return false;
            ScreenDeclarations();
            return true;
        }

        // ---- What the generator writes Unity's side from ----

        /// <summary>
        /// What a compilation's simulated code asks of the player's camera and screen, from the study alone: each field
        /// of the input, with the C# Unity's side works it out with. Nothing is lowered.
        /// </summary>
        internal static ScreenStudy ScreenFields(Compilation compilation, CancellationToken cancel)
        {
            var reading = new Reading(compilation, null, false, cancel);
            Read(reading);
            return Studying(() => new Lowerer(reading.Compilation, null, false, models: reading.Models) { cancel = cancel }, lowerer =>
            {
                lowerer.Prefabs();
                lowerer.Objects();
                lowerer.DataFields();
                lowerer.TileFields();
                lowerer.Study();
            }).ScreenStudied();
        }

        // `, "sampler": "<hash>"` for `<assembly>.identities.json`: a match that plays can't take in code that asks
        // other things of the player's machine than the sampler Unity loaded (Editor/PurrLive.cs). Its comments hold
        // lines of the C#, which change with any edit.
        string SamplerKey()
        {
            var study = ScreenStudied();
            if (!study.Any)
                return "";
            var code = Generator.ScreenSource(compilation.AssemblyName ?? "Game", study).Split('\n').Where(line => !line.TrimStart().StartsWith("//", StringComparison.Ordinal));
            using (var sha = System.Security.Cryptography.SHA256.Create())
                return ",\n  \"sampler\": " + Json(Convert.ToBase64String(sha.ComputeHash(Encoding.UTF8.GetBytes(string.Join("\n", code)))));
        }

        ScreenStudy ScreenStudied()
        {
            // (a Godot game's is the runner's: godot.json's "screen" and "actions")
            if (IsGodotHost)
                return new ScreenStudy();
            ScreenScan();
            return new ScreenStudy { Fields = screenFields, Actions = actionFields, Sources = actionSources, Kept = actionKeptOrder };
        }
    }
}
