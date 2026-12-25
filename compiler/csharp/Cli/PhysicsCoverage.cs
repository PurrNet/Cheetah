// purr-cs --physics-coverage <folder> [--purrc <purrc>] [--update]: Unity's physics, member by member.
// Every public member of the stand-in's PhysicsCovered types (UnityStubs/UnityEngine.Physics.cs, written from Unitys'
// own assemblies by PhysicsStandIn.cs) is used once in a game made for it, a method and a line each, by a simulated
// identity that first makes what it asks the member of (its entity's Rigidbody, a RaycastHit, a Ray, the Collider a
// ray met, its entity's joint of each kind, a joint's value; Physics' are static), and that game is lowered. A member lowers, or is refused; one refused with only
// "has no simulated version" fails: it needs its Purr in the lowering (Lowerer.Unity.Physics.cs, and
// Lowerer.Unity.Physics.Queries.cs for the queries' types), or the reason it has none and what to write instead. A
// member that takes a ForceMode is used once with each mode. What each
// came to is the folder's `members.expected`, a member a line, so a change to any is seen and a member a newer Unity
// adds fails until it is decided. With --purrc, the members that lower are compiled with the packages the folder's
// `purr.txt` names (Box3D): each mapping is Purr that purrc takes.
// A Rigidbody's, a joint's and a wheel's members are asked of the package's own of its name (PurrRigidbody, PurrHingeJoint: the
// match's, which have Unity's members; Unity's own are refused, Lowerer.Unity.Physics.Own.cs), and are written under
// that name. A member of Unity's that the package's has none of is `absent`, which says what the package lacks.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    // The types whose every member the coverage goes through, as the pieces of the physics bring them, with what a
    // probe's method says first to have a value of the type, and its name: its entity's Rigidbody, a hit, a ray, the
    // collider a ray met. Physics is static
    static readonly (string Type, string Setup, string Self)[] PhysicsCovered =
    {
        ("Rigidbody", "var rb = GetComponent<Rigidbody>();", "rb"),
        ("Physics", "", "Physics"),
        ("RaycastHit", "RaycastHit hit = default;", "hit"),
        ("Ray", "var ray = new Ray(v3, v3);", "ray"),
        ("Collider", "Physics.Raycast(v3, v3, out RaycastHit hit); var collider = hit.collider;", "collider"),
        ("Collision", "", "collision"),
        ("ContactPoint", "var contact = collision.GetContact(0);", "contact"),
        ("LayerMask", "LayerMask mask = default;", "mask"),
        // The joints, each the entity's own of the kind, and the values they take and give
        ("Joint", "var joint = GetComponent<Joint>();", "joint"),
        ("HingeJoint", "var hinge = GetComponent<HingeJoint>();", "hinge"),
        ("FixedJoint", "var weld = GetComponent<FixedJoint>();", "weld"),
        ("SpringJoint", "var springJoint = GetComponent<SpringJoint>();", "springJoint"),
        ("CharacterJoint", "var character = GetComponent<CharacterJoint>();", "character"),
        ("ConfigurableJoint", "var configurable = GetComponent<ConfigurableJoint>();", "configurable"),
        ("JointLimits", "var limits = new JointLimits();", "limits"),
        ("JointMotor", "var motor = new JointMotor();", "motor"),
        ("JointSpring", "var spring = new JointSpring();", "spring"),
        ("SoftJointLimit", "var soft = new SoftJointLimit();", "soft"),
        ("SoftJointLimitSpring", "var softSpring = new SoftJointLimitSpring();", "softSpring"),
        ("JointDrive", "var drive = new JointDrive();", "drive"),
        // Its entity's CharacterController (Lowerer.Unity.Controller.cs)
        ("CharacterController", "var controller = GetComponent<CharacterController>();", "controller"),
        // Its entity's wheel, and the values it takes and gives (Lowerer.Unity.Physics.Wheels.cs)
        ("WheelCollider", "var wheel = GetComponent<WheelCollider>();", "wheel"),
        ("WheelHit", "var wheel = GetComponent<PurrWheelCollider>(); wheel.GetGroundHit(out WheelHit met);", "met"),
        ("WheelFrictionCurve", "var curve = new WheelFrictionCurve();", "curve"),
    };

    // The types a probe has only where Unity hands one: its method is handed the Collision a marked OnCollisionEnter
    // is, and that handler calls each
    static bool PhysicsHanded(MathProbe probe) =>
        new[] { "Collision", "ContactPoint" }.Any(t => probe.Label.StartsWith(t + ".", StringComparison.Ordinal) || probe.Label.StartsWith("new " + t + "(", StringComparison.Ordinal));

    // The probe's fields: a value of each type the members take and give
    static readonly (string Type, string Field)[] PhysicsSlots =
    {
        ("float", "f"), ("int", "i"), ("bool", "b"), ("Vector3", "v3"), ("Quaternion", "q"),
    };

    // The arrays the NonAlloc queries fill: the probe class keeps one of each, four long
    static readonly (string Type, string Field)[] PhysicsBuffers = { ("Collider[]", "colliders"), ("RaycastHit[]", "hits") };

    static readonly string[] ForceModes = { "Force", "Acceleration", "Impulse", "VelocityChange" };

    // purr-cs --physics-members: the members the coverage goes through, a line each
    static int PhysicsMembers()
    {
        foreach (var probe in PhysicsProbes(new List<string>(), CSharpCompilation.Create("Members", new SyntaxTree[0], References())))
            Console.WriteLine(probe.Label);
        return 0;
    }

    static int PhysicsCoverage(string folder, string purrc, bool update)
    {
        var problems = new List<string>();
        var references = CSharpCompilation.Create("Coverage", new SyntaxTree[0], References());
        // The lowering's tables against Rigidbody's members and the queries' types', then each member lowered
        problems.AddRange(Lowerer.RigidbodyCoverage(references));
        problems.AddRange(Lowerer.ControllerCoverage(references));
        problems.AddRange(Lowerer.QueryCoverage(references));
        problems.AddRange(Lowerer.TouchCoverage(references));
        problems.AddRange(Lowerer.JointCoverage(references));
        problems.AddRange(Lowerer.WheelCoverage(references));
        var probes = PhysicsProbes(problems, references);
        if (purrc == null)
        {
            Console.Error.WriteLine("purr-cs: --physics-coverage needs --purrc, which writes the Box3D package's C# the probes use");
            return 1;
        }
        var purr = new List<string>();
        var list = Path.Combine(folder, "purr.txt");
        if (File.Exists(list))
            purr.AddRange(File.ReadAllLines(list).Select(l => l.Trim()).Where(l => l.Length > 0).Select(l => Path.Combine(folder, l)));
        var temp = Path.Combine(Path.GetTempPath(), "purr-cs-physics-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            string file = Path.Combine(temp, "UnityPhysicsProbes.cs");
            var asked = probes.Where(p => p.Code != null).ToList();
            var result = LowerPhysicsProbes(file, asked, purr, purrc, out var lines);
            if (result == null)
                return 1;
            foreach (var probe in asked)
                probe.Outcome = "mapped";
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
            {
                int line = diagnostic.Location.GetLineSpan().StartLinePosition.Line + 1;
                if (!lines.TryGetValue(line, out var probe))
                {
                    problems.Add($"{diagnostic.Id} outside every member's line: {diagnostic.Message}");
                    continue;
                }
                if (diagnostic.Message.Contains("has no simulated version"))
                    problems.Add($"{probe.Label} is neither mapped nor refused with a reason (Lowerer.Unity.Physics.cs)");
                if (probe.Outcome == "mapped")
                    probe.Outcome = "refused: " + diagnostic.Id + ": " + diagnostic.Message;
            }

            // ...then the ones that lower, alone: no diagnostic, and Purr that purrc takes with the package
            var mapped = probes.Where(p => p.Outcome == "mapped").ToList();
            result = LowerPhysicsProbes(file, mapped, purr, purrc, out lines);
            if (result == null)
                return 1;
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
                problems.Add($"with only the members that lower, {diagnostic.Id}: {diagnostic.Message}");
            if (purrc != null && !result.Failed)
            {
                var refused = new List<string>();
                if (!Compile(purrc, result, null, PurrArguments(purr), refused))
                {
                    foreach (var error in refused)
                    {
                        int open = error.IndexOf('('), close = error.IndexOf(')');
                        var of = open > 0 && close > open && int.TryParse(error.Substring(open + 1, close - open - 1), out var line) && lines.TryGetValue(line, out var probe) ? probe : null;
                        problems.Add(of == null ? "purrc: " + error : $"{of.Label} lowers to Purr that purrc refuses ({of.Code}):{error.Substring(close + 2)}");
                    }
                    if (refused.Count == 0)
                    {
                        Compile(purrc, result, null, PurrArguments(purr));
                        problems.Add("purrc didn't take the Purr the members lower to");
                    }
                }
            }
        }
        finally
        {
            Directory.Delete(temp, true);
        }

        var text = new StringBuilder();
        foreach (var probe in probes)
            text.Append(probe.Label).Append(": ").Append(probe.Outcome).Append('\n');
        // What the file says first: how many of each type's members map, and of how many
        var counts = new StringBuilder();
        foreach (var (unitys, _, _) in PhysicsCovered)
        {
            string type = TwinOf(references, unitys)?.Name ?? unitys;
            var of = probes.Where(p => p.Label.StartsWith(type + ".", StringComparison.Ordinal) || p.Label.StartsWith("new " + type + "(", StringComparison.Ordinal)).ToList();
            counts.Append(CoverageCounts(type, of));
        }
        string all = counts.ToString() + text;
        string expected = Path.Combine(folder, "members.expected");
        if (update)
            File.WriteAllText(expected, all);
        else if (!File.Exists(expected))
            problems.Add($"no {expected}: `purr-cs --physics-coverage {folder} --update` writes it");
        else if (!SameText(File.ReadAllText(expected), all, "what each member of Unity's physics came to", expected))
            problems.Add("a member came to something else than members.expected says: `purr-cs --physics-coverage <folder> --update` writes it again, once the change is meant");
        foreach (var problem in problems)
            Console.Error.WriteLine("  " + problem);
        return problems.Count == 0 ? 0 : 1;
    }

    // The game of the probes: an identity with a field of each slot's type, and a [Simulate] method a member, on a
    // line of its own, that first makes the value it asks the member of (PhysicsCovered); a Collision's and a
    // ContactPoint's are methods handed the Collision, which its marked OnCollisionEnter calls.
    static LoweringResult LowerPhysicsProbes(string file, List<MathProbe> probes, List<string> purr, string purrc, out Dictionary<int, MathProbe> lines)
    {
        lines = new Dictionary<int, MathProbe>();
        var text = new StringBuilder();
        text.Append("using System;\nusing PurrNet.Cheetah;\nusing UnityEngine;\n\n");
        text.Append("public struct Main : IScene { }\n\n");
        // The file's script class first (PCS0526)
        text.Append("public class Probe : SimulatedIdentity\n{\n");
        foreach (var (type, field) in PhysicsSlots)
            text.Append("    public ").Append(type).Append(' ').Append(field).Append(";\n");
        // ...and the arrays a NonAlloc query fills, which the class keeps (Lowerer.Unity.Physics.Buffers.cs)
        foreach (var (type, field) in PhysicsBuffers)
            text.Append("    static readonly ").Append(type).Append(' ').Append(field).Append(" = new ").Append(type, 0, type.Length - 2).Append("[4];\n");
        int line = 9 + PhysicsSlots.Length + PhysicsBuffers.Length;
        var handed = new List<int>();
        for (int i = 0; i < probes.Count; i++)
        {
            if (PhysicsHanded(probes[i]))
            {
                text.Append("    void P").Append(i).Append("(Collision collision) { ").Append(probes[i].Code).Append(" }\n");
                handed.Add(i);
            }
            else
                text.Append("    [Simulate] void P").Append(i).Append("() { ").Append(probes[i].Code).Append(" }\n");
            lines[line++] = probes[i];
        }
        if (handed.Count > 0)
            text.Append("    [On<Events.Touched>] void OnCollisionEnter(Collision collision) { ").Append(string.Concat(handed.Select(i => "P" + i + "(collision); "))).Append("}\n");
        text.Append("}\n");
        // An entity with the identity and a body, for its systems to run for (purrc says of one that never runs), the
        // Target a body is sent to a place with (MovePosition: the build gives one to an object whose class sends it), the
        // BodySettings its constraints are kept in, a CharacterController with the capsule and the filter the build
        // writes beside it, and a wheel
        text.Append("\npublic static class Probes\n{\n");
        text.Append("    [On<Events.EarlySpawned>, With<Main>] static void Setup() => PurrNet.Cheetah.Match.Spawn(new Probe(), new PurrNet.Cheetah.Game.Box3D.Body(), new PurrNet.Cheetah.Game.Box3D.Target(), new PurrNet.Cheetah.Game.Box3D.BodySettings(), "
            + "new PurrNet.Cheetah.Game.Box3D.CharacterController(), new PurrNet.Cheetah.Game.Box3D.Capsule(), new PurrNet.Cheetah.Game.Box3D.CollisionFilter(), new PurrNet.Cheetah.Game.Box3D.Wheel());\n");
        text.Append("}\n");
        File.WriteAllText(file, text.ToString());
        var written = text.ToString().Split('\n');
        foreach (var pair in lines)
        {
            if (!written[pair.Key - 1].Contains(pair.Value.Code))
                throw new InvalidOperationException("the probes' lines are counted wrong");
        }
        return Lower(new List<string> { file }, purr, purrc, "Game", null, out _, out _);
    }

    // The package's own component that the match has in the place of one of Unity's bodies, joints or wheels (PurrRigidbody
    // for Rigidbody, PurrHingeJoint for HingeJoint), which simulated code names and which has Unity's members; null for a
    // type the simulation's code names as Unity does
    static INamedTypeSymbol TwinOf(Compilation compilation, string unitys) =>
        unitys == "Physics" || unitys == "Physics2D" || unitys == "CharacterController" ? null
        : compilation.GetTypeByMetadataName("PurrNet.Cheetah.Purr" + unitys);

    // ...and whether it has a member of Unity's, its own or one of the package's classes above it: a property that
    // is read (or set, `set`), a method that takes what Unity's takes (a body or a joint there the package's own), a
    // constructor
    static bool TwinHas(INamedTypeSymbol twin, ISymbol member, bool set = false)
    {
        if (member is IMethodSymbol { MethodKind: MethodKind.Constructor } made)
            return !twin.IsAbstract && twin.InstanceConstructors.Any(c => c.DeclaredAccessibility == Accessibility.Public && c.Parameters.Length == made.Parameters.Length);
        for (var t = twin; t != null && t.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah"; t = t.BaseType)
        {
            foreach (var own in t.GetMembers(member.Name).Where(m => m.DeclaredAccessibility == Accessibility.Public))
            {
                switch (member)
                {
                    case IPropertySymbol _ when own is IPropertySymbol property:
                        if (set ? property.SetMethod?.DeclaredAccessibility == Accessibility.Public : property.GetMethod != null)
                            return true;
                        break;
                    case IFieldSymbol _ when own is IFieldSymbol:
                        return true;
                    case IMethodSymbol method when own is IMethodSymbol has:
                        if (has.Parameters.Length >= method.Parameters.Length && has.Parameters.Skip(method.Parameters.Length).All(p => p.IsOptional)
                            && has.Parameters.Zip(method.Parameters, (a, b) => a.RefKind == b.RefKind && (Name(a.Type) == Name(b.Type) || Name(a.Type) == "Purr" + Name(b.Type))).All(same => same))
                            return true;
                        break;
                }
            }
        }
        return false;
    }

    // A member of Unity's that the package's own has none of: no probe is written, and members.expected says so
    static MathProbe TwinLacks(INamedTypeSymbol twin, string unitys, string label) =>
        new MathProbe { Label = label, Outcome = $"absent: the package's {twin.Name} has none, which Unity's {unitys} has" };

    // How many of a type's members map, are refused, and are absent from the package's own, as members.expected says first
    static string CoverageCounts(string type, List<MathProbe> of)
    {
        int absent = of.Count(p => p.Code == null);
        return $"# {type}: {of.Count(p => p.Outcome == "mapped")} of {of.Count} mapped, {of.Count(p => p.Outcome != "mapped" && p.Code != null)} refused with their reasons"
            + (absent > 0 ? $", {absent} that the package's {type} has none of" : "") + "\n";
    }

    // A probe for every public member of the covered types: properties read and written, methods (once with each
    // ForceMode where they take one), constructors.
    static List<MathProbe> PhysicsProbes(List<string> problems, Compilation compilation)
    {
        var probes = new List<MathProbe>();
        foreach (var (typeName, setup, receiver) in PhysicsCovered)
        {
            var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
            if (type == null)
            {
                problems.Add($"UnityEngine.{typeName} isn't referenced");
                continue;
            }
            // A body or a joint is the package's own of Unity's name, which the match has (PurrRigidbody): Unity's
            // members, asked of it
            var twin = TwinOf(compilation, typeName);
            string written = twin?.Name ?? typeName;
            var of = new List<MathProbe>();
            foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
            {
                string self = member.IsStatic ? written : receiver;
                string first = member.IsStatic || setup.Length == 0 ? "" : setup.Replace("<" + typeName + ">", "<" + written + ">") + " ";
                switch (member)
                {
                    case IPropertySymbol property when !property.IsIndexer:
                        if (property.GetMethod != null)
                            of.Add(twin != null && !TwinHas(twin, property) ? TwinLacks(twin, typeName, $"{written}.{property.Name}")
                                : new MathProbe { Label = $"{written}.{property.Name}", Code = first + PhysicsKeep(property.Type, $"{self}.{property.Name}") });
                        if (property.SetMethod != null && twin != null && !TwinHas(twin, property, set: true))
                            of.Add(TwinLacks(twin, typeName, $"{written}.{property.Name} ="));
                        else if (property.SetMethod != null)
                        {
                            string value = PhysicsValue(property.Type);
                            if (value == null)
                                problems.Add($"{written}.{property.Name} is of a type the coverage has no value of (PhysicsCoverage.cs, PhysicsValue)");
                            else
                            {
                                // A struct the probe made is read back where it's set, as a line that sets one keeps it
                                string back = type.IsValueType ? " " + PhysicsKeep(property.Type, $"{self}.{property.Name}") : "";
                                of.Add(new MathProbe { Label = $"{written}.{property.Name} =", Code = $"{first}{self}.{property.Name} = {value};{back}" });
                            }
                        }
                        break;
                    // Physics' constants
                    case IFieldSymbol field:
                        of.Add(new MathProbe { Label = $"{written}.{field.Name}", Code = first + PhysicsKeep(field.Type, $"{self}.{field.Name}") });
                        break;
                    case IMethodSymbol method when method.MethodKind == MethodKind.Ordinary && !method.IsOverride || method.MethodKind == MethodKind.Constructor:
                    {
                        bool moded = method.Parameters.Any(p => p.Type.Name == "ForceMode");
                        foreach (var mode in moded ? ForceModes : new string[] { null })
                        {
                            var arguments = new List<string>();
                            string missing = null;
                            foreach (var parameter in method.Parameters)
                            {
                                // (a `params` of names, LayerMask.GetMask's, is handed one, as a call names each)
                                string argument = parameter.Type.Name == "ForceMode" ? "ForceMode." + mode
                                    : parameter.IsParams && parameter.Type is IArrayTypeSymbol named && named.ElementType.SpecialType == SpecialType.System_String ? "\"Water\""
                                    : parameter.RefKind == RefKind.Out ? $"out {Name(parameter.Type)} _"
                                    : PhysicsValue(parameter.Type);
                                missing ??= argument == null ? Name(parameter.Type) : null;
                                arguments.Add(parameter.RefKind == RefKind.In && argument != null ? "in " + argument : argument);
                            }
                            string types = string.Join(", ", method.Parameters.Select(p => p.Type.Name == "ForceMode" ? "ForceMode." + mode
                                : (p.RefKind == RefKind.Out ? "out " : p.RefKind == RefKind.In ? "in " : "") + Name(p.Type)));
                            string label = method.MethodKind == MethodKind.Constructor ? $"new {written}({types})" : $"{written}.{method.Name}({types})";
                            if (twin != null && !TwinHas(twin, method))
                            {
                                of.Add(TwinLacks(twin, typeName, label));
                                continue;
                            }
                            if (missing != null)
                            {
                                problems.Add($"{label} takes a {missing}, which the coverage has no value of (PhysicsCoverage.cs, PhysicsValue)");
                                break;
                            }
                            string call = method.MethodKind == MethodKind.Constructor ? $"new {written}({string.Join(", ", arguments)})" : $"{self}.{method.Name}({string.Join(", ", arguments)})";
                            string before = method.MethodKind == MethodKind.Constructor ? "" : first;
                            of.Add(new MathProbe { Label = label, Code = before + PhysicsKeep(method.MethodKind == MethodKind.Constructor ? type : method.ReturnType, call) });
                        }
                        break;
                    }
                }
            }
            probes.AddRange(of.OrderBy(p => p.Label, StringComparer.Ordinal));
        }
        foreach (var twice in probes.GroupBy(p => p.Label).Where(g => g.Count() > 1))
            problems.Add($"{twice.Key} is there twice");
        return probes;
    }

    // A value of a type: the probe's field of it, an enum's member that is no default, a LayerMask, a Ray, text (a layer's name), and
    // for a collider or an array of ContactPoints (what a refused member takes) none; the arrays a NonAlloc query fills
    // are the class's (PhysicsBuffers)
    static string PhysicsValue(ITypeSymbol type)
    {
        string name = Name(type);
        foreach (var (slot, field) in PhysicsSlots.Concat(PhysicsBuffers))
        {
            if (slot == name)
                return field;
        }
        if (type.TypeKind == TypeKind.Enum)
        {
            var members = type.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).ToList();
            var chosen = members.FirstOrDefault(f => Convert.ToInt64(f.ConstantValue) != 0) ?? members.FirstOrDefault();
            return chosen == null ? null : name + "." + chosen.Name;
        }
        switch (name)
        {
            case "LayerMask":
                return "new LayerMask()";
            case "Ray":
                return "new Ray(v3, v3)";
            case "string":
                return "\"Water\""; // A layer's name, Unity's own, where a member takes one (LayerMask.NameToLayer)
            case "Collider":
            case "ContactPoint[]":
            case "Rigidbody": // (a joint's connected body: the world)
                return "null";
            case "JointLimits":
            case "JointMotor":
            case "JointSpring":
            case "SoftJointLimit":
            case "SoftJointLimitSpring":
            case "JointDrive":
            case "WheelFrictionCurve":
                return $"new {name}()";
        }
        return null;
    }

    // What a member gives, kept where the Purr written uses it: in the probe's field of its type, an enum compared
    // with one of its members, anything else in a local
    static string PhysicsKeep(ITypeSymbol type, string value)
    {
        if (type.SpecialType == SpecialType.System_Void)
            return value + ";";
        string name = Name(type);
        foreach (var (slot, field) in PhysicsSlots)
        {
            if (slot == name)
                return $"{field} = {value};";
        }
        if (type.TypeKind == TypeKind.Enum)
            return $"b = {value} == {PhysicsValue(type)};";
        return $"var kept = {value};";
    }
}
