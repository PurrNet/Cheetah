// The project's own buttons and axes by name.
//
// `Input.GetButtonDown("Sprint")` and `Input.GetAxisRaw("Strafe")` read what the project's Input Manager says of the
// name (ProjectSettings/InputManager.asset): every entry of that name, by its buttons, its axis, its dead zone, its
// sensitivity and whether it is inverted, as Unity reads them together. A name is read through functions of its own,
// `UnityEngine.Axes.<name>.Held/Down/Up/Raw(devices)`, which read the buttons and the parts of the devices its entries
// name and nothing else, so the input sends those and no other.
//
// Where the C# is a folder's (`purr-cs <folder>`), the lowering writes the functions itself, from the folder's
// ProjectSettings/InputManager.asset or, with none, Unity's defaults (what a new project's file holds). In a Unity
// project the lowering writes the calls alone and its facts file lists each name and how the code reads it; purr's
// build (compiler/cli/unity_input.inc) reads the project's file and writes the same functions into Unity.purr, and
// refuses a name the project has none of. The facts carry what the build needs to read the file as the lowering does:
// the key names the devices have, the parts of the devices a mouse's and a joystick's axes are, and Unity's defaults.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // One of the Input Manager's entries. A name may have several, which Unity reads together: a button is held
        // where any of their buttons is, and an axis is the entry's value furthest from 0.
        sealed class AxisEntry
        {
            public string Name = "", Negative = "", Positive = "", AltNegative = "", AltPositive = "";
            public double Dead, Sensitivity = 1;
            public bool Invert;
            public int Type, Axis, JoyNum;  // Type: 0 a key or a mouse button, 1 the mouse's movement, 2 a joystick's axis
        }

        static AxisEntry Entry(string name, string negative, string positive, string altNegative, string altPositive, double dead, double sensitivity, bool invert, int type, int axis) =>
            new AxisEntry { Name = name, Negative = negative, Positive = positive, AltNegative = altNegative, AltPositive = altPositive, Dead = dead, Sensitivity = sensitivity, Invert = invert, Type = type, Axis = axis };

        // Unity's defaults, in their order: what ProjectSettings/InputManager.asset holds in a new project (Unity 6000.0's,
        // read from one it wrote)
        static readonly AxisEntry[] UnityDefaultAxes =
        {
            Entry("Horizontal", "left", "right", "a", "d", 0.001, 3, false, 0, 0),
            Entry("Vertical", "down", "up", "s", "w", 0.001, 3, false, 0, 0),
            Entry("Fire1", "", "left ctrl", "", "mouse 0", 0.001, 1000, false, 0, 0),
            Entry("Fire2", "", "left alt", "", "mouse 1", 0.001, 1000, false, 0, 0),
            Entry("Fire3", "", "left shift", "", "mouse 2", 0.001, 1000, false, 0, 0),
            Entry("Jump", "", "space", "", "", 0.001, 1000, false, 0, 0),
            Entry("Mouse X", "", "", "", "", 0, 0.1, false, 1, 0),
            Entry("Mouse Y", "", "", "", "", 0, 0.1, false, 1, 1),
            Entry("Mouse ScrollWheel", "", "", "", "", 0, 0.1, false, 1, 2),
            Entry("Horizontal", "", "", "", "", 0.19, 1, false, 2, 0),
            Entry("Vertical", "", "", "", "", 0.19, 1, true, 2, 1),
            Entry("Fire1", "", "joystick button 0", "", "", 0.001, 1000, false, 0, 0),
            Entry("Fire2", "", "joystick button 1", "", "", 0.001, 1000, false, 0, 0),
            Entry("Fire3", "", "joystick button 2", "", "", 0.001, 1000, false, 0, 0),
            Entry("Jump", "", "joystick button 3", "", "", 0.001, 1000, false, 0, 0),
            Entry("Submit", "", "return", "", "joystick button 0", 0.001, 1000, false, 0, 0),
            Entry("Submit", "", "enter", "", "space", 0.001, 1000, false, 0, 0),
            Entry("Cancel", "", "escape", "", "joystick button 1", 0.001, 1000, false, 0, 0),
        };

        // The parts of the devices the mouse's and a joystick's axes are, by the number the Input Manager gives the axis
        // (0 is its "X axis", 2 its "3rd axis"), with the sign that makes them Unity's: a joystick's Y axes are down where
        // the simulation's sticks are up. A compound one is written in parentheses where a sign or a sensitivity joins it.
        // A joystick's axes are an Xbox pad's on Windows, as Unity numbers them there (from memory of
        // Unity's table, not seen in an editor); Unity numbers some of them otherwise on other systems, and the
        // simulation reads one pad the same on every machine.
        static readonly (int Type, int Axis, string Read, int Sign, bool Compound)[] AxisParts =
        {
            (1, 0, "devices.mouse.delta.x", 1, false),
            (1, 1, "devices.mouse.delta.y", 1, false),
            (1, 2, "devices.mouse.scroll.y", 1, false),
            (2, 0, "devices.gamepad.leftStick.x", 1, false),
            (2, 1, "devices.gamepad.leftStick.y", -1, false),
            (2, 2, "devices.gamepad.leftTrigger - devices.gamepad.rightTrigger", 1, true),
            (2, 3, "devices.gamepad.rightStick.x", 1, false),
            (2, 4, "devices.gamepad.rightStick.y", -1, false),
            (2, 5, "(devices.gamepad.dpad.right.pressed ? 1.0 : 0.0) - (devices.gamepad.dpad.left.pressed ? 1.0 : 0.0)", 1, true),
            (2, 6, "(devices.gamepad.dpad.up.pressed ? 1.0 : 0.0) - (devices.gamepad.dpad.down.pressed ? 1.0 : 0.0)", 1, true),
            (2, 8, "devices.gamepad.leftTrigger", 1, false),
            (2, 9, "devices.gamepad.rightTrigger", 1, false),
        };

        // What to use of a mouse's and a joystick's axes, said where an entry names another
        const string MouseAxesThere = "Use the X axis, the Y axis or the 3rd (the wheel).";
        const string PadAxesThere = "Use the X and Y axes (left stick), the 3rd (both triggers), the 4th and 5th (right stick), the 6th and 7th (d-pad), or the 9th and 10th (left and right trigger).";

        // ...and the key names the devices have, said where an entry names another
        const string KeyNamesThere = "Use a keyboard key by Unity's name (\"space\", \"left shift\", \"[1]\" on the keypad), \"mouse 0\" to \"mouse 4\", or \"joystick button 0\" to \"joystick button 9\".";

        // ---- The names the code reads ----

        sealed class AxisRead
        {
            public string Name;
            public readonly SortedSet<string> Reads = new SortedSet<string>(StringComparer.Ordinal); // "down", "held", "raw", "up"
            public SyntaxNode At;                                                                    // The first read
        }

        readonly SortedDictionary<string, AxisRead> axisReads = new SortedDictionary<string, AxisRead>(StringComparer.Ordinal);

        const string AxisSpace = "UnityEngine.Axes";

        // A name's functions: a namespace of its own, its identifier a tag's (any text is a name the Input Manager takes)
        static string AxisFunctions(string name) => AxisSpace + "." + TagIdentifier(name);

        static string AxisReadName(string read) => read == "held" ? "Held" : read == "down" ? "Down" : read == "up" ? "Up" : "Raw";

        // `Input.GetButtonDown("Jump")`, `Input.GetAxisRaw("Strafe")`: the name's function. `read` is "held", "down",
        // "up" or "raw" (GetAxis and GetAxisRaw both). Where the C# is a folder's, a name its Input Manager has none of
        // is refused here; in a Unity project the build says it.
        string AxisNamed(InvocationExpressionSyntax call, string name, string read, string what)
        {
            if (!inProject)
            {
                var entries = ProjectAxes().Where(e => e.Name == name).ToList();
                if (entries.Count == 0)
                    return RefuseAt(call, "PCS0510", $"\"{name}\" isn't in {AxesSource}. {AxisNamesThere(ProjectAxes())}");
                if (read != "raw" && AxisAsButton(entries))
                    return RefuseAt(call, "PCS0510", $"\"{name}\" is an axis, not a button. Use `Input.GetAxisRaw(\"{name}\") > 0`.");
            }
            if (!axisReads.TryGetValue(name, out var record))
                axisReads[name] = record = new AxisRead { Name = name, At = call };
            record.Reads.Add(read);
            string devices = DevicesHere(call, what);
            return devices == null ? "default" : AxisFunctions(name) + "." + AxisReadName(read) + "(" + devices + ")";
        }

        // Whether Unity eases what the name's entries give, which `GetAxis` read raw doesn't: an axis keys pull both
        // ways. In a Unity project, whose file the build reads, Unity's defaults say it of their names and any other
        // is taken to be eased.
        bool AxisEased(string name)
        {
            var entries = (inProject ? UnityDefaultAxes : ProjectAxes()).Where(e => e.Name == name).ToList();
            return entries.Count == 0 ? inProject : entries.Any(e => e.Type == 0 && (e.Negative.Length > 0 || e.AltNegative.Length > 0));
        }

        // A name read as a button that is an axis: one of its entries has a button that pulls it down, or none has a
        // button at all
        static bool AxisAsButton(IList<AxisEntry> entries) =>
            entries.Any(e => e.Negative.Length > 0 || e.AltNegative.Length > 0) || !entries.Any(e => e.Positive.Length > 0 || e.AltPositive.Length > 0);

        static string AxisNamesThere(IEnumerable<AxisEntry> entries)
        {
            var names = entries.Select(e => e.Name).Distinct().Select(n => "\"" + n + "\"").ToList();
            return "Add it in Project Settings > Input Manager" + (names.Count == 0 ? "." : ", or use one of these: " + string.Join(", ", names) + ".");
        }

        // ---- The project's file, where the C# is a folder's ----

        AxisEntry[] projectAxes;

        string AxesSource => inputManager != null ? "ProjectSettings/InputManager.asset" : "Unity's default Input Manager";

        AxisEntry[] ProjectAxes()
        {
            if (projectAxes == null)
                projectAxes = inputManager != null ? ReadInputManager(inputManager).ToArray() : UnityDefaultAxes;
            return projectAxes;
        }

        // The entries of an InputManager.asset as Unity writes it: `m_Axes:`, then `- serializedVersion: 3` and the
        // entry's fields a line each
        static List<AxisEntry> ReadInputManager(string text)
        {
            var entries = new List<AxisEntry>();
            AxisEntry entry = null;
            foreach (var raw in text.Replace("\r\n", "\n").Split('\n'))
            {
                string line = raw.TrimEnd();
                string trimmed = line.TrimStart();
                if (trimmed.StartsWith("- ", StringComparison.Ordinal) && line.Length - trimmed.Length == 2)
                {
                    entries.Add(entry = new AxisEntry());
                    trimmed = trimmed.Substring(2);
                }
                else if (line.Length - trimmed.Length != 4)
                {
                    if (line.Length - trimmed.Length < 4)
                        entry = null;
                    continue;
                }
                if (entry == null)
                    continue;
                int colon = trimmed.IndexOf(':');
                if (colon < 0)
                    continue;
                string key = trimmed.Substring(0, colon), value = Unquoted(trimmed.Substring(colon + 1).Trim());
                double number = double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out var n) ? n : 0;
                switch (key)
                {
                    case "m_Name": entry.Name = value; break;
                    case "negativeButton": entry.Negative = value; break;
                    case "positiveButton": entry.Positive = value; break;
                    case "altNegativeButton": entry.AltNegative = value; break;
                    case "altPositiveButton": entry.AltPositive = value; break;
                    case "dead": entry.Dead = number; break;
                    case "sensitivity": entry.Sensitivity = number; break;
                    case "invert": entry.Invert = number != 0; break;
                    case "type": entry.Type = (int)number; break;
                    case "axis": entry.Axis = (int)number; break;
                    case "joyNum": entry.JoyNum = (int)number; break;
                }
            }
            return entries;
        }

        static string Unquoted(string value)
        {
            if (value.Length >= 2 && value[0] == '\'' && value[value.Length - 1] == '\'')
                return value.Substring(1, value.Length - 2).Replace("''", "'");
            if (value.Length >= 2 && value[0] == '"' && value[value.Length - 1] == '"')
                return value.Substring(1, value.Length - 2).Replace("\\\"", "\"").Replace("\\\\", "\\");
            return value;
        }

        // ---- What is written ----

        const string AxisHeader =
            "\n// The Input Manager's buttons and axes the game's C# reads by name (ProjectSettings/InputManager.asset, or Unity's\n" +
            "// defaults where there is none), each read from every entry of that name as Unity reads them, with no easing\n";

        // The names' functions, after the game's code, where the C# is a folder's; nothing in a Unity project, whose build
        // writes the same from the project's file (unity_input.inc)
        string AxisDeclarations()
        {
            AxisFieldsStudy();
            if (inProject || axisReads.Count == 0 && axisFields.Count == 0)
                return "";
            var text = new StringBuilder();
            if (axisReads.Count > 0)
                text.Append(AxisHeader);
            bool first = true;
            foreach (var read in axisReads.Values.OrderBy(r => AxisFunctions(r.Name), StringComparer.Ordinal))
            {
                var faults = new List<string>();
                var entries = ProjectAxes().Where(e => e.Name == read.Name).ToList();
                text.Append(first ? "" : "\n").Append(AxisNamespace(AxisFunctions(read.Name), read.Reads, entries, faults));
                first = false;
                foreach (var fault in faults.Distinct())
                    Report(read.At, "PCS0510", $"{AxesSource} {fault}");
            }
            text.Append(AxisFieldDeclarations()); // ...and those of the fields read as names (Identity.AxisFields)
            return text.ToString();
        }

        // A number as Purr writes it, the same as the build writes it (unity_input.inc, axis_number)
        static string AxisNumber(double value)
        {
            if (value == Math.Floor(value) && Math.Abs(value) < 1e9)
                return ((long)value).ToString(CultureInfo.InvariantCulture) + ".0";
            string text = value.ToString("G9", CultureInfo.InvariantCulture);
            return text.Contains("E") ? value.ToString("0.############", CultureInfo.InvariantCulture) : text;
        }

        // `a.pressed`, or `(a.pressed || b.pressed)` for several
        static string AxisAnyHeld(IList<string> parts) =>
            parts.Count == 1 ? parts[0] + ".pressed" : "(" + string.Join(" || ", parts.Select(p => p + ".pressed")) + ")";

        // One entry's value as Unity's GetAxisRaw gives it, or null for one that gives none (keys it has none of).
        // What is wrong with it goes to `faults`, said of the name.
        static string AxisEntryValue(AxisEntry entry, List<string> faults)
        {
            if (entry.JoyNum > 1)
            {
                faults.Add($"reads \"{entry.Name}\" from joystick {entry.JoyNum}, but each player has one gamepad. Set its Joy Num to \"Get Motion from all Joysticks\".");
                return null;
            }
            if (entry.Type == 0)
            {
                var up = AxisButtons(entry, entry.Invert ? new[] { entry.Negative, entry.AltNegative } : new[] { entry.Positive, entry.AltPositive }, faults);
                var down = AxisButtons(entry, entry.Invert ? new[] { entry.Positive, entry.AltPositive } : new[] { entry.Negative, entry.AltNegative }, faults);
                if (up.Count > 0 && down.Count > 0)
                    return "(" + AxisAnyHeld(up) + " ? 1.0 : 0.0) - (" + AxisAnyHeld(down) + " ? 1.0 : 0.0)";
                if (up.Count > 0)
                    return AxisAnyHeld(up) + " ? 1.0 : 0.0";
                if (down.Count > 0)
                    return "-(" + AxisAnyHeld(down) + " ? 1.0 : 0.0)";
                return null;
            }
            if (entry.Type != 1 && entry.Type != 2)
            {
                faults.Add($"gives \"{entry.Name}\" an unsupported type ({entry.Type}). Use a key or mouse button, mouse movement, or a joystick axis.");
                return null;
            }
            var found = AxisParts.Where(p => p.Type == entry.Type && p.Axis == entry.Axis).ToList();
            if (found.Count == 0)
            {
                faults.Add($"gives \"{entry.Name}\" the {(entry.Type == 1 ? "mouse's" : "joystick's")} {AxisOrdinal(entry.Axis)} axis, which isn't supported. {(entry.Type == 1 ? MouseAxesThere : PadAxesThere)}");
                return null;
            }
            var part = found[0];
            int sign = part.Sign * (entry.Invert ? -1 : 1);
            string read = part.Compound && (sign < 0 || entry.Sensitivity != 1) ? "(" + part.Read + ")" : part.Read;
            string value = (sign < 0 ? "-" + read : read) + (entry.Sensitivity != 1 ? " * " + AxisNumber(entry.Sensitivity) : "");
            return entry.Dead > 0 ? "Math.Abs(" + part.Read + ") > " + AxisNumber(entry.Dead) + " ? " + value + " : 0.0" : value;
        }

        static string AxisOrdinal(int axis) => axis == 0 ? "X" : axis == 1 ? "Y" : (axis + 1) + ((axis + 1) % 10 == 2 && axis + 1 != 12 ? "nd" : (axis + 1) % 10 == 3 && axis + 1 != 13 ? "rd" : "th");

        // The parts of the devices an entry's buttons are, each once; a name the devices have no key for is a fault
        static List<string> AxisButtons(AxisEntry entry, IEnumerable<string> names, List<string> faults)
        {
            var parts = new List<string>();
            foreach (var name in names.Where(n => n.Length > 0))
            {
                if (!(KeyNamed(name.ToLowerInvariant()) is string part))
                {
                    faults.Add($"gives \"{entry.Name}\" the button \"{name}\", which isn't supported. {KeyNamesThere}");
                    continue;
                }
                if (!parts.Contains("devices." + part))
                    parts.Add("devices." + part);
            }
            return parts;
        }

        // One name's functions, a function for each way the code reads it, from every entry of that name in the file's
        // order: a button is any of the entries' buttons that push it up, and an axis the value furthest from 0 of the
        // entries' (the first where two are as far). The same text as the build's (unity_input.inc, axis_namespace).
        static string AxisNamespace(string functions, ICollection<string> reads, IList<AxisEntry> entries, List<string> faults)
        {
            var text = new StringBuilder();
            text.Append("namespace ").Append(functions).Append("\n{\n");
            bool first = true;
            foreach (var (read, edge) in AxisEdges)
            {
                if (!reads.Contains(read))
                    continue;
                text.Append(first ? "" : "\n").Append("    bool ").Append(AxisReadName(read)).Append("(Devices devices)\n    {\n        return ")
                    .Append(AxisEdge(entries, edge, faults)).Append(";\n    }\n");
                first = false;
            }
            if (reads.Contains("raw"))
                text.Append(first ? "" : "\n").Append("    float Raw(Devices devices)\n    {\n").Append(AxisRawBody(entries, faults, "        ")).Append("    }\n");
            text.Append("}\n");
            return text.ToString();
        }

        static readonly (string Read, string Edge)[] AxisEdges = { ("held", "pressed"), ("down", "down"), ("up", "up") };

        // A button read of a name's entries: any of the buttons that push it up, as it is held, goes down or goes up
        static string AxisEdge(IList<AxisEntry> entries, string edge, List<string> faults)
        {
            var buttons = new List<string>();
            foreach (var entry in entries)
                foreach (var part in AxisButtons(entry, new[] { entry.Positive, entry.AltPositive }, faults))
                    if (!buttons.Contains(part))
                        buttons.Add(part);
            return buttons.Count == 0 ? "false" : string.Join(" || ", buttons.Select(b => b + "." + edge));
        }

        // The raw read of a name's entries, statements at `indent` that return it: the value furthest from 0
        static string AxisRawBody(IList<AxisEntry> entries, List<string> faults, string indent)
        {
            var values = entries.Select(e => AxisEntryValue(e, faults)).Where(v => v != null).ToList();
            if (values.Count <= 1)
                return indent + "return " + (values.Count == 0 ? "0.0" : values[0]) + ";\n";
            var text = new StringBuilder();
            text.Append(indent).Append("mut float value = ").Append(values[0]).Append(";\n");
            for (int i = 1; i < values.Count; i++)
                text.Append(indent).Append("float axis").Append(i + 1).Append(" = ").Append(values[i]).Append(";\n")
                    .Append(indent).Append("if (Math.Abs(axis").Append(i + 1).Append(") > Math.Abs(value)) value = axis").Append(i + 1).Append(";\n");
            text.Append(indent).Append("return value;\n");
            return text.ToString();
        }

        // ---- The facts ----

        // The facts file's names: each name the assembly's code reads, with how and where it first does; then what the
        // build reads the project's file by: the key names the devices have, the parts of the devices the mouse's and a
        // joystick's axes are, and Unity's defaults, for a project with no file. Null where the code reads no name.
        string AxisFacts(Func<string, string> path)
        {
            AxisFieldsStudy();
            if (axisReads.Count == 0 && axisFields.Count == 0)
                return null;
            var json = new StringBuilder(",\n  \"axes\": [");
            bool first = true;
            foreach (var read in axisReads.Values)
            {
                var span = read.At.GetLocation().GetLineSpan();
                json.Append(first ? "\n" : ",\n").Append("    { \"name\": ").Append(Json(read.Name)).Append(", \"functions\": ").Append(Json(AxisFunctions(read.Name)))
                    .Append(", \"reads\": [").Append(string.Join(", ", new[] { "held", "down", "up", "raw" }.Where(read.Reads.Contains).Select(Json))).Append(']')
                    .Append(", \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append(span.StartLinePosition.Line + 1)
                    .Append(", \"code\": ").Append(Json(Brief(read.At))).Append(" }");
                first = false;
            }
            if (axisFields.Count > 0) // The fields read as names (Identity.AxisFields)
                json.Append("\n  ],\n  \"axis_fields\": [").Append(AxisFieldFacts(path));
            json.Append("\n  ],\n  \"axis_keys\": [");
            first = true;
            foreach (var key in KeyByName)
            {
                json.Append(first ? "\n    " : ",\n    ").Append('[').Append(Json(key.Key)).Append(", ").Append(Json(key.Value)).Append(']');
                first = false;
            }
            json.Append("\n  ],\n  \"axis_parts\": [");
            first = true;
            foreach (var part in AxisParts)
            {
                json.Append(first ? "\n    " : ",\n    ").Append('[').Append(part.Type).Append(", ").Append(part.Axis).Append(", ").Append(Json(part.Read)).Append(", ")
                    .Append(part.Sign).Append(", ").Append(part.Compound ? "true" : "false").Append(']');
                first = false;
            }
            json.Append("\n  ],\n  \"axis_defaults\": [");
            first = true;
            foreach (var e in UnityDefaultAxes)
            {
                json.Append(first ? "\n    " : ",\n    ").Append('[').Append(string.Join(", ", new[] { e.Name, e.Negative, e.Positive, e.AltNegative, e.AltPositive }.Select(Json)))
                    .Append(", ").Append(e.Dead.ToString("R", CultureInfo.InvariantCulture)).Append(", ").Append(e.Sensitivity.ToString("R", CultureInfo.InvariantCulture))
                    .Append(", ").Append(e.Invert ? "true" : "false").Append(", ").Append(e.Type).Append(", ").Append(e.Axis).Append(", ").Append(e.JoyNum).Append(']');
                first = false;
            }
            json.Append("\n  ]");
            return json.ToString();
        }
    }
}
