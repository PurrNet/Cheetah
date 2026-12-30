// What Godot C#'s simulated code asks of the player's camera and screen:
// Identity.Screen's rule with Godot's names. `GetViewport().GetCamera3D().ProjectRayOrigin(
// GetViewport().GetMousePosition())` in a [Simulate] method is the camera of the player who owns the node, through
// that player's pointer, worked out on their machine each frame and sent as their input. The GDScript front end lowers
// the same names the same way (godot/addons/purr/build/purr_lower_ctx.gd, _screenish), and the runner works the
// values out with the same sampler: GDScript, compiled as the game loads, from godot.json's "screen" (purr_runner.gd).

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
        const string GodotScreenSingleton = "GodotScreen";
        const string GodotScreenInput = "GodotInput";

        // Camera3D's asks of a place on the screen or in the world, and what it is that is no object
        static readonly HashSet<string> GodotCamera3DAsks = new HashSet<string>(StringComparer.Ordinal)
        {
            "ProjectRayOrigin", "ProjectRayNormal", "ProjectLocalRayNormal", "ProjectPosition", "UnprojectPosition", "IsPositionBehind",
        };
        static readonly HashSet<string> GodotCamera3DValues = new HashSet<string>(StringComparer.Ordinal) { "Fov", "Near", "Far", "Size", "HOffset", "VOffset" };

        // PlayerCamera's members by Godot's names, the simulation's PurrPlayerCamera's fields
        static readonly Dictionary<string, string> GodotPlayerCamera = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Position"] = "position", ["Rotation"] = "rotation", ["Fov"] = "fieldOfView", ["Aspect"] = "aspect",
            ["Near"] = "nearClipPlane", ["Far"] = "farClipPlane", ["Orthographic"] = "orthographic", ["Size"] = "orthographicSize",
        };

        // ...Camera2D's
        static readonly HashSet<string> GodotCamera2DAsks = new HashSet<string>(StringComparer.Ordinal) { "GetScreenCenterPosition", "GetTargetPosition" };
        static readonly HashSet<string> GodotCamera2DValues = new HashSet<string>(StringComparer.Ordinal) { "Zoom", "Offset" };

        // The viewport's
        static readonly HashSet<string> GodotViewportAsks = new HashSet<string>(StringComparer.Ordinal) { "GetCamera3D", "GetCamera2D", "GetMousePosition", "GetVisibleRect" };

        // A vector's methods whose answer is a value of the same machine's
        static readonly HashSet<string> GodotVectorAsks = new HashSet<string>(StringComparer.Ordinal)
        {
            "Normalized", "Abs", "Floor", "Ceil", "Round", "Sign", "DirectionTo", "Lerp", "LimitLength", "Rotated", "Snapped", "Clamp",
            "Length", "LengthSquared", "Dot", "DistanceTo", "DistanceSquaredTo", "Angle", "AngleTo", "Aspect",
        };

        // Whether a local's type is one of Godot's that only names what the screen says (`var camera = GetViewport().GetCamera3D();`)
        static bool IsGodotScreenObject(ITypeSymbol type) =>
            type is INamedTypeSymbol t && IsGodot(t) && (t.Name == "Viewport" || t.Name == "Camera3D" || t.Name == "Camera2D" || t.Name == "Rect2");

        // ...and whether a member asked of such a local keeps it one
        static bool GodotScreenAsk(string name) =>
            GodotCamera3DAsks.Contains(name) || GodotCamera3DValues.Contains(name) || GodotCamera2DAsks.Contains(name) || GodotCamera2DValues.Contains(name)
            || GodotViewportAsks.Contains(name);

        // Whether a member of Godot's the study meets may be part of what the screen says
        static bool GodotMayBeScreen(ISymbol member) =>
            member.Name == "GetViewport" || member.Name == "GetGlobalMousePosition" || member.Name == "GetViewportRect" || GodotScreenAsk(member.Name);

        static bool IsGodotVector(INamedTypeSymbol type) => type.Name == "Vector2" || type.Name == "Vector3";

        // A call of Godot's: `receiver` null or `this` where the node asks its own
        Screenish GodotScreenCall(InvocationExpressionSyntax call, ExpressionSyntax receiver, IMethodSymbol method, CachedModel m)
        {
            var owner = method.ContainingType;
            int count = call.ArgumentList.Arguments.Count;
            if (method.IsStatic)
                return owner.Name == "Mathf" || IsGodotVector(owner) ? ScreenArguments(call.ArgumentList, m, null) : null;
            if (receiver == null || receiver is ThisExpressionSyntax)
            {
                if (count != 0)
                    return null;
                if (method.Name == "GetViewport" && owner.Name == "Node")
                    return new Screenish { Object = true, Viewport = true };
                // Where the pointer is in the canvas's world: through its 2D camera
                if (method.Name == "GetGlobalMousePosition" && owner.Name == "CanvasItem")
                    return new Screenish { Leaf = true, Pointer = true, Camera = true };
                if (method.Name == "GetViewportRect" && owner.Name == "CanvasItem")
                    return new Screenish { Object = true, Rect = true };
                return null;
            }
            var on = Screened(receiver, m);
            if (on == null)
                return null;
            if (on.Object && on.Viewport && count == 0)
                switch (method.Name)
                {
                    case "GetCamera3D":
                    case "GetCamera2D":
                        return new Screenish { Leaf = true, Camera = true, Object = true };
                    case "GetMousePosition":
                        return new Screenish { Leaf = true, Pointer = true };
                    case "GetVisibleRect":
                        return new Screenish { Object = true, Rect = true };
                }
            if (on.Object && on.Camera && (owner.Name == "Camera3D" && GodotCamera3DAsks.Contains(method.Name) || owner.Name == "Camera2D" && GodotCamera2DAsks.Contains(method.Name)))
                return ScreenArguments(call.ArgumentList, m, on);
            if (!on.Object && IsGodotVector(owner) && GodotVectorAsks.Contains(method.Name))
                return ScreenArguments(call.ArgumentList, m, on);
            return null;
        }

        // A member of Godot's that is no call
        Screenish GodotScreenMember(MemberAccessExpressionSyntax access, ISymbol symbol, CachedModel m)
        {
            var owner = symbol.ContainingType;
            bool value = symbol is IPropertySymbol || symbol is IFieldSymbol;
            if (symbol.IsStatic)
                return value && (owner.Name == "Mathf" || IsGodotVector(owner)) ? ScreenConstant : null;
            if (access.Expression is ThisExpressionSyntax)
                return null;
            var on = Screened(access.Expression, m);
            if (on == null || !value)
                return null;
            if (on.Object)
            {
                if (on.Rect && symbol.Name == "Size")
                    return new Screenish { Leaf = true, Sized = true };
                if (on.Camera && (owner.Name == "Camera3D" && GodotCamera3DValues.Contains(symbol.Name) || owner.Name == "Camera2D" && GodotCamera2DValues.Contains(symbol.Name)))
                    return new Screenish { Leaf = true, Camera = true };
                return null;
            }
            return IsGodotVector(owner) && (symbol.Name == "X" || symbol.Name == "Y" || symbol.Name == "Z") ? ScreenValue(on) : null;
        }

        // ---- What the runner works out: the root as GDScript ----

        // `viewport`, `mouse`, `camera_3d` and `camera_2d` are the sampler's (GodotScreenSampler)
        string ScreenGd(ExpressionSyntax e, CachedModel m)
        {
            var constant = m.GetConstantValue(e);
            if (constant.HasValue)
                return GdConstant(constant.Value);
            var symbol = m.GetSymbolInfo(e).Symbol;
            switch (e)
            {
                case ParenthesizedExpressionSyntax p:
                    return "(" + ScreenGd(p.Expression, m) + ")";
                case CastExpressionSyntax c:
                {
                    string inner = ScreenGd(c.Expression, m);
                    string to = ScreenPurrType(m.GetTypeInfo(c).Type);
                    return to == "int" || to == "float" ? to + "(" + inner + ")" : inner;
                }
                case IdentifierNameSyntax _ when symbol is ILocalSymbol local:
                {
                    var named = ScreenLocal(local);
                    string value = ScreenGd(named, ModelOf(named));
                    return named is InvocationExpressionSyntax || named is MemberAccessExpressionSyntax || named is ObjectCreationExpressionSyntax
                        || named is ParenthesizedExpressionSyntax || named is IdentifierNameSyntax || named is LiteralExpressionSyntax ? value : "(" + value + ")";
                }
                case MemberAccessExpressionSyntax access when symbol != null && symbol.IsStatic:
                    // `Vector3.Up` is GDScript's `Vector3.UP`
                    return symbol.ContainingType.Name + "." + GdSnake(symbol.Name).ToUpperInvariant();
                case MemberAccessExpressionSyntax access when symbol != null:
                    return ScreenGd(access.Expression, m) + "." + GdSnake(symbol.Name);
                case InvocationExpressionSyntax call when symbol is IMethodSymbol method:
                {
                    string args = string.Join(", ", call.ArgumentList.Arguments.Select(a => ScreenGd(a.Expression, m)));
                    var receiver = call.Expression is MemberAccessExpressionSyntax asked ? asked.Expression : null;
                    if (method.IsStatic)
                        // Mathf's are GDScript's global functions (`Mathf.Clamp` is `clamp`)
                        return (method.ContainingType.Name == "Mathf" ? "" : method.ContainingType.Name + ".") + GdSnake(method.Name) + "(" + args + ")";
                    if (receiver == null || receiver is ThisExpressionSyntax)
                        switch (method.Name)
                        {
                            case "GetViewport": return "viewport";
                            case "GetGlobalMousePosition": return "(viewport.get_canvas_transform().affine_inverse() * mouse)";
                            case "GetViewportRect": return "viewport.get_visible_rect()";
                        }
                    if (Screened(receiver, ModelOf(receiver)) is Screenish on && on.Viewport)
                        switch (method.Name)
                        {
                            case "GetCamera3D": return "camera_3d";
                            case "GetCamera2D": return "camera_2d";
                            case "GetMousePosition": return "mouse";
                        }
                    return ScreenGd(receiver, m) + "." + GdSnake(method.Name) + "(" + args + ")";
                }
                case ObjectCreationExpressionSyntax made:
                    return m.GetTypeInfo(made).Type.Name + "(" + string.Join(", ", made.ArgumentList.Arguments.Select(a => ScreenGd(a.Expression, m))) + ")";
                case BinaryExpressionSyntax b:
                {
                    string op = b.OperatorToken.Text == "&&" ? "and" : b.OperatorToken.Text == "||" ? "or" : b.OperatorToken.Text;
                    return ScreenGd(b.Left, m) + " " + op + " " + ScreenGd(b.Right, m);
                }
                case PrefixUnaryExpressionSyntax u:
                    return (u.OperatorToken.Text == "!" ? "not " : u.OperatorToken.Text) + ScreenGd(u.Operand, m);
                case ConditionalExpressionSyntax c:
                    return "(" + ScreenGd(c.WhenTrue, m) + " if " + ScreenGd(c.Condition, m) + " else " + ScreenGd(c.WhenFalse, m) + ")";
            }
            throw new InvalidOperationException("a part of the screen's expression that has no GDScript: " + e);
        }

        static string GdConstant(object value)
        {
            switch (value)
            {
                case float f:
                {
                    string text = f.ToString("R", CultureInfo.InvariantCulture);
                    return text.Contains('.') || text.Contains('E') || text.Contains('N') || text.Contains('I') ? text : text + ".0";
                }
                case double d:
                {
                    string text = d.ToString("R", CultureInfo.InvariantCulture);
                    return text.Contains('.') || text.Contains('E') || text.Contains('N') || text.Contains('I') ? text : text + ".0";
                }
                case bool b: return b ? "true" : "false";
                // An action's name (`Input.GetVector("left", ...)`), quoted as C# quotes it
                case string s: return SymbolDisplay.FormatLiteral(s, true);
            }
            return Convert.ToString(value, CultureInfo.InvariantCulture);
        }

        // Godot's C# name as GDScript has it: `ProjectRayOrigin` project_ray_origin, `GetCamera3D` get_camera_3d, `HOffset` h_offset
        static string GdSnake(string name)
        {
            var text = new StringBuilder(name.Length + 8);
            for (int i = 0; i < name.Length; i++)
            {
                char c = name[i];
                if (i > 0)
                {
                    char before = name[i - 1];
                    bool next = i + 1 < name.Length && char.IsLower(name[i + 1]);
                    if (char.IsUpper(c) && (char.IsLower(before) || char.IsUpper(before) && next) || char.IsDigit(c) && char.IsLetter(before))
                        text.Append('_');
                }
                text.Append(char.ToLowerInvariant(c));
            }
            return text.ToString();
        }

        // ---- The sampler ----

        /// <summary>
        /// godot.json's "screen": the GDScript the runner works the fields out with each frame, as the GDScript front end
        /// writes it (purr_lower.gd, screen_sampler), as JSON; null where the code asks nothing of the screen.
        /// </summary>
        internal string GodotScreenSampler()
        {
            if (screenFields == null || screenFields.Count == 0)
                return null;
            bool asks3D = screenFields.Any(f => f.CSharp.Contains("camera_3d"));
            bool asks2D = screenFields.Any(f => f.CSharp.Contains("camera_2d"));
            var src = new List<string> { "extends Object", "", "", "static func sample(viewport: Viewport, mouse: Vector2, into: PackedFloat32Array) -> int:" };
            if (asks3D)
            {
                src.Add("\tvar camera_3d := viewport.get_camera_3d()");
                src.Add("\tif camera_3d == null:\n\t\tinto.fill(0.0)\n\t\treturn 1");
            }
            if (asks2D)
            {
                src.Add("\tvar camera_2d := viewport.get_camera_2d()");
                src.Add("\tif camera_2d == null:\n\t\tinto.fill(0.0)\n\t\treturn 2");
            }
            int at = 0;
            foreach (var f in screenFields)
            {
                src.Add("\t# " + f.Written + " (" + f.Where + ")");
                src.Add("\tvar " + f.Name + " = " + f.CSharp);
                if (f.Purr == "bool")
                    src.Add("\tinto[" + at++ + "] = 1.0 if " + f.Name + " else 0.0");
                else if (f.Numbers.Length == 1)
                    src.Add("\tinto[" + at++ + "] = float(" + f.Name + ")");
                else
                    foreach (var part in f.Numbers)
                        src.Add("\tinto[" + at++ + "] = " + f.Name + part);
            }
            src.Add("\treturn 0");
            string source = string.Join("\n", src) + "\n";
            return "{\"singleton\": \"" + GodotScreenSingleton + "\", \"numbers\": " + at.ToString(CultureInfo.InvariantCulture) + ", \"source\": " + JsonText(source) + "}";
        }

        static string JsonText(string text)
        {
            var json = new StringBuilder(text.Length + 16).Append('"');
            foreach (char c in text)
                switch (c)
                {
                    case '"': json.Append("\\\""); break;
                    case '\\': json.Append("\\\\"); break;
                    case '\n': json.Append("\\n"); break;
                    case '\r': json.Append("\\r"); break;
                    case '\t': json.Append("\\t"); break;
                    default:
                        if (c < ' ')
                            json.Append("\\u").Append(((int)c).ToString("x4", CultureInfo.InvariantCulture));
                        else
                            json.Append(c);
                        break;
                }
            return json.Append('"').ToString();
        }
    }
}
