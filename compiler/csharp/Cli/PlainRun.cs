// --expect-csharp <file>: what a test's simulated classes do when C# itself runs them, for a test in C to hold the
// same C#'s Purr to. The folder's C# is compiled as it is (against the stand-ins it is lowered against) and loaded;
// an object of each class the file's first line names is made with `new`, its lists made as Unity makes a
// serialized list, and each of its [Simulate] methods called in the order they are declared, tick after tick. After
// each tick every public field of the class that is a number, a bool or an enum is written down, an enum as its
// number.
//
// The file is a C header, `<name>.csharp.expected` in the test's folder, and its first line says what is run:
//
//     // purr-cs --expect-csharp: Walls 16, Strays 1
//
// each class with how many ticks. `purr-cs --tests` holds the rest of the file to what the C# gives, and `--update`
// rewrites it. Nothing of the simulation runs here: no entity, no schedule, no other object. So it is for C# that
// reads and changes its own object alone, where what C# means by an expression is the question (a [Flags] enum's
// operators: compiler/csharp/tests/identity-flags, compiler/tests/e2e/identity_flags_test.c). The stand-ins' Mathf and
// vectors only declare what they have, so a working one of each is compiled in with the test (Plain/UnityMath.cs).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Text;

static class PlainRun
{
    const string First = "// purr-cs --expect-csharp: ";

    public static string Run(Compilation game, string expected)
    {
        string first = File.Exists(expected) ? File.ReadLines(expected).FirstOrDefault() ?? "" : "";
        if (!first.StartsWith(First, StringComparison.Ordinal))
        {
            Console.Error.WriteLine($"purr-cs: `{expected}` starts with what is run, each class with its ticks: `{First}Walls 16, Strays 1`");
            return null;
        }
        // (a type of the test's own assembly is taken before a reference's of the same name)
        using (var math = typeof(PlainRun).Assembly.GetManifestResourceStream("UnityMath.cs"))
            game = game.AddSyntaxTrees(CSharpSyntaxTree.ParseText(SourceText.From(math, Encoding.UTF8), (CSharpParseOptions)game.SyntaxTrees.First().Options, "UnityMath.cs"));
        using var image = new MemoryStream();
        var emitted = game.Emit(image);
        if (!emitted.Success)
        {
            Console.Error.WriteLine("purr-cs: the test's C# doesn't compile as plain C#:");
            foreach (var error in emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error))
                Console.Error.WriteLine(error.ToString());
            return null;
        }
        var assembly = Assembly.Load(image.ToArray());
        var text = new StringBuilder(first).Append('\n');
        text.Append("// What C# itself gives for this folder's classes: each made with `new`, its [Simulate] methods called in the\n");
        text.Append("// order they are declared, tick after tick, and its public fields that are numbers, bools and enums written down\n");
        text.Append("// after each tick, an enum as its number. `purr-cs --tests` holds this file to the C# (`--update` rewrites it),\n");
        text.Append("// and a test in C includes it to hold the same C#'s Purr to it (compiler/csharp/Cli/PlainRun.cs).\n");
        foreach (var asked in first.Substring(First.Length).Split(',').Select(part => part.Trim()).Where(part => part.Length > 0))
        {
            var words = asked.Split(' ');
            var type = assembly.GetType(words[0]);
            if (words.Length != 2 || type == null || !int.TryParse(words[1], NumberStyles.None, CultureInfo.InvariantCulture, out int ticks) || ticks < 1)
            {
                Console.Error.WriteLine($"purr-cs: `{expected}` asks for `{asked}`, which is no class of the test's with its ticks (`Walls 16`)");
                return null;
            }
            const BindingFlags Own = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;
            var methods = type.GetMethods(Own).Where(m => m.GetCustomAttributes().Any(a => a.GetType().Name == "SimulateAttribute") && m.GetParameters().Length == 0)
                .OrderBy(m => m.MetadataToken).ToList();
            var fields = type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.DeclaredOnly).OrderBy(f => f.MetadataToken).ToList();
            var written = fields.Where(f => CType(f.FieldType) != null).ToList();
            if (methods.Count == 0 || written.Count == 0)
            {
                Console.Error.WriteLine($"purr-cs: `{type.Name}` has no [Simulate] method that takes nothing, or no public field that is a number, a bool or an enum");
                return null;
            }
            object made;
            try
            {
                made = Activator.CreateInstance(type);
                foreach (var list in fields.Where(f => f.FieldType.IsGenericType && f.FieldType.GetGenericTypeDefinition() == typeof(List<>) && f.GetValue(made) == null))
                    list.SetValue(made, Activator.CreateInstance(list.FieldType));
            }
            catch (Exception e)
            {
                Console.Error.WriteLine($"purr-cs: `new {type.Name}()` threw as plain C#: {(e.InnerException ?? e).Message}");
                return null;
            }
            text.Append("\ntypedef struct csharp_").Append(type.Name).Append(" {\n");
            foreach (var field in written)
                text.Append("    ").Append(CType(field.FieldType)).Append(' ').Append(field.Name).Append(";\n");
            text.Append("} csharp_").Append(type.Name).Append(";\n\n");
            text.Append("static const csharp_").Append(type.Name).Append(" CSHARP_").Append(type.Name).Append('[').Append(ticks.ToString(CultureInfo.InvariantCulture)).Append("] = {\n");
            for (int tick = 1; tick <= ticks; tick++)
            {
                foreach (var method in methods)
                {
                    try
                    {
                        method.Invoke(made, null);
                    }
                    catch (TargetInvocationException e)
                    {
                        Console.Error.WriteLine($"purr-cs: `{type.Name}.{method.Name}` threw as plain C# in tick {tick}: {(e.InnerException ?? e).Message}");
                        return null;
                    }
                }
                text.Append("    {").Append(string.Join(", ", written.Select(f => Number(f.GetValue(made))))).Append("},\n");
            }
            text.Append("};\n");
        }
        return text.ToString();
    }

    // The C type a field's value is written as, or null for one that is not written (text, a list, a struct)
    static string CType(Type type)
    {
        if (type.IsEnum || type == typeof(bool) || type == typeof(int) || type == typeof(byte) || type == typeof(sbyte) || type == typeof(short) || type == typeof(ushort))
            return "int";
        return type == typeof(long) ? "long long" : type == typeof(float) ? "float" : type == typeof(double) ? "double" : null;
    }

    static string Number(object value)
    {
        switch (value)
        {
            case bool yes:
                return yes ? "1" : "0";
            case float real:
            {
                string said = real.ToString("R", CultureInfo.InvariantCulture);
                return (said.Contains(".") || said.Contains("E") ? said : said + ".0") + "f";
            }
            case double real:
            {
                string said = real.ToString("R", CultureInfo.InvariantCulture);
                return said.Contains(".") || said.Contains("E") ? said : said + ".0";
            }
            case long whole:
                return whole.ToString(CultureInfo.InvariantCulture) + "LL";
        }
        return Convert.ToInt64(value, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
    }
}
