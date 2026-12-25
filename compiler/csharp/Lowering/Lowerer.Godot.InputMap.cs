// Godot's InputMap in simulated C#: `Input.IsActionPressed("fire")` reads what the
// project binds to the name in Project Settings > Input Map, which Godot keeps in project.godot's [input] section.
//
// An action the code reads is functions of the devices (`Godot.Actions.fire.Held/Down/Up/Strength/Raw`), one part for
// each event the action has: a key, a mouse button, a pad's button, or a stick's or trigger's direction past the
// action's deadzone. A name the project has no action of is refused where it is read. The `ui_*` actions are Godot's
// own, which project.godot only holds where the project changes them. C# with no project.godot above it (a test, an
// example) has the usual names bound to the usual keys (ActionsWithNoProject), and any other name to nothing.
//
// Which of the devices' an event is comes from the table the GDScript front end reads (purr_inputs.txt), and the
// functions are the ones it writes (godot/addons/purr/build/purr_lower_inputs.gd): an action is one text in both.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        enum GodotEventKind { Key, Mouse, PadButton, PadAxis, Other }

        struct GodotInputEvent
        {
            public GodotEventKind Kind;
            public int Code;        // A Godot.Key, MouseButton, JoyButton or JoyAxis
            public int Side;        // A modifier key's KeyLocation: 0 either side's, 1 the left one, 2 the right one
            public double Value;    // An axis's direction
        }

        sealed class GodotInputAction
        {
            public double Deadzone = 0.5; // Godot's where the action says none
            public readonly List<GodotInputEvent> Events = new List<GodotInputEvent>();
        }

        const int GodotSpecialKey = 1 << 22; // Godot's keys with no character: KEY_SPECIAL

        static GodotInputEvent KeyEvent(int code, int side = 0) => new GodotInputEvent { Kind = GodotEventKind.Key, Code = code, Side = side };
        static GodotInputEvent MouseEvent(int button) => new GodotInputEvent { Kind = GodotEventKind.Mouse, Code = button };
        static GodotInputEvent PadEvent(int button) => new GodotInputEvent { Kind = GodotEventKind.PadButton, Code = button };
        static GodotInputEvent AxisEvent(int axis, double value) => new GodotInputEvent { Kind = GodotEventKind.PadAxis, Code = axis, Value = value };

        static GodotInputAction ActionOf(params GodotInputEvent[] events)
        {
            var action = new GodotInputAction();
            action.Events.AddRange(events);
            return action;
        }

        // Godot's own actions, as every project has them (the text editing ones apart)
        static readonly Dictionary<string, GodotInputAction> GodotOwnActions = new Dictionary<string, GodotInputAction>(StringComparer.Ordinal)
        {
            ["ui_accept"] = ActionOf(KeyEvent(GodotSpecialKey + 5), KeyEvent(GodotSpecialKey + 6), KeyEvent(32), PadEvent(0)),
            ["ui_select"] = ActionOf(KeyEvent(32), PadEvent(3)),
            ["ui_cancel"] = ActionOf(KeyEvent(GodotSpecialKey + 1), PadEvent(1)),
            ["ui_focus_next"] = ActionOf(KeyEvent(GodotSpecialKey + 2)),
            ["ui_left"] = ActionOf(KeyEvent(GodotSpecialKey + 15), PadEvent(13), AxisEvent(0, -1)),
            ["ui_right"] = ActionOf(KeyEvent(GodotSpecialKey + 17), PadEvent(14), AxisEvent(0, 1)),
            ["ui_up"] = ActionOf(KeyEvent(GodotSpecialKey + 16), PadEvent(11), AxisEvent(1, -1)),
            ["ui_down"] = ActionOf(KeyEvent(GodotSpecialKey + 18), PadEvent(12), AxisEvent(1, 1)),
            ["ui_page_up"] = ActionOf(KeyEvent(GodotSpecialKey + 19)),
            ["ui_page_down"] = ActionOf(KeyEvent(GodotSpecialKey + 20)),
            ["ui_home"] = ActionOf(KeyEvent(GodotSpecialKey + 13)),
            ["ui_end"] = ActionOf(KeyEvent(GodotSpecialKey + 14)),
        };

        // The usual names where the C# is in no Godot project: a test's and an example's
        static GodotInputAction ActionWithNoProject(string name)
        {
            switch (name)
            {
                case "left": case "move_left":
                    return ActionOf(KeyEvent('A'), KeyEvent(GodotSpecialKey + 15));
                case "right": case "move_right":
                    return ActionOf(KeyEvent('D'), KeyEvent(GodotSpecialKey + 17));
                case "up": case "move_up": case "move_forward":
                    return ActionOf(KeyEvent('W'), KeyEvent(GodotSpecialKey + 16));
                case "down": case "move_down": case "move_back":
                    return ActionOf(KeyEvent('S'), KeyEvent(GodotSpecialKey + 18));
                case "fire": case "shoot": case "attack":
                    return ActionOf(KeyEvent(32), MouseEvent(1));
                case "jump":
                    return ActionOf(KeyEvent(32));
                default:
                    return new GodotInputAction();
            }
        }

        // ---- The project's own ----

        Dictionary<string, GodotInputAction> godotInputMap; // The project's actions; null where the C# is in no project

        // The [input] of the project.godot the lowering was handed (GodotProjectFile)
        Dictionary<string, GodotInputAction> GodotInputMap()
        {
            if (godotInputMap == null && inputManager != null)
                godotInputMap = GodotInputSection(inputManager);
            return godotInputMap;
        }

        // `fire={ "deadzone": 0.2, "events": [Object(InputEventKey,"physical_keycode":32,...), ...] }`, as Godot writes it
        static Dictionary<string, GodotInputAction> GodotInputSection(string text)
        {
            var actions = new Dictionary<string, GodotInputAction>(StringComparer.Ordinal);
            var section = Regex.Match(text, @"^\[input\][ \t]*\r?$", RegexOptions.Multiline);
            if (!section.Success)
                return actions;
            int at = section.Index + section.Length;
            while (true)
            {
                while (at < text.Length && char.IsWhiteSpace(text[at]))
                    at++;
                if (at >= text.Length || text[at] == '[')
                    return actions;
                if (text[at] == ';') // A comment
                {
                    int next = text.IndexOf('\n', at);
                    at = next < 0 ? text.Length : next;
                    continue;
                }
                int equals = text.IndexOf('=', text[at] == '"' ? AfterQuoted(text, at) : at);
                if (equals < 0)
                    return actions;
                string name = text.Substring(at, equals - at).Trim();
                if (name.Length >= 2 && name[0] == '"')
                    name = Regex.Replace(name.Substring(1, name.Length - 2), @"\\(.)", "$1");
                int end = ValueEnd(text, equals + 1);
                actions[name] = GodotActionParsed(text.Substring(equals + 1, end - equals - 1));
                at = end;
            }
        }

        static int AfterQuoted(string text, int at)
        {
            for (at++; at < text.Length && text[at] != '"'; at++)
                if (text[at] == '\\')
                    at++;
            return Math.Min(at + 1, text.Length);
        }

        // Where a value ends: where the bracket it starts with closes, or at its line's end
        static int ValueEnd(string text, int at)
        {
            int depth = 0;
            while (at < text.Length)
            {
                char c = text[at];
                if (c == '"')
                {
                    at = AfterQuoted(text, at);
                    continue;
                }
                at++;
                if (c == '{' || c == '[' || c == '(')
                    depth++;
                else if (c == '}' || c == ']' || c == ')')
                {
                    if (--depth <= 0)
                        return at;
                }
                else if (c == '\n' && depth == 0)
                    return at;
            }
            return at;
        }

        static GodotInputAction GodotActionParsed(string value)
        {
            var action = new GodotInputAction();
            int events = value.IndexOf("\"events\"", StringComparison.Ordinal);
            action.Deadzone = NumberIn(events < 0 ? value : value.Substring(0, events), "deadzone", 0.5);
            foreach (Match match in Regex.Matches(value, @"Object\(\s*(\w+)\s*,"))
            {
                string said = value.Substring(match.Index, ValueEnd(value, match.Index) - match.Index);
                int field(string name) => (int)NumberIn(said, name, 0);
                switch (match.Groups[1].Value)
                {
                    case "InputEventKey":
                    {
                        int key = field("physical_keycode");
                        if (key == 0) key = field("keycode");
                        if (key == 0) key = field("key_label");
                        action.Events.Add(KeyEvent(key, field("location")));
                        break;
                    }
                    case "InputEventMouseButton":
                        action.Events.Add(MouseEvent(field("button_index")));
                        break;
                    case "InputEventJoypadButton":
                        action.Events.Add(PadEvent(field("button_index")));
                        break;
                    case "InputEventJoypadMotion":
                        action.Events.Add(AxisEvent(field("axis"), NumberIn(said, "axis_value", 0)));
                        break;
                    default:
                        action.Events.Add(new GodotInputEvent { Kind = GodotEventKind.Other });
                        break;
                }
            }
            return action;
        }

        static double NumberIn(string value, string name, double otherwise)
        {
            var match = Regex.Match(value, "\"" + name + "\"\\s*:\\s*(-?[0-9.]+(?:[eE][-+]?[0-9]+)?)");
            return match.Success && double.TryParse(match.Groups[1].Value, NumberStyles.Float, CultureInfo.InvariantCulture, out var number) ? number : otherwise;
        }

        // ---- What the simulation's devices have of Godot's ----

        // By kind of input ("key", "mouse", "button", "axis") and Godot's number: what the devices have for it. The file
        // is the GDScript lowering's too, embedded here (the projects' EmbeddedResource)
        static readonly Lazy<Dictionary<string, Dictionary<int, string[]>>> GodotInputs = new Lazy<Dictionary<string, Dictionary<int, string[]>>>(() =>
        {
            var table = new Dictionary<string, Dictionary<int, string[]>>(StringComparer.Ordinal);
            using (var file = new StreamReader(typeof(Lowerer).Assembly.GetManifestResourceStream("purr_inputs.txt")))
                while (file.ReadLine() is string line)
                {
                    var row = line.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
                    if (row.Length < 4 || row[0] == "#")
                        continue;
                    if (!table.TryGetValue(row[0], out var kind))
                        table[row[0]] = kind = new Dictionary<int, string[]>();
                    kind[int.Parse(row[2], CultureInfo.InvariantCulture)] = row.Skip(3).ToArray();
                }
            return table;
        });

        static string[] GodotInput(string kind, int number) =>
            GodotInputs.Value[kind].TryGetValue(number, out var parts) ? parts : Array.Empty<string>();

        // A Godot key by its number, as Purr's keyboard has it: a modifier is either side's unless the event says one
        static string[] GodotKeyParts(int key, int side = 0)
        {
            var parts = GodotInput("key", key);
            return side != 0 && parts.Length == 2 ? new[] { parts[side - 1] } : parts;
        }

        // The buttons of the devices an event is
        static IEnumerable<string> GodotButtons(GodotInputEvent e)
        {
            switch (e.Kind)
            {
                case GodotEventKind.Key: return GodotKeyParts(e.Code, e.Side).Select(key => "devices.keyboard." + key);
                case GodotEventKind.Mouse: return GodotInput("mouse", e.Code).Select(button => "devices.mouse." + button);
                case GodotEventKind.PadButton: return GodotInput("button", e.Code).Select(button => "devices.gamepad." + button);
                default: return Array.Empty<string>();
            }
        }

        // ...or a stick's or a trigger's way, 0 to 1. Godot's stick y is down and Purr's up; a trigger is pulled one way
        static string GodotAxisPart(GodotInputEvent e)
        {
            if (e.Kind != GodotEventKind.PadAxis || e.Value == 0)
                return null;
            var ways = GodotInput("axis", e.Code);
            int way = e.Value > 0 ? 0 : 1;
            if (way >= ways.Length)
                return null;
            return ways[way][0] == '-' ? "-devices.gamepad." + ways[way].Substring(1) : "devices.gamepad." + ways[way];
        }

        // ---- The actions the code reads ----

        GodotInputAction GodotActionNamed(string name)
        {
            var project = GodotInputMap();
            if (project != null && project.TryGetValue(name, out var own) || GodotOwnActions.TryGetValue(name, out own))
                return own;
            return project == null ? ActionWithNoProject(name) : null;
        }

        // An action named by an argument: its functions' name, or null, with the refusal said, where it is none the
        // simulation can read. `edge`: what is asked is the tick it goes down or up.
        string GodotActionRead(ExpressionSyntax at, string what, bool edge = false)
        {
            if (!(model.GetConstantValue(at).Value is string name))
            {
                RefuseAt(at, "PCS0522", $"`{what}` needs a constant action name in simulated code, like `\"fire\"` or a `const string`.");
                return null;
            }
            var action = GodotActionNamed(name);
            if (action == null)
            {
                var there = GodotInputMap().Keys.OrderBy(n => n, StringComparer.Ordinal).ToList();
                RefuseAt(at, "PGC0006", $"The project's Input Map has no action \"{name}\""
                    + (there.Count == 0 ? " (project.godot's [input] holds none)" : ": it has " + string.Join(", ", there.Take(20).Select(n => "\"" + n + "\"")) + (there.Count > 20 ? " and more" : ""))
                    + ". Add it in Project Settings > Input Map, or use an existing one.");
                return null;
            }
            bool buttons = action.Events.Any(e => GodotButtons(e).Any()), axes = action.Events.Any(e => GodotAxisPart(e) != null);
            if (action.Events.Count > 0 && !buttons && !axes)
            {
                RefuseAt(at, "PGC0006", $"\"{name}\" isn't bound to an input the simulation can read. In Project Settings > Input Map, bind it to a key, a mouse button (not the wheel), or a gamepad button, stick or trigger.");
                return null;
            }
            if (edge && axes && !buttons)
            {
                RefuseAt(at, "PGC0006", $"`{what}` needs a button, but \"{name}\" is only bound to a stick or trigger. Bind a button, or compare: `bool held = Input.IsActionPressed(\"{name}\"); if (held && !wasHeld) ...; wasHeld = held;`.");
                return null;
            }
            godotActions.Add(name);
            return "Godot.Actions." + GodotActionId(name) + ".";
        }

        double GodotActionDeadzone(ExpressionSyntax at) =>
            model.GetConstantValue(at).Value is string name && GodotActionNamed(name) is GodotInputAction action ? action.Deadzone : 0.5;

        // An action's functions, as the GDScript lowering writes them (purr_lower_inputs.gd, code)
        void EmitGodotActionHelper(string name)
        {
            var action = GodotActionNamed(name);
            var buttons = action.Events.SelectMany(GodotButtons).Distinct().ToList();
            var axes = action.Events.Select(GodotAxisPart).Where(a => a != null).Distinct().ToList();
            string deadzone = GodotDeadzone(action.Deadzone);
            string any(string edge) => buttons.Count == 0 ? "false" : string.Join(" || ", buttons.Select(b => b + "." + edge));
            string raw = buttons.Count == 0 ? "0.0" : any("pressed") + " ? 1.0 : 0.0"; // No deadzone, for GetVector's own
            string strength = axes.Count == 0 ? "Held(devices) ? 1.0 : 0.0" : raw;
            foreach (var axis in axes)
            {
                strength = $"Math.Max({strength}, Godot.Axis({axis}, {deadzone}))";
                raw = $"Math.Max({raw}, Math.Clamp({axis}, 0.0, 1.0))";
            }
            var held = buttons.Select(b => b + ".pressed").Concat(axes.Select(a => $"Godot.AxisHeld({a}, {deadzone})")).ToList();
            helpers["godot action " + GodotActionId(name)] =
                $"// The project's InputMap action \"{new string(name.Select(c => char.IsControl(c) ? ' ' : c).ToArray())}\", as Godot's Input reads it\n" +
                $"namespace Godot.Actions.{GodotActionId(name)}\n" +
                "{\n" +
                $"    bool Held(Devices devices) {{ return {(held.Count == 0 ? "false" : string.Join(" || ", held))}; }}\n" +
                $"    bool Down(Devices devices) {{ return {any("down")}; }}\n" +
                $"    bool Up(Devices devices) {{ return {any("up")}; }}\n" +
                $"    float Strength(Devices devices) {{ return {strength}; }}\n" +
                $"    float Raw(Devices devices) {{ return {raw}; }}\n" +
                "}\n";
        }

        // A deadzone to four places, under 1: its axis has some way left
        static string GodotDeadzone(double deadzone) => Number(Math.Min(Math.Round(deadzone, 4), 0.99), true);

        // A name of its own for every action: what an identifier can't hold is its number
        static string GodotActionId(string action)
        {
            var sb = new StringBuilder(action.Length + 1);
            foreach (char c in action)
                if (c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_')
                    sb.Append(c);
                else
                    sb.Append("__").Append(((int)c).ToString("X4", CultureInfo.InvariantCulture));
            return sb.Length == 0 || char.IsDigit(sb[0]) ? "_" + sb : sb.ToString();
        }

        // ---- Godot.Input lowering ----

        string GodotInputCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string what = "Input." + method.Name;
            string dev = DevicesHere(call, what);
            if (dev == null) return "default";
            // The argument of the method's i-th parameter, named or in its place; null where it isn't given
            ExpressionSyntax at(int i) => call.ArgumentList.Arguments.FirstOrDefault(a => ParameterOf(a, method)?.Ordinal == i)?.Expression;
            switch (method.Name)
            {
                case "IsActionPressed":
                case "IsActionJustPressed":
                case "IsActionJustReleased":
                case "GetActionStrength":
                case "GetActionRawStrength":
                {
                    string read = method.Name switch { "IsActionPressed" => "Held", "IsActionJustPressed" => "Down", "IsActionJustReleased" => "Up", "GetActionStrength" => "Strength", _ => "Raw" };
                    return GodotActionRead(at(0), what, edge: read == "Down" || read == "Up") is string action ? $"{action}{read}({dev})" : "default";
                }
                case "GetAxis":
                {
                    string neg = GodotActionRead(at(0), what), pos = GodotActionRead(at(1), what);
                    return neg == null || pos == null ? "default" : $"({pos}Strength({dev}) - {neg}Strength({dev}))";
                }
                case "GetVector":
                {
                    var names = Enumerable.Range(0, 4).Select(i => GodotActionRead(at(i), what)).ToArray();
                    if (names.Contains(null))
                        return "default";
                    // One round deadzone for the whole stick: the one given, or the four actions' average
                    double deadzone = -1;
                    if (at(4) is ExpressionSyntax given)
                    {
                        if (!(model.GetConstantValue(given).Value is object number))
                            return RefuseAt(given, "PCS0522", "`Input.GetVector`'s deadzone must be a constant: `Input.GetVector(\"left\", \"right\", \"up\", \"down\", 0.2f)`.");
                        deadzone = Convert.ToDouble(number, CultureInfo.InvariantCulture);
                    }
                    if (deadzone < 0)
                        deadzone = Enumerable.Range(0, 4).Sum(i => GodotActionDeadzone(at(i))) / 4;
                    return $"Godot.Vector(float2({names[1]}Raw({dev}) - {names[0]}Raw({dev}), {names[3]}Raw({dev}) - {names[2]}Raw({dev})), {GodotDeadzone(deadzone)})";
                }
                case "IsKeyPressed":
                case "IsPhysicalKeyPressed":
                {
                    var keys = GodotConstant(at(0), "Key") is int key ? GodotKeyParts(key) : Array.Empty<string>();
                    if (keys.Length == 0)
                        return RefuseAt(at(0), "PCS0522", $"`{what}` needs a constant keyboard `Godot.Key`, like `Key.W` or `Key.Space`.");
                    string held = string.Join(" || ", keys.Select(k => $"{dev}.keyboard.{k}.pressed"));
                    return keys.Length == 1 ? held : "(" + held + ")";
                }
                case "IsMouseButtonPressed":
                {
                    string button = GodotConstant(at(0), "MouseButton") is int index ? GodotInput("mouse", index).FirstOrDefault() : null;
                    if (button == null)
                        return RefuseAt(at(0), "PCS0522", "`Input.IsMouseButtonPressed` needs a constant `Godot.MouseButton`: `Left`, `Right`, `Middle`, `Xbutton1` or `Xbutton2`.");
                    return $"{dev}.mouse.{button}.pressed";
                }
            }
            return Refused(call, $"`Godot.Input.{method.Name}` isn't supported in simulated code. Use an action, like `IsActionPressed` or `GetVector`, or `IsKeyPressed` or `IsMouseButtonPressed`.");
        }

        // A constant of one of Godot's enums: its number
        int? GodotConstant(ExpressionSyntax e, string type)
        {
            if (e == null || !(model.GetTypeInfo(e).Type is INamedTypeSymbol named) || named.Name != type || !IsGodot(named))
                return null;
            return model.GetConstantValue(e).Value is object value ? (int)Convert.ToInt64(value, CultureInfo.InvariantCulture) : (int?)null;
        }
    }
}
