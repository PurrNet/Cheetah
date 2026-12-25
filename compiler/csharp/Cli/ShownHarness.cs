// The shown lines' harness: it stands where Unity's runner will, with no
// Unity. A test's C# and the parts the generator wrote of it are compiled as Unity compiles them, in Debug and in
// Release, loaded, and driven from what the lowering recorded for Unity's side (`<assembly>.identities.json`):
//
//  - each class with lines kept true is shown for the first time, then given a frame in which nothing changed, then
//    each field its lines follow is changed in turn, the frame is run again with the same values (a re-run that
//    agrees), and the fields are put back (a correction); then three objects of the class are gone through as the
//    runner goes through a class each frame, the second of them an entity's that hasn't the component;
//  - each run of lines shown once is played from a made event's bytes, laid out as C lays the event out, holding
//    values that can be told apart; a line no class has is played too; an object of a class under one with lines
//    plays that one's as well, each of them once more; a class's static [ViewCall]s are played the same way, through
//    its `Purr__Called`;
//  - each Unity object of the class is taken away in turn: what throws must throw at the game's own line.
//
// What the stand-ins were asked (UnityStubs: `StandIn.Said`) and what the class's C# events raised is the transcript,
// which is the same text in Debug and in Release and is what a test pins (`<name>.harness.expected`).

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Linq.Expressions;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Emit;
using Entity = PurrNet.Cheetah.Entity;
using IShownKept = PurrNet.Cheetah.IShownKept;
using IShownOnce = PurrNet.Cheetah.IShownOnce;
using ShownValues = PurrNet.Cheetah.ShownValues;

static class ShownHarness
{
    // The transcript, or null after saying what went wrong. `home` is the folder the test's files are named from.
    public static string Run(Compilation compilation, string identities, string home)
    {
        if (identities == null)
        {
            Console.Error.WriteLine("purr-cs: the harness needs a simulated identity, and the code has none");
            return null;
        }
        string debug = Run(compilation, identities, home, OptimizationLevel.Debug);
        string release = debug == null ? null : Run(compilation, identities, home, OptimizationLevel.Release);
        if (debug == null || release == null)
            return null;
        if (debug != release)
        {
            Console.Error.WriteLine("purr-cs: the shown lines do one thing compiled for Debug and another compiled for Release:");
            var a = debug.Split('\n');
            var b = release.Split('\n');
            for (int line = 0; line < Math.Max(a.Length, b.Length); line++)
            {
                string was = line < a.Length ? a[line] : "<end>", now = line < b.Length ? b[line] : "<end>";
                if (was != now)
                {
                    Console.Error.WriteLine($"  line {line + 1}: Debug   `{was}`");
                    Console.Error.WriteLine($"  line {line + 1}: Release `{now}`");
                    break;
                }
            }
            return null;
        }
        return debug;
    }

    static string Run(Compilation compilation, string identities, string home, OptimizationLevel level)
    {
        var options = ((CSharpCompilationOptions)compilation.Options).WithOptimizationLevel(level);
        // Lines are found again from the files' texts, which says how each is written down
        foreach (var tree in compilation.SyntaxTrees.Where(t => t.GetText().Encoding == null).ToList())
            compilation = compilation.ReplaceSyntaxTree(tree, CSharpSyntaxTree.ParseText(Microsoft.CodeAnalysis.Text.SourceText.From(tree.ToString(), Encoding.UTF8), (CSharpParseOptions)tree.Options, tree.FilePath));
        using var image = new MemoryStream();
        using var symbols = new MemoryStream();
        var emitted = compilation.WithOptions(options).Emit(image, symbols, options: new EmitOptions(debugInformationFormat: DebugInformationFormat.PortablePdb));
        if (!emitted.Success)
        {
            Console.Error.WriteLine($"purr-cs: the game's C# with its shown lines' parts doesn't compile for {level}:");
            foreach (var error in emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error))
                Console.Error.WriteLine(error.ToString());
            return null;
        }
        var assembly = Assembly.Load(image.ToArray(), symbols.ToArray());

