// Classes under classes and an interface of simulated classes (the fixture Weaver.Kin): what the post-processor writes
// of them, read back, and the woven code run. A Harvester is a Unit: its object is one script, its entity has both
// components, and each class's own fill stores the fields that class declares (the runtime lists the object among the
// Units too: IdentityClass.Above). A field or a GetComponent of IDamageable is the class on the object that implements
// it.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using Mono.Cecil;
using Mono.Cecil.Cil;
using PurrNet.Cheetah.CodeGen;
using Sim = PurrNet.Cheetah;

namespace WeaverTests
{
    static unsafe class Kin
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;

        public static void Run()
        {
            var said = new List<WeaveMessage>();
            var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-kin"), "Weaver.Kin");
            Program.Check(facts != null, "the fixture's facts of classes under classes are read");
            if (facts == null) return;
            Program.Set(facts.Interfaces, "Kin.IDamageable", "the interfaces the facts say the code reaches classes through");
            Program.Check(Program.Weave("Weaver.Kin", facts, "kin", said), "the fixture of classes under classes is woven");
            Program.Same(said.Count, 0, "nothing is said of it" + Program.Told(said));
            Program.Part("classes under classes, written", Woven);
            Program.Part("classes under classes, run", Running);
        }

        // ---- What was written ----

