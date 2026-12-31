// purr-cs --physics-stand-in <UnityEngine.Physics.cs> <UnityEngine.PhysicsModule.dll>...
// purr-cs --physics-stand-in --check <UnityEngine.Physics.cs> <UnityEngine.PhysicsModule.dll>...
// Writes, from Unitys' own assemblies (Editor/Data/Managed/UnityEngine/UnityEngine.PhysicsModule.dll of each editor,
// and the UnityEngine.CoreModule.dll and UnityEngine.VehiclesModule.dll beside it, read as files: nothing of Unity's
// runs), the stand-in that follows
// Unity's physics member by member: each type of PhysicsTypes with every public member any of those Unitys has, but
// what one marks obsolete as an error, only its signature. A member some of them mark obsolete with a warning is
// there with the mark (game code still writes `velocity` and `drag`), and one that only some of them have says which.
// The coverage test (PhysicsCoverage.cs) then goes through every member of PhysicsCovered: run for a newer Unity, it
// fails for each member that Unity added, until it is decided. With --check, nothing is written: the file must be
// what those assemblies give, which is how a test holds the stand-in to the editors a machine has.
//
// purr-cs --physics2d-stand-in [--check] <UnityEngine.Physics2D.cs> <UnityEngine.Physics2DModule.dll>...
// The same of Unity's 2D physics: each type of Physics2DTypes, from each editor's UnityEngine.Physics2DModule.dll, and
// the coverage (Physics2DCoverage.cs) goes through every member of Physics2DCovered.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

static partial class Program
{
    // The types the stand-in declares from Unity's own, in this order: LayerMask and Ray are CoreModule's, the rest
    // the physics module's. A member of another type that the stand-ins have none of is left out, and the file's
    // header says so, as it says each event (which nothing simulated subscribes to).
    static readonly string[] PhysicsTypes =
    {
        "Rigidbody", "ForceMode", "RigidbodyConstraints", "RigidbodyInterpolation", "CollisionDetectionMode",
        "QueryTriggerInteraction", "LayerMask", "Physics", "RaycastHit", "Collider", "Ray", "Collision", "ContactPoint",
        // Unity's joints and what their members take and give (Lowerer.Unity.Physics.Joints.Code)
        "Joint", "HingeJoint", "FixedJoint", "SpringJoint", "CharacterJoint", "ConfigurableJoint", "JointLimits", "JointMotor",
        "JointSpring", "SoftJointLimit", "SoftJointLimitSpring", "JointDrive", "ConfigurableJointMotion", "RotationDriveMode",
        "JointProjectionMode",
        // Unity's CharacterController and what its members take and give (Lowerer.Unity.Controller.cs)
        "CharacterController", "CollisionFlags", "ControllerColliderHit",
        // Unity's WheelCollider and what its members take and give, the vehicles module's (Lowerer.Unity.Physics.Wheels.cs)
        "WheelCollider", "WheelHit", "WheelFrictionCurve",
    };

    static string UnityVersionOf(string path) =>
        Path.GetFullPath(path).Split(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)
            .FirstOrDefault(part => part.Length > 4 && char.IsDigit(part[0]) && part.Count(c => c == '.') == 2 && part.Any(char.IsLetter)) ?? "of an unknown version";

    // Unity's 2D physics, the same way, from UnityEngine.Physics2DModule.dll (UnityStubs/UnityEngine.Physics2D.cs):
    // Rigidbody2D and what its members take and give, Physics2D and its queries', and BoxCollider2D, a kind of collider
    // the simulation's code is told to reach as its Collider2D
    static readonly string[] Physics2DTypes =
    {
        "Rigidbody2D", "ForceMode2D", "RigidbodyType2D", "RigidbodyConstraints2D", "RigidbodyInterpolation2D",
        "RigidbodySleepMode2D", "CollisionDetectionMode2D", "PhysicsMaterial2D", "PhysicsMaterialCombine2D", "Collider2D", "ContactFilter2D",
        "RaycastHit2D", "ContactPoint2D", "ColliderDistance2D", "Collision2D", "Physics2D", "CapsuleDirection2D",
        "BoxCollider2D",
        // A one-way platform's effector, whose rotationalOffset the simulation's code sets (Lowerer.Unity.Physics2D.Platform)
        "Effector2D", "PlatformEffector2D",
    };

