// Objects of the game's own classes, and arrays, queues, stacks and grids (the fixture Weaver.Objects): what the
// post-processor writes of the fields that hold them, read back, and the woven code run. Each is read whole by the
// runtime (PurrCodecs, tested in real editors), which is handed what the field has now and what the last frame stored
// there: only that object may be written over.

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
    static unsafe class Objects
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
        const string Whole = "mood item bag slots line pile grid byName"; // ...and pocket's, a struct of the game's

        public static void Run()
        {
            var said = new List<WeaveMessage>();
            var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-objects"), "Weaver.Objects");
            Program.Check(facts != null, "the fixture's facts of objects are read");
            if (facts == null) return;
            Program.Check(Program.Weave("Weaver.Objects", facts, "objects", said), "the fixture of objects is woven");
            // Which method the match keeps is the one thing here plain C# isn't shown
            Program.Same(said.Count, 1, "one thing is said of it" + Program.Told(said));
            Program.Check(said.Any(m => m.Code == "PCS0601" && m.Text.Contains("Guard.done is read here") && m.Text.Contains("Action values")), "...of the field that holds a method" + Program.Told(said));
            Program.Part("objects, written", Woven);
            Program.Part("objects, run", Running);
        }

        static void Woven()
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "objects"));
            resolver.AddSearchDirectory(Program.Here);
            using var objects = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "objects", "Weaver.Objects.dll"), new ReaderParameters { AssemblyResolver = resolver });
            var module = objects.MainModule;
            TypeDefinition Class(string name) => module.GetType("Objects", name) ?? throw new InvalidOperationException($"the woven assembly has no Objects.{name}");
            IEnumerable<string> Calls(MethodDefinition method, string name) => method.Body.Instructions.Where(i => i.OpCode.Code == Code.Call && i.Operand is GenericInstanceMethod called && called.Name == name)
                .Select(i => ((GenericInstanceMethod)i.Operand).GenericArguments[0].Name);
            var guard = Class("Guard");
            var fill = guard.Methods.First(m => m.Name == IdentityWeaver.FillName);

            Program.Set(fill.Body.Instructions.Where(i => i.OpCode.Code == Code.Stfld).Select(i => ((FieldReference)i.Operand).Name), Whole + " pocket", "each field that holds objects is stored");
            Program.Set(Calls(fill, "Kept"), "Mood Item Pocket List`1 Item[] Queue`1 Stack`1 Int32[0...,0...] Dictionary`2", "...read whole, as the field's own type");
            // Beside each, what the last frame stored: Unity neither saves nor shows it
            var kept = guard.Fields.Where(f => f.Name.StartsWith("<Purr>Kept_", StringComparison.Ordinal)).ToList();
            Program.Set(kept.Select(f => f.Name.Substring("<Purr>Kept_".Length)), Whole + " pocket", "each has another field with what the last frame stored");
            Program.Check(kept.All(f => f.IsPrivate && f.IsNotSerialized && !f.IsStatic), "...private and unsaved");

            // The runtime makes the objects by their names alone: a player's build that strips code leaves them
            bool Preserved(Mono.Cecil.ICustomAttributeProvider of) => of.CustomAttributes.Any(a => a.AttributeType.FullName == "UnityEngine.Scripting.PreserveAttribute");
            foreach (var name in new[] { "Mood", "Calm", "Angry", "Item" })
                Program.Check(Preserved(Class(name)) && Class(name).Methods.Where(m => m.IsConstructor && !m.IsStatic).All(Preserved), $"a build that strips code is told to leave {name}");
            foreach (var name in new[] { "Unheld", "Guard", "Bell", "Pocket" }) Program.Check(!Preserved(Class(name)), $"...and nothing of {name}, which is none of them");

            // A simulated class one class of the family names is one the frame follows
            var register = module.GetType("PurrNet.Cheetah.Woven", "Identities").Methods.First(m => m.Name == "Register");
            Program.Check(register.Body.Instructions.Any(i => i.Operand is MethodReference { Name: "Asks" } && i.Previous.Previous.Operand is TypeReference { Name: "Bell" }),
                "a class an object refers to is asked for");

            // The handler of a change is handed its two objects, made for it
            var heard = guard.Methods.First(m => m.Name.StartsWith("<Purr>Heard", StringComparison.Ordinal));
            Program.Same(string.Join(" ", Calls(heard, "Held")), "Mood Mood", "a handler's `was` and `now` are objects");
        }

        static void Running()
        {
            var objects = new WovenContext(Path.Combine(Program.Here, "objects")).LoadFromAssemblyPath(Path.Combine(Program.Here, "objects", "Weaver.Objects.dll"));
            var guardType = objects.GetType("Objects.Guard", true);
            var calmType = objects.GetType("Objects.Calm", true);
            var itemType = objects.GetType("Objects.Item", true);
            objects.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any).Invoke(null, null);
            var guard = Sim.IdentityWeave.Classes[guardType];
            var names = (Whole + " pocket").Split(' ');
            using var host = new Host();
            var laid = new Laid("Objects.Guard", "component", 256);
            for (var i = 0; i < names.Length; i++) laid.With(names[i], i * 16, 16, "struct");
            host.Types.Add(laid);
            host.Components[guardType] = "Objects.Guard";
            Sim.IdentityHost.Current = host;
            host.Generation++;
            // The runtime's place for each, and what it was handed at the last read of it
            var bound = new List<(Type Type, int Offset)>();
            host.Binds = (type, offset) =>
            {
                bound.Add((type, offset));
                return bound.Count - 1;
            };
            var asked = new HashSet<Type>(Sim.IdentityWeave.Asked);
            guard.Resolve(host, Sim.IdentityWeave.ReadElsewhere, asked, Sim.IdentityWeave.WrittenTypes);
            Program.Set(guard.Fields.Take(guard.Read), Whole + " pocket", "each is a value of the class's that plain C# reads");
            Program.Same(bound.Count, names.Length, "...and is found in the running game");
            Program.Check(names.All(name => bound.Any(b => b.Offset == laid.At(name) && b.Type == guardType.GetField(name).FieldType)), "...at its place, as its own type");

            var one = (Sim.SimulatedIdentity)Activator.CreateInstance(guardType);
            var spare = guardType.GetField("Spare").GetValue(null);
            var moodAt = bound.FindIndex(b => b.Offset == laid.At("mood"));
            var itemAt = bound.FindIndex(b => b.Offset == laid.At("item"));
            object mood = Activator.CreateInstance(calmType), item = Activator.CreateInstance(itemType, 3);
            var handed = new Dictionary<int, (object Had, object Kept)>();
            host.Reads = (slot, had, kept) =>
            {
                handed[slot] = (had, kept);
                return slot == moodAt ? mood : slot == itemAt ? item : had;
            };
            var row = Marshal.AllocHGlobal(256);
            try
            {
                guard.Room(1);
                guard.Shown[0] = one;
                guard.Rows[0] = row;
                guard.LocalRows[0] = IntPtr.Zero;
                guard.Count = 1;
                var first = Got(one, "mood");
                guard.Fill();
                Program.Check(ReferenceEquals(Got(one, "mood"), mood) && ReferenceEquals(Got(one, "item"), item), "a field has the object the runtime read");
                Program.Check(ReferenceEquals(handed[moodAt].Had, first) && handed[moodAt].Kept == null, "...which was told what the field had, and that no frame stored that");
                Program.Check(ReferenceEquals(handed[itemAt].Had, spare) && handed[itemAt].Kept == null, "...of an object others have too as well");
                guard.Fill();
                Program.Check(ReferenceEquals(handed[moodAt].Had, mood) && ReferenceEquals(handed[moodAt].Kept, mood), "the next frame is told its own object is there");
                guardType.GetField("item").SetValue(one, spare);
                guard.Fill();
                Program.Check(ReferenceEquals(handed[itemAt].Had, spare) && ReferenceEquals(handed[itemAt].Kept, item), "...and where the game's code set another, that it is another");
                host.Reads = null; // (which boxes a struct)
                Program.Same(Allocated(() => guard.Fill()), 0L, "a fill makes nothing of its own");
            }
            finally
            {
                Marshal.FreeHGlobal(row);
                Sim.IdentityHost.Current = null;
            }
        }

        static object Got(object of, string field) => of.GetType().GetField(field, Any).GetValue(of);

        static long Allocated(Action run)
        {
            run();
            var before = GC.GetAllocatedBytesForCurrentThread();
            for (var i = 0; i < 100; i++) run();
            return GC.GetAllocatedBytesForCurrentThread() - before;
        }
    }
}