        static void Woven()
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "kin"));
            resolver.AddSearchDirectory(Program.Here);
            using var kin = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "kin", "Weaver.Kin.dll"), new ReaderParameters { AssemblyResolver = resolver });
            var module = kin.MainModule;
            TypeDefinition Class(string name) => module.GetType("Kin", name) ?? throw new InvalidOperationException($"the woven assembly has no Kin.{name}");
            MethodDefinition Method(TypeDefinition type, string name) => type.Methods.FirstOrDefault(m => m.Name == name || m.Name == IdentityMessages.Prefix + name);
            IEnumerable<string> Stored(MethodDefinition method) => method == null ? new string[0] : method.Body.Instructions.Where(i => i.OpCode.Code == Code.Stfld).Select(i => ((FieldReference)i.Operand).Name);
            IEnumerable<string> Marked(TypeDefinition type, string attribute) => type.CustomAttributes.Where(a => a.AttributeType.FullName == "UnityEngine." + attribute)
                .Select(a => a.ConstructorArguments.Count > 0 ? ((TypeReference)a.ConstructorArguments[0].Value).FullName : attribute);
            string Bits(MethodDefinition method) =>
                string.Join(" ", method.Body.Instructions.Where(i => i.OpCode.Code == Code.Call && ((MethodReference)i.Operand).Name == "Wrote")
                    .Select(i => i.Previous.OpCode.Code == Code.Ldc_I4 ? ((int)i.Previous.Operand).ToString() : "?"));

            var unit = Class("Unit");
            var harvester = Class("Harvester");
            var weapon = Class("Weapon");
            var aura = Class("Aura");
            var crate = Class("Crate");

            // The attributes: a class under another is stamped as any, with no [RequireComponent] of the class above it,
            // which its object's one script is; an abstract class, which no object holds, with none
            Program.Same(Marked(harvester, "DisallowMultipleComponent").Count(), 1, "a class under another is one to an object");
            Program.Set(Marked(harvester, "RequireComponent"), "", "...and doesn't require the class above it, which it is");
            Program.Set(Marked(aura, "RequireComponent"), "", "...nor an abstract one above it");
            Program.Check(!weapon.CustomAttributes.Any(a => a.AttributeType.Namespace == "UnityEngine"), "an abstract class is stamped with nothing");

            // Each class's fill stores the fields it declares, and nothing of the class above or under it
            Program.Set(Stored(Method(unit, IdentityWeaver.FillName)), "health leader foe foes", "Unit's own fill stores what plain code reads of it, a Harvester's read among them");
            Program.Set(Stored(Method(unit, IdentityWeaver.FillAnyName)), "health leader foe foes <Health>k__BackingField", "...and its fill of any stores each field it declares");
            Program.Set(Stored(Method(harvester, IdentityWeaver.FillName)), "carried", "Harvester's stores its own alone");
            Program.Set(Stored(Method(weapon, IdentityWeaver.FillName)), "level", "an abstract class has a fill, for the objects of the classes under it");
            Program.Check(Method(aura, IdentityWeaver.FillName) == null, "a class none of whose own fields is read has no fill of them");
            // A reference by a class is the class's; by an interface, whichever class implements it
            var refers = Method(unit, IdentityWeaver.FillAnyName).Body.Instructions.Where(i => i.OpCode.Code == Code.Call && i.Operand is GenericInstanceMethod)
                .Select(i => ((GenericInstanceMethod)i.Operand).Name + "<" + ((GenericInstanceMethod)i.Operand).GenericArguments[0].Name + ">").Distinct().ToList();
            Program.Set(refers, "Refer<Unit> ReferThrough<IDamageable>", "a reference by a class, and by an interface, alone and in a list");
            // A [Local] field of an interface's type is written as the entity of the class that implements it
            var put = Method(unit, IdentityWeaver.PutName);
            Program.Check(put != null && put.Body.Instructions.Any(i => i.OpCode.Code == Code.Castclass && ((TypeReference)i.Operand).Name == "SimulatedIdentity" && i.Next.OpCode.Code == Code.Call && ((MethodReference)i.Next.Operand).Name == "Name"),
                "a [Local] field of an interface is put as the object's entity");

            // A field typed by the interface, which Unity doesn't save, is given one it does: of SimulatedIdentity (a list
            // of them for a list), [SerializeField], read from the field's own name and its former ones, and marked for
            // the Inspector with the interface. A [Local] one, which the bake doesn't read, is given none.
            string Saved(string name)
            {
                var field = unit.Fields.FirstOrDefault(f => f.Name == "<" + name + ">k__BackingField");
                if (field == null) return "none";
                var marks = field.CustomAttributes.Select(a => a.AttributeType.Name + (a.ConstructorArguments.Count == 0 ? "" : "(" + string.Join(",", a.ConstructorArguments.Select(v => v.Value is TypeReference t ? t.Name : v.Value)) + ")"));
                return (field.IsPrivate ? "private " : "") + field.FieldType.Name + (field.FieldType is GenericInstanceType g ? "<" + g.GenericArguments[0].Name + ">" : "") + " " + string.Join(" ", marks);
            }
            Program.Same(Saved("foe"), "private SimulatedIdentity SerializeField FormerlySerializedAsAttribute(foe) IdentityThroughAttribute(IDamageable)", "a field of the interface is saved as the object it names");
            Program.Same(Saved("foes"), "private List`1<SimulatedIdentity> SerializeField FormerlySerializedAsAttribute(foes) FormerlySerializedAsAttribute(enemies) IdentityThroughAttribute(IDamageable)",
                "...and a list of it, read from its former names too");
            Program.Same(Saved("aimedAt"), "none", "...and a [Local] one is saved as nothing");
            Program.Check(!harvester.Fields.Any(f => f.Name.StartsWith("<", StringComparison.Ordinal)) && !crate.Fields.Any(f => f.Name.StartsWith("<foe", StringComparison.Ordinal)), "...on the class that declares it alone");

            // The [Local] fields are numbered one class after another, the topmost's first: Unit's marked and aimedAt
            // are 0 and 1, Harvester's aimed 2, whichever class's code writes them
            var scout = Class("Scout");
            Program.Same(Bits(Method(scout, "Update")), "0 2", "a write of a field above and of the class's own, from plain code");
            Program.Same(Bits(Method(harvester, "Update")), "2", "...and from the class's own code");

            // GetComponent of a class above is answered as any class's; of an interface, by the class that implements it
            var asked = Method(scout, "Ask").Body.Instructions.Where(i => i.OpCode.Code == Code.Call || i.OpCode.Code == Code.Callvirt).Select(i => (MethodReference)i.Operand)
                .Select(m => m.DeclaringType.Name + "." + m.Name + (m is GenericInstanceMethod g ? "<" + g.GenericArguments[0].Name + ">" : "")).ToList();
            Program.Set(asked.Where(c => c.StartsWith("IdentityWeave.", StringComparison.Ordinal)), "IdentityWeave.Get<Unit> IdentityWeave.GetThrough<IDamageable> IdentityWeave.TryGetThrough<IDamageable>",
                "plain code's GetComponent of a class above and of an interface is answered for the entity");
            Program.Check(!asked.Any(c => c.StartsWith("Component.", StringComparison.Ordinal)), "...with nothing of Unity's left: " + string.Join(" ", asked));

            // The registration: every class, the abstract one too; what is asked; the property read through the interface
            var register = module.GetType(IdentityWeaver.WovenSpace, IdentityWeaver.WovenType).Methods.First(m => m.Name == IdentityWeaver.WovenMethod);
            var calls = register.Body.Instructions.Where(i => i.OpCode.Code == Code.Call).Select(i => (MethodReference)i.Operand)
                .Select(m => m.Name + (m is GenericInstanceMethod g ? "<" + g.GenericArguments[0].Name + ">" : "")).ToList();
            Program.Set(calls.Where(c => c.StartsWith("Class<", StringComparison.Ordinal)), "Class<Unit> Class<Harvester> Class<Weapon> Class<Aura> Class<Crate>", "each class is said, the abstract one and the ones under others too");
            Program.Set(calls.Where(c => c.StartsWith("Locals<", StringComparison.Ordinal)), "Locals<Unit> Locals<Unit> Locals<Harvester> Locals<Harvester>", "...and each class registers both the local reset and the fields a write sends");
            // Each type said, with the call it is said to: the first after its GetTypeFromHandle
            string SaidTo(Instruction token)
            {
                for (var at = token.Next?.Next; at != null; at = at.Next)
                {
                    if (at.OpCode.Code == Code.Call) return ((MethodReference)at.Operand).Name;
                }
                return "?";
            }
            var tokens = register.Body.Instructions.Where(i => i.OpCode.Code == Code.Ldtoken).Select(i => SaidTo(i) + ":" + ((TypeReference)i.Operand).Name).ToList();
            Program.Set(tokens, "Asks:Unit Asks:IDamageable Reads:IDamageable Writes:Unit Writes:Harvester",
                "what plain code asks for, reads through the interface and writes is said");
            Program.Check(register.Body.Instructions.Any(i => i.OpCode.Code == Code.Ldstr && (string)i.Operand == "Health" && i.Next.OpCode.Code == Code.Call && ((MethodReference)i.Next.Operand).Name == "Reads"),
                "...the property by its name in each class's component");
        }

        // ---- Run ----

        static Type unitType, harvesterType, weaponType, auraType, crateType, damageable;

        static object Got(object from, string field) => from.GetType().GetField(field, Any)?.GetValue(from) ?? from.GetType().BaseType.GetField(field, Any).GetValue(from);

        static void Set(object into, string field, object value)
        {
            var found = into.GetType().GetField(field, Any) ?? into.GetType().BaseType.GetField(field, Any);
            found.SetValue(into, value);
        }

        static void Running()
        {
            var context = new WovenContext(Path.Combine(Program.Here, "kin"));
            var kin = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "kin", "Weaver.Kin.dll"));
            unitType = kin.GetType("Kin.Unit", true);
            harvesterType = kin.GetType("Kin.Harvester", true);
            weaponType = kin.GetType("Kin.Weapon", true);
            auraType = kin.GetType("Kin.Aura", true);
            crateType = kin.GetType("Kin.Crate", true);
            damageable = kin.GetType("Kin.IDamageable", true);
            kin.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any).Invoke(null, null);
            var classes = Sim.IdentityWeave.Classes;
            Program.Check(new[] { unitType, harvesterType, weaponType, auraType, crateType }.All(classes.ContainsKey), "each class is said as the assembly loads");
            var unit = classes[unitType];
            var harvester = classes[harvesterType];
            var weapon = classes[weaponType];
            var aura = classes[auraType];
            var crate = classes[crateType];

            using var host = new Host();
            host.Types.Add(new Laid("Kin.Unit", "component", 64, "Kin.Unit.local")
                .With("foes", 0, 8, "list", null, 16).With("Health", 8, 4, "int").With("health", 12, 4, "int").With("leader", 16, 16, "entity").With("foe", 32, 16, "entity"));
            host.Types.Add(new Laid("Kin.Unit.local", "local", 24).With("aimedAt", 0, 16, "entity").With("marked", 16, 4, "int"));
            host.Types.Add(new Laid("Kin.Harvester", "component", 8, "Kin.Harvester.local").With("carried", 4, 4, "int"));
            host.Types.Add(new Laid("Kin.Harvester.local", "local", 4).With("aimed", 0, 4, "int"));
            host.Types.Add(new Laid("Kin.Weapon", "component", 4).With("level", 0, 4, "int"));
            host.Types.Add(new Laid("Kin.Aura", "component", 4).With("radius", 0, 4, "float"));
            host.Types.Add(new Laid("Kin.Crate", "component", 4).With("hp", 0, 4, "int"));
            host.Components[unitType] = "Kin.Unit";
            host.Components[harvesterType] = "Kin.Harvester";
            host.Components[weaponType] = "Kin.Weapon";
            host.Components[auraType] = "Kin.Aura";
            host.Components[crateType] = "Kin.Crate";
            Sim.IdentityHost.Current = host;
            host.Generation++;

            // Found in the running game, then related: what the runtime does as a game starts (PurrIdentities.Find)
            // (not as the fixture's game, whose Kit reads a field typed SimulatedIdentity, asks: for every class)
            var asked = new HashSet<Type>(Sim.IdentityWeave.Asked.Where(t => t != typeof(Sim.SimulatedIdentity)));
            foreach (var c in new[] { unit, harvester, weapon, aura, crate }) c.Resolve(host, Sim.IdentityWeave.ReadElsewhere, asked, Sim.IdentityWeave.WrittenTypes);
            Sim.IdentityClass.Relate(Sim.IdentityWeave.All, classes);
            Program.Check(harvester.Above.Length == 1 && harvester.Above[0] == unit && aura.Above.Length == 1 && aura.Above[0] == weapon && unit.Above.Length == 0 && crate.Above.Length == 0,
                "each class knows the ones above it");
            Program.Check(unit.Asked && harvester.Asked && crate.Asked && !weapon.Asked && !aura.Asked, "a class asked for is asked as the classes under it, and an interface as each class that implements it");
            Program.Check(harvester.Below && aura.Below && !unit.Below && !crate.Below, "a class under one the frame goes through is gone through: whether its objects' entities have it is followed");
            Program.Check(aura.Watched && aura.Filling == 0, "...an Aura, none of whose own fields is read, among them");
            Program.Same(unit.Filling, 2, "a property read through the interface is stored in each class that implements it with a field");
            Program.Check(unit.At[Array.IndexOf(unit.Fields, "Health")] == 8, "...at its place");
            Program.Same(crate.Filling, 1, "...and of a class whose property is computed, the fields its getter reads, as any plain code's");
            Program.Check(unit.Written && harvester.Written, "the [Local] fields written of each class are found");

            var row = (byte*)Marshal.AllocHGlobal(64);
            var harvesterRow = (byte*)Marshal.AllocHGlobal(8);
            try
            {
                // One Harvester, among the Units and among the Harvesters, and the objects it refers to
                var one = (Sim.SimulatedIdentity)Activator.CreateInstance(harvesterType);
                var leader = (Sim.SimulatedIdentity)Activator.CreateInstance(unitType);
                var box = (Sim.SimulatedIdentity)Activator.CreateInstance(crateType);
                one.shown = new Sim.Entity(1, 1);
                leader.shown = new Sim.Entity(2, 2);
                box.shown = new Sim.Entity(3, 3);
                host.Shown[one.shown] = new[] { one };
                host.Shown[leader.shown] = new[] { leader };
                host.Shown[box.shown] = new[] { box };
                new Span<byte>(row, 64).Clear();
                *(int*)(row + 12) = 41;
                *(int*)(row + 8) = 7;
                *(ulong*)(row + 16) = 2;
                *(ulong*)(row + 24) = 2;
                *(ulong*)(row + 32) = 3;
                *(ulong*)(row + 40) = 3;
                *(int*)(harvesterRow + 4) = 5;
                unit.Room(1);
                unit.Shown[0] = one;
                unit.Rows[0] = (IntPtr)row;
                unit.LocalRows[0] = IntPtr.Zero;
                unit.Count = 1;
                unit.Fill();
                harvester.Room(1);
                harvester.Shown[0] = one;
                harvester.Rows[0] = (IntPtr)harvesterRow;
                harvester.LocalRows[0] = IntPtr.Zero;
                harvester.Count = 1;
                harvester.Fill();
                Program.Same((int)Got(one, "health"), 41, "a Harvester among the Units is stored the field the class above declares");
                Program.Same((int)unitType.GetProperty("Health").GetValue(one), 7, "...a property read through the interface");
                Program.Check(ReferenceEquals(Got(one, "leader"), leader), "...a reference by a class");
                Program.Check(ReferenceEquals(Got(one, "foe"), box), "...a reference by an interface, as the class on the object that implements it");
                Program.Same((int)Got(one, "carried"), 5, "...and among the Harvesters, its own");
                // The one it refers to by the interface, lost: none, as a class's is
                box.lost = true;
                unit.Fill();
                Program.Check(Got(one, "foe") == null, "a reference by an interface to an entity that lost the class is none");
                box.lost = false;
                unit.Fill();

                // GetComponent through the interface, of an object that shows an entity: the class that implements it
                one.beside = new[] { one };
                var getThrough = typeof(Sim.IdentityWeave).GetMethods().First(m => m.Name == "GetThrough" && m.GetParameters()[0].ParameterType == typeof(UnityEngine.Component)).MakeGenericMethod(damageable);
                Program.Check(ReferenceEquals(getThrough.Invoke(null, new object[] { one }), one), "GetComponent of an interface is the class that implements it");
                one.lost = true;
                Program.Check(getThrough.Invoke(null, new object[] { one }) == null, "...none where the entity lost it");
                one.lost = false;
                var getUnit = typeof(Sim.IdentityWeave).GetMethods().First(m => m.Name == "Get" && m.GetParameters()[0].ParameterType == typeof(UnityEngine.Component)).MakeGenericMethod(unitType);
                Program.Check(ReferenceEquals(getUnit.Invoke(null, new object[] { one }), one), "GetComponent of the class above is the object of the class under it");

                // HasComponent of the interface: whether the entity has a class that implements it
                var has = typeof(Sim.SimulatedIdentity).GetMethod("HasComponent").MakeGenericMethod(damageable);
                one.view = new HashSet<int> { host.Index("Kin.Unit"), host.Index("Kin.Harvester") };
                Program.Check((bool)has.Invoke(one, null), "an entity with a class that implements the interface has it");
                one.view = new HashSet<int> { host.Index("Kin.Weapon") };
                Program.Check(!(bool)has.Invoke(one, null), "...and one without hasn't");
                one.view = new HashSet<int> { host.Index("Kin.Crate") };
                Program.Check((bool)has.Invoke(one, null), "...whichever class it is");

                // The writes: each class's put takes the bits that are its own fields'
                Set(one, "marked", 3);
                Set(one, "aimedAt", box);
                Set(one, "aimed", 4);
                var local = stackalloc byte[24];
                new Span<byte>(local, 24).Fill(0xEE);
                unit.Put(one, (IntPtr)local, 1ul << 0 | 1ul << 1 | 1ul << 2);
                Program.Check(*(int*)(local + 16) == 3 && *(ulong*)local == 3 && *(ulong*)(local + 8) == 3, "a Unit's [Local] fields written, a reference by an interface as the entity it shows");
                var mine = stackalloc byte[4];
                *(uint*)mine = 0xEEEEEEEE;
                harvester.Put(one, (IntPtr)mine, 1ul << 0 | 1ul << 1);
                Program.Same(*(uint*)mine, 0xEEEEEEEEu, "a class's put writes nothing for the bits of the class above");
                harvester.Put(one, (IntPtr)mine, 1ul << 2);
                Program.Same(*(int*)mine, 4, "...and its own for its own");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)row);
                Marshal.FreeHGlobal((IntPtr)harvesterRow);
                foreach (var c in new[] { unit, harvester }) c.Count = 0;
                Sim.IdentityHost.Current = null;
            }
        }
    }
}