        var said = new List<string>();
        var text = new StringBuilder();
        void section(string title)
        {
            text.Append(title).Append('\n');
        }
        void flush()
        {
            if (said.Count == 0)
                text.Append("    (nothing)\n");
            foreach (var line in said)
                text.Append("    ").Append(line).Append('\n');
            said.Clear();
        }
        global::UnityEngine.StandIn.Said = said.Add;
        try
        {
            using var facts = JsonDocument.Parse(identities);
            foreach (var identity in facts.RootElement.GetProperty("identities").EnumerateArray())
            {
                if (!identity.TryGetProperty("shown", out var shown))
                    continue;
                var type = assembly.GetType(identity.GetProperty("class").GetString(), throwOnError: true);
                text.Append("== ").Append(type.FullName).Append(" ==\n");
                var unity = identity.GetProperty("fields").EnumerateArray().Where(f => f.GetProperty("kind").GetString() == "unity")
                    .Select(f => Field(type, f.GetProperty("name").GetString())).Where(f => f != null).ToList();
                // (the Unity objects of the classes above it are given too: an object of this class plays their lines)
                var inherited = new List<FieldInfo>();
                for (var above = type.BaseType; above != null; above = above.BaseType)
                    foreach (var over in facts.RootElement.GetProperty("identities").EnumerateArray().Where(i => i.GetProperty("class").GetString() == above.FullName))
                        inherited.AddRange(over.GetProperty("fields").EnumerateArray().Where(f => f.GetProperty("kind").GetString() == "unity")
                            .Select(f => Field(above, f.GetProperty("name").GetString())).Where(f => f != null));
                object make()
                {
                    object made = Activator.CreateInstance(type, nonPublic: true);
                    foreach (var field in unity.Concat(inherited))
                        if (field.GetValue(made) == null && Make(field.FieldType) is object given)
                            field.SetValue(made, given);
                    foreach (var raised in type.GetEvents(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic))
                        raised.GetAddMethod(nonPublic: true).Invoke(raised.GetAddMethod(nonPublic: true).IsStatic ? null : made, new object[] { Listener(raised, said) });
                    return made;
                }
                Player player(object on) => (int line, ref ShownValues values) => ((IShownOnce)on).PurrPlay(line, ref values);
                var lines = shown.EnumerateArray().ToList();
                var kept = lines.Where(l => l.GetProperty("timing").GetString() == "kept").ToList();
                var once = lines.Where(l => l.GetProperty("timing").GetString() == "once").ToList();

                object shownObject = make();
                said.Clear();
                {
                    var follows = kept.SelectMany(l => l.GetProperty("follows").EnumerateArray().Select(f => f.GetString())).Distinct().Select(name => Field(type, name)).ToList();
                    int own = follows.Count;
                    // (and the fields the lines of the classes above it follow, which an object of this class keeps true too)
                    for (var above = type.BaseType; above != null; above = above.BaseType)
                        foreach (var over in facts.RootElement.GetProperty("identities").EnumerateArray().Where(i => i.GetProperty("class").GetString() == above.FullName && i.TryGetProperty("shown", out _)))
                            foreach (var name in over.GetProperty("shown").EnumerateArray().Where(l => l.GetProperty("timing").GetString() == "kept").SelectMany(l => l.GetProperty("follows").EnumerateArray().Select(f => f.GetString())))
                                if (Field(above, name) is FieldInfo followed && !follows.Any(f => f.Name == followed.Name))
                                    follows.Add(followed);
                    if (follows.Count == 0)
                        goto once;
                    var keeps = (IShownKept)shownObject;
                    section("first shown");
                    keeps.PurrShow(true);
                    flush();
                    section("a frame with nothing changed");
                    keeps.PurrShow(false);
                    flush();
                    var before = follows.Select(f => f.GetValue(shownObject)).ToList();
                    foreach (var field in follows)
                    {
                        object was = field.GetValue(shownObject), now = Changed(was, field.FieldType);
                        field.SetValue(shownObject, now);
                        section($"{field.Name} changes, {Text(was)} to {Text(now)}");
                        keeps.PurrShow(false);
                        flush();
                        section("the tick is run again and agrees");
                        field.SetValue(shownObject, now);
                        keeps.PurrShow(false);
                        flush();
                    }
                    section("a correction puts every field back");
                    for (int i = 0; i < follows.Count; i++)
                        follows[i].SetValue(shownObject, before[i]);
                    keeps.PurrShow(false);
                    flush();
                    section("shown again by an object that begins to show the entity");
                    keeps.PurrShow(true);
                    flush();

                    // The runner's pass over a class (PurrShown.Changed): one call finds the next object with
                    // something to run, in the class's own array, passing over one whose entity has no row
                    var all = Array.CreateInstance(type, 3);
                    var rows = new IntPtr[3];
                    for (int i = 0; i < 3; i++)
                    {
                        all.SetValue(make(), i);
                        rows[i] = i == 1 ? IntPtr.Zero : (IntPtr)1;
                    }
                    var each = (PurrNet.Cheetah.SimulatedIdentity[])all;
                    foreach (var one in each)
                        ((IShownKept)one).PurrShow(true);
                    said.Clear();
                    void pass()
                    {
                        var scan = (IShownKept)each[0];
                        for (int at = scan.PurrChanged(each, rows, 0, 3); at < 3; at = scan.PurrChanged(each, rows, at + 1, 3))
                        {
                            said.Add($"object {at} has something to run");
                            ((IShownKept)each[at]).PurrShow(false);
                        }
                    }
                    section("the runner's pass over three objects, the second one's entity without the component: nothing changed");
                    pass();
                    flush();
                    section($"...{follows[0].Name} changes in all three");
                    foreach (var one in each)
                        follows[0].SetValue(one, Changed(follows[0].GetValue(one), follows[0].FieldType));
                    pass();
                    flush();
                    section("...and the pass again");
                    pass();
                    flush();
                    // A field only a class above it follows: the pass over this class's objects stops at it too
                    if (own > 0 && own < follows.Count)
                    {
                        section($"...{follows[own].Name}, which a class above it follows, changes in all three");
                        foreach (var one in each)
                            follows[own].SetValue(one, Changed(follows[own].GetValue(one), follows[own].FieldType));
                        pass();
                        flush();
                    }
                    section("...from the third on, with the first changed");
                    follows[0].SetValue(each[0], Changed(follows[0].GetValue(each[0]), follows[0].FieldType));
                    said.Add("next from 2: " + ((IShownKept)each[0]).PurrChanged(each, rows, 2, 3).ToString(CultureInfo.InvariantCulture));
                    said.Add("next from 0: " + ((IShownKept)each[0]).PurrChanged(each, rows, 0, 3).ToString(CultureInfo.InvariantCulture));
                    flush();
                }
                once:
                foreach (var run in once)
                {
                    int id = run.GetProperty("id").GetInt32();
                    var plays = type.GetMethod(run.GetProperty("plays").GetString(), BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
                    section($"once {id}: {run.GetProperty("method").GetString()}, line {run.GetProperty("line").GetInt32()}, the event {run.GetProperty("event").GetString()}"
                        + string.Concat(plays.GetParameters().Select((p, i) => $", a{i} = {Text(Value(p.ParameterType, i))}")));
                    if (!Play(player(shownObject), id, plays, out var failed))
                        said.Add(failed == null ? "the class has no such line" : "threw " + Thrown(failed, home));
                    flush();
                }
                // The lines of the classes above it, which an object of this class is asked for too
                for (var above = type.BaseType; above != null && once.Count > 0; above = above.BaseType)
                    foreach (var over in facts.RootElement.GetProperty("identities").EnumerateArray().Where(i => i.GetProperty("class").GetString() == above.FullName && i.TryGetProperty("shown", out _)))
                        foreach (var run in over.GetProperty("shown").EnumerateArray().Where(l => l.GetProperty("timing").GetString() == "once"))
                        {
                            int id = run.GetProperty("id").GetInt32();
                            var plays = above.GetMethod(run.GetProperty("plays").GetString(), BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
                            section($"once {id} of {above.FullName}: {run.GetProperty("method").GetString()}, line {run.GetProperty("line").GetInt32()}");
                            if (!Play(player(shownObject), id, plays, out var failed))
                                said.Add(failed == null ? "the class has no such line" : "threw " + Thrown(failed, home));
                            flush();
                        }
                if (once.Count > 0)
                {
                    section("a line the class doesn't have");
                    var none = new ShownValues(IntPtr.Zero, new int[0]);
                    said.Add(((IShownOnce)shownObject).PurrPlay(1, ref none) ? "played" : "not played");
                    flush();
                }
                // Each Unity object taken away in turn: what throws, and where
                foreach (var field in unity)
                {
                    object bare = make();
                    if (field.GetValue(bare) == null)
                        continue;
                    field.SetValue(bare, null);
                    said.Clear();
                    var thrown = new List<string>();
                    if (kept.Count > 0)
                    {
                        try
                        {
                            ((IShownKept)bare).PurrShow(true);
                        }
                        catch (Exception e)
                        {
                            thrown.Add("first shown: " + Thrown(e, home));
                        }
                    }
                    foreach (var run in once)
                    {
                        var plays = type.GetMethod(run.GetProperty("plays").GetString(), BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
                        if (!Play(player(bare), run.GetProperty("id").GetInt32(), plays, out var e))
                            thrown.Add("once " + run.GetProperty("id").GetInt32() + ": " + (e == null ? "the class has no such line" : Thrown(e, home)));
                    }
                    said.Clear();
                    if (thrown.Count == 0)
                        continue;
                    section($"with no `{field.Name}`");
                    said.AddRange(thrown);
                    flush();
                }
            }
            // The static [ViewCall]s, class by class: each played from a made event that names no entity, through the
            // class's own `Purr__Called`, as the host plays one
            if (facts.RootElement.TryGetProperty("viewCalls", out var calls))
                foreach (var ofClass in calls.EnumerateArray().GroupBy(c => c.GetProperty("class").GetString()))
                {
                    var type = assembly.GetType(ofClass.Key, throwOnError: true);
                    text.Append("== ").Append(type.FullName).Append(", its static [ViewCall]s ==\n");
                    var called = type.GetMethod("Purr__Called", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
                    if (called == null)
                        throw new InvalidOperationException($"`{type.FullName}` has no `Purr__Called`, which the record says plays its static [ViewCall]s");
                    var play = (Player)Delegate.CreateDelegate(typeof(Player), called);
                    said.Clear();
                    foreach (var call in ofClass)
                    {
                        int id = call.GetProperty("id").GetInt32();
                        var names = call.GetProperty("values").EnumerateArray().Select(v => v.GetProperty("name").GetString()).ToList();
                        var method = type.GetMethods(BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public)
                            .First(m => m.Name == call.GetProperty("method").GetString() && m.GetParameters().Select(p => p.Name).SequenceEqual(names));
                        var constant = type.GetField(call.GetProperty("constant").GetString(), BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
                        if (constant == null || !Equals(constant.GetRawConstantValue(), id))
                            throw new InvalidOperationException($"`{type.FullName}.{call.GetProperty("constant").GetString()}` isn't the record's {id}");
                        section($"call {id}: {method.Name}, line {call.GetProperty("line").GetInt32()}, the event {call.GetProperty("event").GetString()}"
                            + string.Concat(method.GetParameters().Select((p, i) => $", a{i} = {Text(Value(p.ParameterType, i))}")));
                        if (!Play(play, id, method, out var failed))
                            said.Add(failed == null ? "the class has no such call" : "threw " + Thrown(failed, home));
                        flush();
                    }
                    section("a call the class doesn't have");
                    var none = new ShownValues(IntPtr.Zero, new int[0]);
                    said.Add(play(1, ref none) ? "played" : "not played");
                    flush();
                }
        }
        catch (Exception e)
        {
            Console.Error.WriteLine($"purr-cs: the harness couldn't run the shown lines compiled for {level}: {e}");
            return null;
        }
        finally
        {
            global::UnityEngine.StandIn.Said = null;
        }
        return text.ToString();
    }

    static FieldInfo Field(Type type, string name) => type.GetField(name, BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);

    // A Unity object for a field, as a scene would have given one: null for what can't be made here.
    static object Make(Type type)
    {
        if (type.IsArray)
        {
            // Three of them, as an Inspector's list would hold
            var several = Array.CreateInstance(type.GetElementType(), 3);
            for (int i = 0; i < several.Length; i++)
                several.SetValue(Make(type.GetElementType()), i);
            return several;
        }
        if (type.IsAbstract || type.IsInterface || type == typeof(string) || typeof(Delegate).IsAssignableFrom(type))
            return null;
        try
        {
            return type.GetConstructor(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic, null, Type.EmptyTypes, null) == null ? null : Activator.CreateInstance(type, nonPublic: true);
        }
        catch (Exception)
        {
            return null;
        }
    }

    // A subscriber to a C# event of the class, as a HUD would be: it says what it was told.
    static Delegate Listener(EventInfo raised, List<string> said)
    {
        var invoke = raised.EventHandlerType.GetMethod("Invoke");
        var parameters = invoke.GetParameters().Select(p => Expression.Parameter(p.ParameterType, p.Name)).ToArray();
        Action<string, object[]> hear = (name, arguments) => said.Add(name + "(" + string.Join(", ", arguments.Select(Text)) + ")");
        var body = Expression.Invoke(Expression.Constant(hear), Expression.Constant(raised.Name),
            Expression.NewArrayInit(typeof(object), parameters.Select(p => (Expression)Expression.Convert(p, typeof(object)))));
        return Expression.Lambda(raised.EventHandlerType, body, parameters).Compile();
    }

    // The size and the alignment a value has in a made event, as C lays the event out
    static void Layout(Type type, out int size, out int align)
    {
        if (type.IsEnum)
            type = Enum.GetUnderlyingType(type);
        if (type == typeof(bool) || type == typeof(byte) || type == typeof(sbyte))
            (size, align) = (1, 1);
        else if (type == typeof(short) || type == typeof(ushort))
            (size, align) = (2, 2);
        // A character is a whole code point in the match
        else if (type == typeof(int) || type == typeof(uint) || type == typeof(float) || type == typeof(char))
            (size, align) = (4, 4);
        else if (type == typeof(long) || type == typeof(ulong) || type == typeof(double))
            (size, align) = (8, 8);
        else if (type == typeof(Entity))
            (size, align) = (16, 8);
        // Text is the packet's place of it, in the first four of the game's eight bytes for one (PurrText)
        else if (type == typeof(string))
            (size, align) = (8, 8);
        // A player is its place in the match
        else if (type == typeof(global::PurrNet.PlayerID))
            (size, align) = (4, 4);
        else if (type == typeof(global::UnityEngine.Vector2) || type == typeof(global::UnityEngine.Vector2Int) || type == typeof(global::Unity.Mathematics.float2) || type == typeof(global::Unity.Mathematics.int2))
            (size, align) = (8, 4);
        else if (type == typeof(global::UnityEngine.Vector3) || type == typeof(global::UnityEngine.Vector3Int) || type == typeof(global::Unity.Mathematics.float3) || type == typeof(global::Unity.Mathematics.int3))
            (size, align) = (12, 4);
        else if (type == typeof(global::UnityEngine.Vector4) || type == typeof(global::UnityEngine.Quaternion) || type == typeof(global::UnityEngine.Color)
                 || type == typeof(global::Unity.Mathematics.float4) || type == typeof(global::Unity.Mathematics.quaternion))
            (size, align) = (16, 4);
        else
            throw new InvalidOperationException($"the harness doesn't know how a made event holds a {type}");
    }

    // The n-th value of a made event: one that can be told from its neighbours
    static object Value(Type type, int n)
    {
        float f = n + 1;
        if (type.IsEnum)
        {
            var values = Enum.GetValues(type);
            return values.GetValue(Math.Min(values.Length - 1, 1 + n % Math.Max(1, values.Length - 1)));
        }
        if (type == typeof(bool)) return n % 2 == 0;
        if (type == typeof(byte)) return (byte)(10 + n);
        if (type == typeof(char)) return (char)('a' + n);
        if (type == typeof(int)) return 100 + n;
        if (type == typeof(long)) return 1000000000000L + n;
        if (type == typeof(float)) return f + 0.5f;
        if (type == typeof(double)) return f + 0.25;
        if (type == typeof(Entity)) return new Entity((ulong)(7 + n), 3);
        if (type == typeof(string)) return "text " + n.ToString(CultureInfo.InvariantCulture);
        // A player by its place: with no game running no place has a player, and the line reads PurrNet's default
        if (type == typeof(global::PurrNet.PlayerID)) return new global::PurrNet.PlayerID((ulong)(n + 1), false);
        // Unity's vectors field by field: the stand-ins' constructors keep nothing
        if (type == typeof(global::UnityEngine.Vector2)) return new global::UnityEngine.Vector2 { x = f, y = f + 0.25f };
        if (type == typeof(global::UnityEngine.Vector3)) return new global::UnityEngine.Vector3 { x = f, y = f + 0.25f, z = f + 0.5f };
        if (type == typeof(global::UnityEngine.Vector4)) return new global::UnityEngine.Vector4 { x = f, y = f + 0.25f, z = f + 0.5f, w = f + 0.75f };
        if (type == typeof(global::UnityEngine.Quaternion)) return new global::UnityEngine.Quaternion { x = f, y = f + 0.25f, z = f + 0.5f, w = f + 0.75f };
        if (type == typeof(global::UnityEngine.Color)) return new global::UnityEngine.Color { r = f, g = f + 0.25f, b = f + 0.5f, a = f + 0.75f };
        if (type == typeof(global::UnityEngine.Vector2Int)) return new global::UnityEngine.Vector2Int(100 + n, 200 + n);
        if (type == typeof(global::UnityEngine.Vector3Int)) return new global::UnityEngine.Vector3Int(100 + n, 200 + n, 300 + n);
        if (type == typeof(global::Unity.Mathematics.float2)) return new global::Unity.Mathematics.float2(f, f + 0.25f);
        if (type == typeof(global::Unity.Mathematics.float3)) return new global::Unity.Mathematics.float3(f, f + 0.25f, f + 0.5f);
        if (type == typeof(global::Unity.Mathematics.float4)) return new global::Unity.Mathematics.float4(f, f + 0.25f, f + 0.5f, f + 0.75f);
        if (type == typeof(global::Unity.Mathematics.int2)) return new global::Unity.Mathematics.int2(100 + n, 200 + n);
        if (type == typeof(global::Unity.Mathematics.int3)) return new global::Unity.Mathematics.int3(100 + n, 200 + n, 300 + n);
        if (type == typeof(global::Unity.Mathematics.quaternion)) return new global::Unity.Mathematics.quaternion(f, f + 0.25f, f + 0.5f, f + 0.75f);
        throw new InvalidOperationException($"the harness has no value of a {type}");
    }

    static float[] Reals(object value)
    {
        switch (value)
        {
            case global::UnityEngine.Vector2 v: return new[] { v.x, v.y };
            case global::UnityEngine.Vector3 v: return new[] { v.x, v.y, v.z };
            case global::UnityEngine.Vector4 v: return new[] { v.x, v.y, v.z, v.w };
            case global::UnityEngine.Quaternion v: return new[] { v.x, v.y, v.z, v.w };
            case global::UnityEngine.Color v: return new[] { v.r, v.g, v.b, v.a };
            case global::Unity.Mathematics.float2 v: return new[] { v.x, v.y };
            case global::Unity.Mathematics.float3 v: return new[] { v.x, v.y, v.z };
            case global::Unity.Mathematics.float4 v: return new[] { v.x, v.y, v.z, v.w };
            case global::Unity.Mathematics.quaternion v: return new[] { v.value.x, v.value.y, v.value.z, v.value.w };
        }
        return null;
    }

    static int[] Wholes(object value)
    {
        switch (value)
        {
            case global::UnityEngine.Vector2Int v: return new[] { v.x, v.y };
            case global::UnityEngine.Vector3Int v: return new[] { v.x, v.y, v.z };
            case global::Unity.Mathematics.int2 v: return new[] { v.x, v.y };
            case global::Unity.Mathematics.int3 v: return new[] { v.x, v.y, v.z };
        }
        return null;
    }

    static void Write(IntPtr bytes, int offset, object value)
    {
        var type = value.GetType();
        if (type.IsEnum)
        {
            long whole = Convert.ToInt64(value, CultureInfo.InvariantCulture);
            Layout(type, out int size, out _);
            for (int i = 0; i < size; i++)
                Marshal.WriteByte(bytes, offset + i, (byte)(whole >> (8 * i)));
            return;
        }
        switch (value)
        {
            case bool b: Marshal.WriteByte(bytes, offset, (byte)(b ? 1 : 0)); return;
            case byte b: Marshal.WriteByte(bytes, offset, b); return;
            case char c: Marshal.WriteInt32(bytes, offset, c); return;
            case int i: Marshal.WriteInt32(bytes, offset, i); return;
            case long l: Marshal.WriteInt64(bytes, offset, l); return;
            case float f: Marshal.WriteInt32(bytes, offset, BitConverter.SingleToInt32Bits(f)); return;
            case double d: Marshal.WriteInt64(bytes, offset, BitConverter.DoubleToInt64Bits(d)); return;
            case Entity e:
                Marshal.WriteInt64(bytes, offset, (long)e.birth);
                Marshal.WriteInt64(bytes, offset + 8, (long)e.lineage);
                return;
            // The n-th value's text is at the packet's place 1000 + n (Packet, below)
            case string s:
                Marshal.WriteInt64(bytes, offset, 1000 + int.Parse(s.Substring(5), CultureInfo.InvariantCulture));
                return;
            case global::PurrNet.PlayerID player: Marshal.WriteInt32(bytes, offset, (int)player.id.value); return;
        }
        if (Reals(value) is float[] reals)
        {
            for (int i = 0; i < reals.Length; i++)
                Marshal.WriteInt32(bytes, offset + 4 * i, BitConverter.SingleToInt32Bits(reals[i]));
            return;
        }
        if (Wholes(value) is int[] wholes)
        {
            for (int i = 0; i < wholes.Length; i++)
                Marshal.WriteInt32(bytes, offset + 4 * i, wholes[i]);
            return;
        }
        throw new InvalidOperationException($"the harness can't write a {type}");
    }

    delegate bool Player(int line, ref ShownValues values);

    // Plays a run of lines shown once as the runner will: from the bytes of the made event (`Entity self; int line;`
    // and then the values, each where C puts it), through the class's IShownOnce (or, a static [ViewCall], its
    // `Purr__Called`). False where the class says it has no such line, or it threw.
    static bool Play(Player shown, int id, MethodInfo plays, out Exception thrown)
    {
        thrown = null;
        var types = plays.GetParameters().Select(p => p.ParameterType).ToArray();
        var at = new int[types.Length];
        int end = 16 + 4;
        for (int i = 0; i < types.Length; i++)
        {
            Layout(types[i], out int size, out int align);
            int offset = (end + align - 1) / align * align;
            // An enum's width goes with where it is, as IdentityWeave reads one
            at[i] = types[i].IsEnum ? offset | size << 24 : offset;
            end = offset + size;
        }
        var bytes = Marshal.AllocHGlobal((end + 7) / 8 * 8);
        try
        {
            // What a value isn't read from stays a pattern no value has
            for (int i = 0; i < (end + 7) / 8 * 8; i++)
                Marshal.WriteByte(bytes, i, 0xA5);
            Marshal.WriteInt32(bytes, 16, id);
            for (int i = 0; i < types.Length; i++)
                Write(bytes, at[i] & 0xFFFFFF, Value(types[i], i));
            // (the frame's packet, of which the harness has the texts alone: each by its place)
            var values = new ShownValues(bytes, at, place => "text " + (place - 1000).ToString(CultureInfo.InvariantCulture));
            try
            {
                return shown(id, ref values);
            }
            catch (Exception e)
            {
                thrown = e;
                return false;
            }
        }
        finally
        {
            Marshal.FreeHGlobal(bytes);
        }
    }

    // What an exception says of where it was thrown: the first line of its trace that has a file
    static string Thrown(Exception e, string home)
    {
        var frame = new StackTrace(e, true).GetFrames().FirstOrDefault(f => f.GetFileName() != null);
        if (frame == null)
            return e.GetType().Name + " at no line of a file";
        string file = Path.GetFullPath(frame.GetFileName()).Replace('\\', '/');
        string from = Path.GetFullPath(home).Replace('\\', '/').TrimEnd('/') + "/";
        if (file.StartsWith(from, StringComparison.OrdinalIgnoreCase))
            file = file.Substring(from.Length);
        return $"{e.GetType().Name} at {file}:{frame.GetFileLineNumber()}";
    }

    // Another value of the field's type: what a tick would have written
    static object Changed(object value, Type type)
    {
        if (type.IsEnum)
        {
            var values = Enum.GetValues(type);
            int at = Array.IndexOf(values, value);
            return values.GetValue((at + 1) % values.Length);
        }
        switch (value)
        {
            case bool b: return !b;
            case byte b: return (byte)(b + 1);
            case char c: return (char)(c + 1);
            case int i: return i - 1;
            case long l: return l - 1;
            case float f: return f + 0.5f;
            case double d: return d + 0.5;
            case string s: return s + "!";
            case null when type == typeof(string): return "!";
            case Entity e: return new Entity(e.birth + 1, e.lineage);
            case global::UnityEngine.Vector2 v: v.x += 1; return v;
            case global::UnityEngine.Vector3 v: v.x += 1; return v;
            case global::UnityEngine.Vector4 v: v.x += 1; return v;
            case global::UnityEngine.Quaternion v: v.x += 1; return v;
            case global::UnityEngine.Color v: v.r += 1; return v;
            case global::UnityEngine.Vector2Int v: return new global::UnityEngine.Vector2Int(v.x + 1, v.y);
            case global::UnityEngine.Vector3Int v: return new global::UnityEngine.Vector3Int(v.x + 1, v.y, v.z);
            case global::Unity.Mathematics.float2 v: return new global::Unity.Mathematics.float2(v.x + 1, v.y);
            case global::Unity.Mathematics.float3 v: return new global::Unity.Mathematics.float3(v.x + 1, v.y, v.z);
            case global::Unity.Mathematics.float4 v: return new global::Unity.Mathematics.float4(v.x + 1, v.y, v.z, v.w);
            case global::Unity.Mathematics.int2 v: return new global::Unity.Mathematics.int2(v.x + 1, v.y);
            case global::Unity.Mathematics.int3 v: return new global::Unity.Mathematics.int3(v.x + 1, v.y, v.z);
        }
        throw new InvalidOperationException($"the harness can't change a {type}");
    }

    static string Text(object value)
    {
        switch (value)
        {
            case null: return "null";
            case bool b: return b ? "true" : "false";
            case float f: return f.ToString("R", CultureInfo.InvariantCulture);
            case double d: return d.ToString("R", CultureInfo.InvariantCulture);
            case string s: return "\"" + s + "\"";
            case char c: return "'" + c + "'";
            case Entity e: return "Entity(" + e.birth.ToString(CultureInfo.InvariantCulture) + ", " + e.lineage.ToString(CultureInfo.InvariantCulture) + ")";
            case global::PurrNet.PlayerID player: return "the player at place " + player.id.value.ToString(CultureInfo.InvariantCulture);
            case IFormattable plain when value.GetType().IsPrimitive || value.GetType().IsEnum: return plain.ToString(null, CultureInfo.InvariantCulture);
        }
        if (Reals(value) is float[] reals)
            return "(" + string.Join(", ", reals.Select(r => r.ToString("R", CultureInfo.InvariantCulture))) + ")";
        if (Wholes(value) is int[] wholes)
            return "(" + string.Join(", ", wholes.Select(w => w.ToString(CultureInfo.InvariantCulture))) + ")";
        return value.GetType().Name;
    }
}