    static int PhysicsStandIn(string standInFile, List<string> unitys, bool check) =>
        PhysicsStandIn(standInFile, unitys, check, "--physics-stand-in", "UnityEngine.PhysicsModule.dll", PhysicsTypes, string.Join(", ", PhysicsCovered), "unity-physics-coverage");

    static int Physics2DStandIn(string standInFile, List<string> unitys, bool check) =>
        PhysicsStandIn(standInFile, unitys, check, "--physics2d-stand-in", "UnityEngine.Physics2DModule.dll", Physics2DTypes, string.Join(", ", Physics2DCovered.Select(c => c.Type)), "unity-physics2d-coverage", lists: true);

    // `lists`: a member that takes or gives .NET's List<T> of a type the stand-ins have is written too (2D's GetContacts,
    // Cast and the queries' forms that fill a list of the caller's, unity-physics2d item 2), with its `using`
    static int PhysicsStandIn(string standInFile, List<string> unitys, bool check, string command, string module, string[] physicsTypes, string covered, string coverage,
                              bool lists = false)
    {
        if (unitys.Count == 0)
        {
            Console.Error.WriteLine($"purr-cs: {command} needs one Unity's {module} at least");
            return 1;
        }
        var ours = CSharpCompilation.Create("StandIn", new SyntaxTree[0], References());
        // Oldest first, whatever order they're given in: the file is the same for the same Unitys
        long[] numbers(string version) => System.Text.RegularExpressions.Regex.Matches(version, "[0-9]+").Select(m => long.Parse(m.Value)).ToArray();
        unitys = unitys.OrderBy(u => numbers(UnityVersionOf(u)), Comparer<long[]>.Create((a, b) =>
        {
            for (int i = 0; i < Math.Min(a.Length, b.Length); i++)
            {
                if (a[i] != b[i])
                    return a[i].CompareTo(b[i]);
            }
            return a.Length.CompareTo(b.Length);
        })).ThenBy(UnityVersionOf, StringComparer.Ordinal).ToList();
        var versions = unitys.Select(UnityVersionOf).ToList();
        // Each member by type, then by its signature (its name and its parameters' types): the newest Unity's text of
        // it, its obsolete mark, and which Unitys have it
        var texts = new Dictionary<string, List<(string Key, string Signature, string Text, string Obsolete, int Order)>>();
        var held = new Dictionary<string, Dictionary<string, HashSet<string>>>();     // type -> signature -> versions
        var kinds = new Dictionary<string, string>();
        var bases = new Dictionary<string, string>(); // a class under another the stand-in has (BoxCollider2D, Collider2D's)
        var leftOut = new SortedSet<string>(StringComparer.Ordinal);
        for (int u = 0; u < unitys.Count; u++)
        {
            string core = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(unitys[u])), "UnityEngine.CoreModule.dll");
            if (!File.Exists(unitys[u]) || !File.Exists(core))
            {
                Console.Error.WriteLine($"purr-cs: {unitys[u]} isn't a Unity's {module} with its UnityEngine.CoreModule.dll beside it");
                return 1;
            }
            // Unity's assemblies name System.Enum and System.ValueType as mscorlib's or netstandard's: this runtime's
            // facades of those forward them to its own base library, or an enum would read as a class
            string runtime = Path.GetDirectoryName(typeof(object).Assembly.Location);
            string vehicles = Path.Combine(Path.GetDirectoryName(core), "UnityEngine.VehiclesModule.dll"); // (WheelCollider's)
            var theirs = CSharpCompilation.Create("Unity", new SyntaxTree[0], new[] { typeof(object).Assembly.Location, unitys[u], core, vehicles }.Where(File.Exists)
                .Concat(new[] { "mscorlib.dll", "netstandard.dll", "System.Runtime.dll" }.Select(f => Path.Combine(runtime, f)).Where(File.Exists))
                .Select(f => MetadataReference.CreateFromFile(f)));
            static bool behaviour(INamedTypeSymbol t)
            {
                for (var at = t.BaseType; at != null; at = at.BaseType)
                    if (at.Name == "Behaviour" && at.ContainingNamespace?.ToDisplayString() == "UnityEngine")
                        return true;
                return false;
            }
            bool known(ITypeSymbol t) => t.SpecialType != SpecialType.None
                || t is IArrayTypeSymbol array && known(array.ElementType)
                || t is INamedTypeSymbol named && (named.ContainingNamespace?.ToDisplayString() == "UnityEngine" && !named.IsGenericType
                    && (physicsTypes.Contains(named.Name) || ours.GetTypeByMetadataName("UnityEngine." + named.Name) != null))
                || lists && t is INamedTypeSymbol list && list.IsGenericType && list.Name == "List" && list.TypeArguments.Length == 1
                    && list.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic" && known(list.TypeArguments[0]);
            foreach (var name in physicsTypes)
            {
                var type = theirs.GetTypeByMetadataName("UnityEngine." + name);
                if (type == null)
                {
                    Console.Error.WriteLine($"purr-cs: {unitys[u]} (with its CoreModule) has no UnityEngine.{name}");
                    return 1;
                }
                // A class as Unity declares it: a component (Rigidbody, Collider), one that is a Behaviour, which can be
                // turned off (Collider2D: its `enabled` is the Behaviour's), a class of statics alone, which Physics is
                // (Unity's is no static class, and is never made), or a class of its own that Unity makes and hands a
                // message (Collision)
                bool statics = !type.GetMembers().Any(m => !m.IsStatic && m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                    && (m is IPropertySymbol || m is IFieldSymbol || m is IEventSymbol || m is IMethodSymbol made && made.MethodKind != MethodKind.Constructor));
                string kind = type.TypeKind == TypeKind.Enum ? "enum" : type.TypeKind == TypeKind.Struct ? "struct"
                    : type.IsStatic || type.IsAbstract && type.IsSealed || type.BaseType?.SpecialType == SpecialType.System_Object && statics ? "static class"
                    : type.BaseType?.SpecialType == SpecialType.System_Object ? "plain class" : behaviour(type) ? "behaviour" : "class";
                if (kinds.TryGetValue(name, out var was) && was != kind)
                {
                    Console.Error.WriteLine($"purr-cs: UnityEngine.{name} is a {was} in one Unity and a {kind} in another");
                    return 1;
                }
                kinds[name] = kind;
                if (type.TypeKind == TypeKind.Class && type.BaseType != null && physicsTypes.Contains(type.BaseType.Name)
                    && type.BaseType.ContainingNamespace?.ToDisplayString() == "UnityEngine")
                    bases[name] = type.BaseType.Name;
                if (!texts.ContainsKey(name))
                {
                    texts[name] = new List<(string, string, string, string, int)>();
                    held[name] = new Dictionary<string, HashSet<string>>(StringComparer.Ordinal);
                }
                int order = 0;
                foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
                {
                    var obsolete = member.GetAttributes().FirstOrDefault(a => a.AttributeClass?.Name == "ObsoleteAttribute");
                    if (obsolete != null && obsolete.ConstructorArguments.Length > 1 && obsolete.ConstructorArguments[1].Value is true)
                        continue;
                    string mark = obsolete == null ? null : obsolete.ConstructorArguments.Length > 0 && obsolete.ConstructorArguments[0].Value is string said ? said : "";
                    string text = null;
                    bool takes = true;
                    switch (member)
                    {
                        case IEventSymbol _:
                            leftOut.Add(member.ToDisplayString(SymbolDisplayFormat.CSharpShortErrorMessageFormat) + " (an event)");
                            continue;
                        case IFieldSymbol field when kind == "enum":
                            if (field.Name == "value__")
                                continue;
                            text = $"{field.Name} = {Convert.ToString(field.ConstantValue, System.Globalization.CultureInfo.InvariantCulture)},";
                            break;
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
                            // (a value that only holds what it's given, as a WheelHit does, holds it: the package's API, run
                            // on the stand-ins by the weaver's tests, hands them on)
                            bool holds = kind == "struct" && get && set && !property.IsStatic && !property.IsIndexer
                                && !type.InstanceConstructors.Any(c => c.Parameters.Length > 0);
                            text = $"public {(property.IsStatic ? "static " : "")}{TypeText(property.Type)} {what} {{ {(holds ? "get; set; " : (get ? "get => default; " : "") + (set ? "set { } " : ""))}}}";
                            break;
                        }
                        // A class of statics alone is never made: its constructor is no member to have
                        case IMethodSymbol made when made.MethodKind == MethodKind.Constructor && kind == "static class":
                            continue;
                        case IMethodSymbol method when method.MethodKind == MethodKind.Ordinary || method.MethodKind == MethodKind.Constructor
                            || method.MethodKind == MethodKind.UserDefinedOperator || method.MethodKind == MethodKind.Conversion:
                        {
                            takes = !method.IsGenericMethod && known(method.ReturnType) && method.Parameters.All(p => known(p.Type));
                            string parameters = "(" + Parameters(method.Parameters) + ")";
                            var outs = method.Parameters.Where(p => p.RefKind == RefKind.Out).Select(p => Identifier(p.Name) + " = default; ").ToList();
                            string gives = method.ReturnsVoid ? "{ " + string.Concat(outs) + "}" : outs.Count == 0 ? "=> default;" : "{ " + string.Concat(outs) + "return default; }";
                            if (method.MethodKind == MethodKind.Constructor)
                                text = kind == "struct" ? $"public {name}{parameters} {{ this = default; }}" : $"public {name}{parameters} {{ }}";
                            else if (method.MethodKind == MethodKind.Conversion)
                                text = $"public static {(method.Name == "op_Implicit" ? "implicit" : "explicit")} operator {TypeText(method.ReturnType)}{parameters} {gives}";
                            else if (method.MethodKind == MethodKind.UserDefinedOperator)
                                text = $"public static {TypeText(method.ReturnType)} operator {Microsoft.CodeAnalysis.CSharp.SyntaxFacts.GetText(Microsoft.CodeAnalysis.CSharp.SyntaxFacts.GetOperatorKind(method.MetadataName))}{parameters} {gives}";
                            else
                                text = $"public {(method.IsStatic ? "static " : "")}{(method.IsOverride ? "override " : "")}{TypeText(method.ReturnType)} {method.Name}{parameters} {gives}";
                            break;
                        }
                    }
                    if (text == null)
                        continue;
                    if (!takes)
                    {
                        leftOut.Add(member.ToDisplayString(SymbolDisplayFormat.CSharpShortErrorMessageFormat));
                        continue;
                    }
                    string signature = member.Kind + " " + member.ToDisplayString(SymbolDisplayFormat.CSharpErrorMessageFormat);
                    if (!held[name].TryGetValue(signature, out var where))
                    {
                        held[name][signature] = where = new HashSet<string>(StringComparer.Ordinal);
                        texts[name].Add(((member is IMethodSymbol { MethodKind: MethodKind.Constructor } ? "" : member.Name) + " " + text, signature, text, mark, u * 10000 + order));
                    }
                    else
                    {
                        // The newest Unity's text (they're read oldest first), and marked obsolete if any Unity marks it,
                        // with the newest mark
                        int at = texts[name].FindIndex(e => e.Signature == signature);
                        var before = texts[name][at];
                        texts[name][at] = (before.Key, signature, text, mark ?? before.Obsolete, before.Order);
                    }
                    where.Add(versions[u]);
                    order++;
                }
            }
        }

        var body = new StringBuilder();
        foreach (var name in physicsTypes)
        {
            string kind = kinds[name];
            body.Append('\n');
            body.Append(kind == "enum" ? $"    public enum {name}\n" : kind == "struct" ? $"    public partial struct {name}\n"
                : kind == "static class" ? $"    public static partial class {name}\n" : kind == "plain class" ? $"    public partial class {name}\n"
                : bases.TryGetValue(name, out var under) ? $"    public partial class {name} : {under}\n"
                : kind == "behaviour" ? $"    public partial class {name} : Behaviour\n" : $"    public partial class {name} : Component\n");
            body.Append("    {\n");
            // By name (constructors first), so that the file is the same whichever Unity is given first
            foreach (var (_, signature, text, mark, _) in texts[name].OrderBy(e => kind == "enum" ? "" : e.Key, StringComparer.Ordinal).ThenBy(e => e.Order))
            {
                var where = held[name][signature];
                if (where.Count < versions.Count)
                    body.Append("        // ").Append(string.Join(", ", versions.Where(where.Contains))).Append(" only\n");
                if (mark != null)
                    body.Append("        [Obsolete(").Append(Microsoft.CodeAnalysis.CSharp.SymbolDisplay.FormatLiteral(mark, true)).Append(")]\n");
                body.Append("        ").Append(text).Append('\n');
            }
            body.Append("    }\n");
        }

        var standIn = new StringBuilder();
        standIn.Append($"// Written by `purr-cs {command}` from the {module} and UnityEngine.CoreModule.dll of\n");
        standIn.Append("// Unity ").Append(string.Join(", ", versions)).Append(", and not by hand (compiler/csharp/Cli/PhysicsStandIn.cs): ");
        standIn.Append(string.Join(", ", physicsTypes)).Append("\n");
        standIn.Append("// as those Unitys declare them, every public member any of them has but what one marks obsolete as an error, only\n");
        standIn.Append($"// its signature. The coverage test (`purr-cs --tests`, {coverage}) goes through every member of\n");
        standIn.Append("// ").Append(covered).Append(": each lowers to Purr or is refused with its reason. Written again from a newer Unity, that\n");
        standIn.Append("// test fails for what the Unity added.\n");
        if (leftOut.Count > 0)
        {
            standIn.Append("//\n// Left out, each for a type in it that the stand-ins have none of yet:\n");
            foreach (var member in leftOut)
                standIn.Append("//   ").Append(member).Append('\n');
        }
        standIn.Append("\nusing System;\nusing System.Collections;\n").Append(lists ? "using System.Collections.Generic;\n" : "").Append("\nnamespace UnityEngine\n{").Append(body).Append("}\n");
        var written = standIn.ToString();
        if (check)
        {
            if (!File.Exists(standInFile) || File.ReadAllText(standInFile).Replace("\r\n", "\n") != written)
            {
                Console.Error.WriteLine($"purr-cs: {standInFile} isn't what Unity {string.Join(", ", versions)} give: `purr-cs {command} {standInFile} <each Unity's {module}>` writes it again, and the coverage test then says what changed");
                return 1;
            }
            Console.WriteLine($"{standInFile}: what Unity {string.Join(", ", versions)} give");
            return 0;
        }
        File.WriteAllText(standInFile, written);
        Console.WriteLine($"{standInFile}: Unity {string.Join(", ", versions)}'s {(command.Contains("2d") ? "2D " : "")}physics, {leftOut.Count} member(s) left out");
        return 0;
    }
}
