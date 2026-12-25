// purr-cs --math-stand-in <UnityEngine.CoreModule.dll> <UnityEngine.Math.cs> <Lowerer.Unity.Colors.cs>
// Writes, from a Unity's own assembly (Editor/Data/Managed/UnityEngine/UnityEngine.CoreModule.dll, read as a file:
// nothing of Unity's runs), the two files that follow Unity's math member by member: the stand-in's declarations of
// Mathf, Vector2/3/4, Vector2Int/3Int, Quaternion and Color (every public member Unity hasn't marked obsolete, only
// its signature), and the lowering's table of Color's named colors with each one's exact value. Run for a newer
// Unity, the coverage test (MathCoverage.cs) then fails for each member that Unity added, until it is decided.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
using System.Reflection.PortableExecutable;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

static partial class Program
{
    static int MathStandIn(string unity, string standInFile, string colorsFile)
    {
        // The version is the folder's name the Editor is in: .../Editor/6000.6.3f1/Editor/Data/Managed/...
        string version = Path.GetFullPath(unity).Split(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
            .FirstOrDefault(part => part.Length > 4 && char.IsDigit(part[0]) && part.Count(c => c == '.') == 2 && part.Any(char.IsLetter)) ?? "of an unknown version";
        var theirs = CSharpCompilation.Create("Unity", new SyntaxTree[0], new[] { MetadataReference.CreateFromFile(typeof(object).Assembly.Location), MetadataReference.CreateFromFile(unity) });
        var ours = CSharpCompilation.Create("StandIn", new SyntaxTree[0], References());

        var leftOut = new List<string>();
        var body = new StringBuilder();
        foreach (var name in MathTypes)
        {
            var type = theirs.GetTypeByMetadataName("UnityEngine." + name);
            if (type == null)
            {
                Console.Error.WriteLine($"purr-cs: {unity} has no UnityEngine.{name}");
                return 1;
            }
            bool known(ITypeSymbol t) => t.SpecialType != SpecialType.None
                || t is IArrayTypeSymbol array && known(array.ElementType)
                || t is INamedTypeSymbol named && (named.ContainingNamespace?.ToDisplayString() == "UnityEngine" && !named.IsGenericType && (MathTypes.Contains(named.Name) || ours.GetTypeByMetadataName("UnityEngine." + named.Name) != null)
                    || named.ContainingNamespace?.ToDisplayString() == "System" && (named.Name == "IFormatProvider" || named.Name == "IFormattable" || named.Name == "IEquatable" && named.TypeArguments.All(known)));

            var interfaces = type.Interfaces.Where(known).Select(TypeText).ToList();
            body.Append("\n    public partial struct ").Append(name).Append(interfaces.Count > 0 ? " : " + string.Join(", ", interfaces) : "").Append("\n    {\n");
            foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
            {
                if (member.GetAttributes().Any(a => a.AttributeClass?.Name == "ObsoleteAttribute"))
                    continue;
                string text = null;
                bool takes = true;
                switch (member)
                {
                    case IFieldSymbol field:
                        takes = known(field.Type);
                        text = field.IsConst ? $"public const {TypeText(field.Type)} {field.Name} = {Literal(field.ConstantValue)};"
                            : $"public {(field.IsStatic ? "static readonly " : "")}{TypeText(field.Type)} {field.Name};";
                        break;
                    case IPropertySymbol property:
                    {
                        takes = known(property.Type) && property.Parameters.All(p => known(p.Type));
                        bool get = property.GetMethod?.DeclaredAccessibility == Accessibility.Public, set = property.SetMethod?.DeclaredAccessibility == Accessibility.Public;
                        string what = property.IsIndexer ? "this[" + Parameters(property.Parameters) + "]" : property.Name;
                        text = $"public {(property.IsStatic ? "static " : "")}{TypeText(property.Type)} {what} {{ {(get ? "get => default; " : "")}{(set ? "set { } " : "")}}}";
                        break;
                    }
                    case IMethodSymbol method when method.MethodKind == MethodKind.Ordinary || method.MethodKind == MethodKind.Constructor
                        || method.MethodKind == MethodKind.UserDefinedOperator || method.MethodKind == MethodKind.Conversion:
                    {
                        takes = !method.IsGenericMethod && known(method.ReturnType) && method.Parameters.All(p => known(p.Type));
                        string parameters = "(" + Parameters(method.Parameters) + ")";
                        var outs = method.Parameters.Where(p => p.RefKind == RefKind.Out).Select(p => Identifier(p.Name) + " = default; ").ToList();
                        string gives = method.ReturnsVoid ? "{ " + string.Concat(outs) + "}" : outs.Count == 0 ? "=> default;" : "{ " + string.Concat(outs) + "return default; }";
                        if (method.MethodKind == MethodKind.Constructor)
                            text = $"public {name}{parameters} {{ this = default; }}";
                        else if (method.MethodKind == MethodKind.Conversion)
                            text = $"public static {(method.Name == "op_Implicit" ? "implicit" : "explicit")} operator {TypeText(method.ReturnType)}{parameters} {gives}";
                        else if (method.MethodKind == MethodKind.UserDefinedOperator)
                            text = $"public static {TypeText(method.ReturnType)} operator {SyntaxFacts.GetText(SyntaxFacts.GetOperatorKind(method.MetadataName))}{parameters} {gives}";
                        else
                            text = $"public {(method.IsStatic ? "static " : "")}{(method.IsOverride ? "override " : "")}{TypeText(method.ReturnType)} {method.Name}{parameters} {gives}";
                        break;
                    }
                }
                if (text == null)
                    continue;
                if (takes)
                    body.Append("        ").Append(text).Append('\n');
                else
                    leftOut.Add(member.ToDisplayString(SymbolDisplayFormat.CSharpShortErrorMessageFormat));
            }
            body.Append("    }\n");
        }

        var standIn = new StringBuilder();
        standIn.Append("// Written by `purr-cs --math-stand-in` from Unity ").Append(version).Append("'s own UnityEngine.CoreModule.dll, and not by hand\n");
        standIn.Append("// (compiler/csharp/Cli/MathStandIn.cs): Unity's Mathf, Vector2, Vector3, Vector4, Vector2Int, Vector3Int, Quaternion\n");
        standIn.Append("// and Color as that Unity declares them, every public member it hasn't marked obsolete, only its signature. The\n");
        standIn.Append("// lowering's coverage test (`purr-cs --tests`, unity-math-coverage) goes through every one: each lowers to Purr or\n");
        standIn.Append("// is refused with its reason. Written again from a newer Unity, that test fails for what the Unity added.\n");
        if (leftOut.Count > 0)
        {
            standIn.Append("//\n// Left out, each for a type in it that this stand-in has none of (a conversion to Unity.Mathematics' type is declared\n");
            standIn.Append("// by that one's stand-in, compiler/csharp/MathematicsStubs):\n");
            foreach (var member in leftOut)
                standIn.Append("//   ").Append(member).Append('\n');
        }
        standIn.Append("\nusing System;\n\nnamespace UnityEngine\n{").Append(body).Append("}\n");
        File.WriteAllText(standInFile, standIn.ToString());

        // Color's named colors: each is `new Color(r, g, b, a)` of four numbers (or three), which its getter's code holds
        var colors = new List<(string Name, float[] Parts)>();
        var same = new List<(string Name, string Other)>();
        using (var stream = File.OpenRead(unity))
        using (var image = new PEReader(stream))
        {
            var metadata = image.GetMetadataReader();
            foreach (var handle in metadata.TypeDefinitions)
            {
                var type = metadata.GetTypeDefinition(handle);
                if (metadata.GetString(type.Name) != "Color" || metadata.GetString(type.Namespace) != "UnityEngine")
                    continue;
                var named = new HashSet<string>(theirs.GetTypeByMetadataName("UnityEngine.Color").GetMembers().OfType<IPropertySymbol>()
                    .Where(p => p.IsStatic && p.DeclaredAccessibility == Accessibility.Public && p.Type.Name == "Color" && !p.GetAttributes().Any(a => a.AttributeClass?.Name == "ObsoleteAttribute")).Select(p => p.Name));
                foreach (var methodHandle in type.GetMethods())
                {
                    var method = metadata.GetMethodDefinition(methodHandle);
                    string name = metadata.GetString(method.Name);
                    if (!name.StartsWith("get_", StringComparison.Ordinal) || (method.Attributes & MethodAttributes.Static) == 0 || !named.Remove(name.Substring(4)))
                        continue;
                    var code = image.GetMethodBody(method.RelativeVirtualAddress).GetILBytes();
                    // One color that is another (`gray` is `grey`): call (0x28) of that one's getter, a method of this
                    // assembly (its token's table is 0x06); ret (0x2A)
                    if (code.Length == 6 && code[0] == 0x28 && code[4] == 0x06 && code[5] == 0x2A)
                    {
                        var other = metadata.GetMethodDefinition(MetadataTokens.MethodDefinitionHandle(BitConverter.ToInt32(code, 1) & 0xFFFFFF));
                        same.Add((name.Substring(4), metadata.GetString(other.Name).Substring(4)));
                        continue;
                    }
                    // ldc.r4 (0x22) and its four bytes, three or four times; newobj (0x73) and its token; ret (0x2A)
                    var parts = new List<float>();
                    int at = 0;
                    while (at + 5 <= code.Length && code[at] == 0x22)
                    {
                        parts.Add(BitConverter.ToSingle(code, at + 1));
                        at += 5;
                    }
                    if ((parts.Count != 3 && parts.Count != 4) || at + 6 != code.Length || code[at] != 0x73 || code[at + 5] != 0x2A)
                    {
                        Console.Error.WriteLine($"purr-cs: Color.{name.Substring(4)}'s code isn't `new Color(r, g, b, a)` of numbers: its value isn't read ({BitConverter.ToString(code)})");
                        return 1;
                    }
                    if (parts.Count == 3)
                        parts.Add(1);
                    colors.Add((name.Substring(4), parts.ToArray()));
                }
                foreach (var missing in named)
                {
                    Console.Error.WriteLine($"purr-cs: Color.{missing} has no code to read its value from");
                    return 1;
                }
                foreach (var (name, other) in same)
                {
                    int at = colors.FindIndex(c => c.Name == other);
                    if (at < 0)
                    {
                        Console.Error.WriteLine($"purr-cs: Color.{name} is Color.{other}, whose value isn't read");
                        return 1;
                    }
                    colors.Add((name, colors[at].Parts));
                }
            }
        }
        var table = new StringBuilder();
        table.Append("// Written by `purr-cs --math-stand-in` from Unity ").Append(version).Append("'s own UnityEngine.CoreModule.dll, and not by hand\n");
        table.Append("// (compiler/csharp/Cli/MathStandIn.cs): each of Color's named colors as Purr's Color of exactly Unity's numbers.\n\n");
        table.Append("using System.Collections.Generic;\n\nnamespace PurrNet.Cheetah.CSharp\n{\n    public sealed partial class Lowerer\n    {\n");
        table.Append("        static readonly Dictionary<string, string> Colors = new Dictionary<string, string>\n        {\n");
        foreach (var (name, parts) in colors)
            table.Append("            [\"").Append(name).Append("\"] = \"Color(").Append(string.Join(", ", parts.Select(p => p.ToString("R", CultureInfo.InvariantCulture)))).Append(")\",\n");
        table.Append("        };\n    }\n}\n");
        File.WriteAllText(colorsFile, table.ToString());
        Console.WriteLine($"{standInFile}: Unity {version}'s math, {leftOut.Count} member(s) left out; {colorsFile}: {colors.Count} named colors");
        return 0;
    }

    static string TypeText(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);

    static string Identifier(string name) => SyntaxFacts.GetKeywordKind(name) != SyntaxKind.None ? "@" + name : name;

    static string Parameters(IEnumerable<IParameterSymbol> parameters) => string.Join(", ", parameters.Select(p =>
        (p.RefKind == RefKind.Ref ? "ref " : p.RefKind == RefKind.Out ? "out " : p.RefKind == RefKind.In ? "in " : p.IsParams ? "params " : "")
        + TypeText(p.Type) + " " + Identifier(p.Name) + (p.HasExplicitDefaultValue ? " = " + Literal(p.ExplicitDefaultValue) : "")));

    static string Literal(object value) => value switch
    {
        null => "default",
        float f when float.IsPositiveInfinity(f) => "float.PositiveInfinity",
        float f when float.IsNegativeInfinity(f) => "float.NegativeInfinity",
        float f when float.IsNaN(f) => "float.NaN",
        float f => f.ToString("R", CultureInfo.InvariantCulture) + "f",
        double d => d.ToString("R", CultureInfo.InvariantCulture) + "d",
        bool b => b ? "true" : "false",
        string s => SymbolDisplay.FormatLiteral(s, true),
        _ => Convert.ToString(value, CultureInfo.InvariantCulture),
    };
}
