// Godot's InputMap in simulated C#: `Input.IsActionPressed("fire")` reads the player's own bindings, which Godot asks of
// the devices on their machine: the ones the project has in Project Settings > Input Map, those a settings menu gives the
// action while the game runs, and a press of code's own (`Input.ActionPress`, an on-screen button).
//
// So an action's read is a field of the player's input, as one of Unity's Input System is (Identity.Actions, whose study
// and hand-offs these go through): the runner asks Godot's Input every frame (godot.json's "actions") and keeps the answers
// in a local singleton (`GodotActions`), the input's `Sample` copies them, and the simulation's code reads what the
// object's owner sent. The GDScript front end does the same (godot/addons/purr/build/purr_lower.gd, action_fields).
//
// An input of the game's own whose `Sample` reads actions puts what it read in its own fields, so that is all that is
// sent: there and in what it calls, a read is the singleton's.
//
// Keys and mouse buttons (`Input.IsKeyPressed`) are the devices', by the table the GDScript front end reads too
// (purr_inputs.txt).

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
    // What a call of Godot's Input asks of the Input Map's actions
    internal sealed class GodotActionAsk
    {
        public string How;        // How the runner asks it (purr_runner.gd, _Asks): held, strength, raw, axis or vector
        public string Edge = "";  // `.down` of IsActionJustPressed, `.up` of IsActionJustReleased
        public string Purr;       // Its type
        public string Of = "";    // The actions, and the deadzone or `true` for an exact match, as godot.json has them
        public string Written;    // The call as the game has it, one that asks for a press as IsActionPressed
        public readonly List<(SyntaxNode At, string Id, string Why)> Refused = new List<(SyntaxNode, string, string)>();
    }

    public sealed partial class Lowerer
    {
        internal const string GodotActionSingleton = "GodotActions"; // (purr_lower.gd, ACTION_SINGLETON)

        static readonly Dictionary<string, (string How, int Names, string Edge, string Purr)> GodotActionCalls = new Dictionary<string, (string, int, string, string)>(StringComparer.Ordinal)
        {
            ["IsActionPressed"] = ("held", 1, "", "bool"),
            ["IsActionJustPressed"] = ("held", 1, ".down", "bool"),
            ["IsActionJustReleased"] = ("held", 1, ".up", "bool"),
            ["GetActionStrength"] = ("strength", 1, "", "float"),
            ["GetActionRawStrength"] = ("raw", 1, "", "float"),
            ["GetAxis"] = ("axis", 2, "", "float"),
            ["GetVector"] = ("vector", 4, "", "float2"),
        };

        static readonly HashSet<string> GodotActionWords = new HashSet<string>(GodotActionCalls.Keys, StringComparer.Ordinal);

        // ---- The project's actions ----

        HashSet<string> godotInputMap; // Their names; null where the C# is in no project
        bool? godotAddsActions;

        // The [input] of the project.godot the lowering was handed (GodotProjectFile)
        HashSet<string> GodotInputMap()
        {
            if (godotInputMap == null && inputManager != null)
                godotInputMap = GodotInputSection(inputManager);
            return godotInputMap;
        }

        // Whether the Input Map may have an action as the game runs: the project's, one the code adds (`InputMap.AddAction`),
        // and Godot's own `ui_*`, which project.godot only holds where the project changes them. The runner says one it hasn't.
        bool GodotHasAction(string name) =>
            GodotInputMap() == null || GodotInputMap().Contains(name) || name.StartsWith("ui_", StringComparison.Ordinal)
            || (godotAddsActions ??= GameTrees(new HashSet<string>(StringComparer.Ordinal) { "AddAction" }).Any());

        // `fire={ "deadzone": 0.2, "events": [Object(InputEventKey,"physical_keycode":32,...), ...] }`, as Godot writes it
        static HashSet<string> GodotInputSection(string text)
        {
            var actions = new HashSet<string>(StringComparer.Ordinal);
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
                actions.Add(name);
                at = ValueEnd(text, equals + 1);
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

        // ---- What the simulation's devices have of Godot's ----

        // By kind of input ("key", "mouse") and Godot's number: what the devices have for it. The file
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

        // ---- What a call asks ----

        // `Input.IsActionPressed("fire")`: what it asks of the actions, with why it can't be asked; null for any other call
        ActionRead GodotActionRead(ExpressionSyntax e, CachedModel m)
        {
            if (!(e is InvocationExpressionSyntax call) || !GodotActionWords.Contains((call.Expression is MemberAccessExpressionSyntax on ? on.Name : call.Expression as SimpleNameSyntax)?.Identifier.ValueText ?? "")
                || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsGodotInput(method.ContainingType))
                return null;
            var (how, names, edge, purr) = GodotActionCalls[method.Name];
            string what = "Input." + method.Name, arguments = OneSpaced(call.ArgumentList.Arguments.ToString());
            var ask = new GodotActionAsk { How = how, Edge = edge, Purr = purr, Written = (how == "held" ? "Input.IsActionPressed" : what) + "(" + arguments + ")" };
            // The argument of the method's i-th parameter, named or in its place; null where it isn't given
            ExpressionSyntax at(int i) => call.ArgumentList.Arguments.FirstOrDefault(a => ParameterOf(a, method)?.Ordinal == i)?.Expression;
            for (int i = 0; i < names; i++)
            {
                var named = at(i);
                if (named == null)
                    return null;
                if (!(m.GetConstantValue(named).Value is string name))
                    ask.Refused.Add((named, "PCS0522", $"`{what}` needs a constant action name in simulated code, like `\"fire\"` or a `const string`."));
                else if (!GodotHasAction(name))
                {
                    var there = GodotInputMap().OrderBy(n => n, StringComparer.Ordinal).ToList();
                    ask.Refused.Add((named, "PGC0006", $"The project's Input Map has no action \"{name}\""
                        + (there.Count == 0 ? " (project.godot's [input] holds none)" : ": it has " + string.Join(", ", there.Take(20).Select(n => "\"" + n + "\"")) + (there.Count > 20 ? " and more" : ""))
                        + ". Add it in Project Settings > Input Map, or use an existing one."));
                }
                else
                    ask.Of += ", " + JsonText(name);
            }
            if (at(names) is ExpressionSyntax last)
            {
                object value = m.GetConstantValue(last).Value;
                if (how == "vector" && value == null)
                    ask.Refused.Add((last, "PCS0522", "`Input.GetVector`'s deadzone must be a constant: `Input.GetVector(\"left\", \"right\", \"up\", \"down\", 0.2f)`."));
                else if (how != "vector" && !(value is bool))
                    ask.Refused.Add((last, "PCS0522", $"`{what}`'s `exactMatch` must be `true` or `false`, written there."));
                // (one below 0 is none given, for which Godot takes the four actions' average)
                else if (value is bool exact ? exact : Convert.ToDouble(value, CultureInfo.InvariantCulture) >= 0)
                    ask.Of += ", " + (value is bool ? "true" : Convert.ToString(value, CultureInfo.InvariantCulture));
            }
            return new ActionRead { Action = at(0), Godot = ask };
        }

        // ---- The fields ----

        // The field a read is, one for all that ask the same
        ActionField GodotActionField(GodotActionAsk ask, string how, ExpressionSyntax at)
        {
            string asks = "[" + JsonText(how) + ask.Of + "]";
            var field = actionFields.FirstOrDefault(f => f.Godot == asks);
            if (field == null)
                actionFields.Add(field = new ActionField
                {
                    Name = "action" + actionFields.Count.ToString(CultureInfo.InvariantCulture), Purr = ask.Purr, Godot = asks, Sent = false, Written = ask.Written, Where = PlaceSaid(at),
                    Kind = how == "held" ? ActionKind.Held : how == "pressed" ? ActionKind.Started : how == "released" ? ActionKind.Canceled : ActionKind.Value,
                });
            return field;
        }

        // What the simulation's code reads of its input, `\u0001` where the input's name goes. (A vector no longer than 1,
        // whatever a cheat sent.)
        string GodotActionSent(GodotActionAsk ask, ExpressionSyntax at)
        {
            var field = GodotActionField(ask, ask.How, at);
            field.Reads ??= Reads(field.Written, field.Where);
            field.Sent = true;
            return ask.How == "vector" ? "Godot.Vector(" + InputHere + "." + field.Name + ", 0.0)" : InputHere + "." + field.Name + ask.Edge;
        }

        static string GodotActionBound(ActionField field) => field.Purr == "bool" ? "" : field.Godot.StartsWith("[\"strength\"", StringComparison.Ordinal) || field.Godot.StartsWith("[\"raw\"", StringComparison.Ordinal) ? "[Clamp(0.0, 1.0)] " : "[Clamp(-1.0, 1.0)] ";

        /// <summary>
        /// godot.json's "actions": what the runner asks Godot's Input for each field each frame, as the GDScript front end
        /// writes it (purr_lower.gd, actions_read), as JSON; null where the code reads none.
        /// </summary>
        internal string GodotActionReads() =>
            actionFields.Count == 0 ? null : "{\"singleton\": \"" + GodotActionSingleton + "\", \"reads\": [" + string.Join(", ", actionFields.Select(f => f.Godot)) + "]}";

        // ---- An input's own `Sample` ----

        const string SampledName = "purrActions";

        // The actions' reads of an input's `Sample` and of what it calls: the singleton's fields
        readonly Dictionary<ExpressionSyntax, string> sampledReads = new Dictionary<ExpressionSyntax, string>();
        Facts sampledCopy; // The method written once more, for `Sample`

        // Whether a method, as it is being written, reads the singleton: `Sample`, what only it calls, and the one written for
        // it of what the simulation's code calls too
        bool SampledNow(Facts f) => f.SampledReads && (!f.Match || sampledCopy == f);

        void SettleSampled()
        {
            if (!IsGodotHost || !ActionsAny())
                return;
            void sampled(Facts f)
            {
                if (f.Sampled || f.Entry)
                    return;
                f.Sampled = true;
                foreach (var callee in CalledBy(f))
                    sampled(callee);
            }
            foreach (var f in facts.Values)
                if (f.Method.Name == "Sample" && !f.Method.IsStatic && f.Method.ContainingType?.TypeKind == TypeKind.Struct && Implements(f.Method.ContainingType, "IInput"))
                    sampled(f);
            for (bool changed = true; changed;)
            {
                changed = false;
                foreach (var f in facts.Values)
                    if (f.Sampled && !f.SampledReads && (f.ReadsActions || CalledBy(f).Any(callee => callee.SampledReads)))
                        f.SampledReads = changed = true;
            }
        }

        IEnumerable<Facts> CalledBy(Facts f) => f.Calls.Select(site => facts.TryGetValue(site.Callee, out var callee) ? callee : null).Where(callee => callee != null);

        void SampledScan(Dictionary<SyntaxTree, int> order)
        {
            foreach (var f in facts.Values.Where(f => f.SampledReads && f.ReadsActions && f.Syntax != null)
                .OrderBy(f => order.TryGetValue(f.Syntax.SyntaxTree, out var i) ? i : int.MaxValue).ThenBy(f => f.Syntax.SpanStart))
                foreach (var node in Seen(f))
                {
                    if (!(node is ExpressionSyntax e) || !IsScreenRoot(e, f.Model) || !Screened(e, f.Model).Mixed)
                        continue;
                    var ask = Screened(e, f.Model).Read.Godot;
                    var at = ActionReadGiven(e, f.Model);
                    // (a press and a release are counted, as one between two samples is over by the next)
                    string how = ask.Edge == ".down" ? "pressed" : ask.Edge == ".up" ? "released" : ask.How;
                    var field = GodotActionField(ask, how, at);
                    if (ask.Edge.Length > 0)
                        field.Written = OneSpaced(at.ToString());
                    sampledReads[e] = SampledName + "." + field.Name;
                    if (ask.Edge.Length > 0)
                        sampledReads[e] = "(" + sampledReads[e] + " > 0)";
                }
        }

        string SampledRead(ExpressionSyntax e, string what)
        {
            ScreenScan();
            if (!sampledReads.TryGetValue(e, out var read))
                return RefuseAt(e, "PCS0510", $"`{what}` can't be read here. Read it in the body of `{code.Method.Name}` and keep it in a local.");
            ScreenDeclarations();
            return read;
        }

        // A method both the simulation's code and an input's `Sample` call, and that reads an action, is two in Purr: the
        // one reads the input that was sent, and the other what is sent
        void SampledCopy(IMethodSymbol method, Action write)
        {
            if (sampledCopy != null || !facts.TryGetValue(method.OriginalDefinition, out var f) || !f.SampledReads || !f.Match)
                return;
            sampledCopy = f;
            write();
            sampledCopy = null;
        }

        // ...which `Sample` calls by a name of its own
        string SampledSuffix(IMethodSymbol method) =>
            code != null && SampledNow(code) && facts.TryGetValue((method.ReducedFrom ?? method).OriginalDefinition, out var f) && f.SampledReads && f.Match ? "Sampled" : "";

        // ---- Godot.Input lowering ----

        string GodotInputCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string what = "Input." + method.Name;
            // An action the simulation's code can't read: any other is the input's (ScreenRead)
            if (ActionReadOf(call, model) is ActionRead action)
            {
                foreach (var (where, id, why) in action.Godot.Refused)
                    RefuseAt(where, id, why);
                return action.Godot.Refused.Count > 0 ? "default" : RefuseAt(call, "PCS0510", $"`{what}` can't be read here. Read it in a [Simulate] method.");
            }
            string dev = DevicesHere(call, what);
            if (dev == null) return "default";
            // The argument of the method's i-th parameter, named or in its place; null where it isn't given
            ExpressionSyntax at(int i) => call.ArgumentList.Arguments.FirstOrDefault(a => ParameterOf(a, method)?.Ordinal == i)?.Expression;
            switch (method.Name)
            {
                case "IsKeyPressed":
                case "IsPhysicalKeyPressed":
                {
                    var keys = GodotConstant(at(0), "Key") is int key ? GodotInput("key", key) : Array.Empty<string>();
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
