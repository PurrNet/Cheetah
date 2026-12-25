// [Worker] methods and the plain C# that waits for them (the fixture Weaver.Workers): the start the post-processor
// writes into a worker, and the task it keeps of a [View] that waits. Read back, and run against the stand-in host,
// which begins a call, is given its values and finishes it when the test says.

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
    static unsafe class Worked
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;

        public static void Run()
        {
            var said = new List<WeaveMessage>();
            var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-workers"), "Weaver.Workers");
            Program.Check(facts != null, "the fixture's facts of workers are read");
            if (facts == null) return;
            Directory.CreateDirectory(Path.Combine(Program.Here, "workers"));
            Program.Check(Program.Weave("Weaver.Workers", facts, "workers", said), "the fixture of workers is woven");
            Program.Same(said.Count, 0, "nothing is said of it" + Program.Told(said));
            Program.Part("workers, written", Woven);
            Program.Part("workers, run", Running);
        }

        static void Woven()
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "workers"));
            resolver.AddSearchDirectory(Program.Here);
            using var works = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "workers", "Weaver.Workers.dll"), new ReaderParameters { AssemblyResolver = resolver });
            var module = works.MainModule;
            var kiln = module.GetType("Works", "Kiln");
            var yard = module.GetType("Works", "Yard");
            string Called(MethodReference m) => m.DeclaringType.Name + "." + m.Name + (m is GenericInstanceMethod g ? "<" + g.GenericArguments[0].Name + ">" : "");
            List<string> Made(MethodDefinition m) => m.Body.Instructions.Where(i => i.OpCode.Code == Code.Call || i.OpCode.Code == Code.Callvirt || i.OpCode.Code == Code.Newobj).Select(i => Called((MethodReference)i.Operand)).ToList();
            MethodDefinition Method(TypeDefinition type, string name) => type.Methods.First(m => m.Name == name);

            // A worker keeps its name and its code, after a start that begins the game's
            var bake = Method(kiln, "Bake");
            var kept = kiln.Fields.FirstOrDefault(f => f.Name == "<Purr>Bake");
            Program.Check(kept != null && kept.IsStatic && kept.IsPrivate && kept.FieldType.Name == "IdentityWorker", "a [Worker]'s class keeps the game's worker of it, found once");
            Program.Same(string.Join(" ", Made(bake).Take(5)), "IdentityWorker..ctor IdentityWeave.Works IdentityWeave.Give<Order> IdentityWeave.Give<Int32> IdentityWeave.Started<Int32>",
                "its call begins the game's worker, gives it each value in its order, and starts it");
            Program.Check(Made(bake).Count == 5, "...without a synchronous copy of the body");
            var texts = bake.Body.Instructions.Where(i => i.OpCode.Code == Code.Ldstr).Select(i => (string)i.Operand).Take(4).ToList();
            Program.Same(string.Join(" ", texts), "Works.Kiln_Bake Kiln.Bake order heat", "the worker is found by the name the game's code has, and says its own and its parameters'");
            var label = Method(kiln, "Label");
            Program.Check(Made(label).Contains("IdentityWeave.Give<String>") && Made(label).Contains("IdentityWeave.Give<Nullable`1>") && Made(label).Contains("IdentityWeave.Started<String>"), "text and a value that may be none are given as they are");
            Program.Check(label.Body.Instructions.TakeWhile(i => i.OpCode.Code != Code.Newobj).Any(i => i.OpCode.Code == Code.Ldc_I4_2 || i.OpCode.Code == Code.Ldc_I4 && (int)i.Operand == 2), "...with the priority its [Worker(...)] says");

            // A [View] that waits: the object keeps its task, and the call asks it first
            var waits = kiln.Fields.FirstOrDefault(f => f.Name == "<Purr>Waits0");
            Program.Check(waits != null && !waits.IsStatic && waits.IsPrivate && waits.IsNotSerialized && waits.FieldType.Name == "PurrTask", "a [View] that waits has its task kept on the object, which Unity doesn't save");
            Program.Same(string.Join(" ", Made(Method(kiln, "<Purr>View0"))), "IdentityWeave.Waits Kiln.Fire IdentityWeave.Began", "it is run where it isn't waiting, and its task kept for the entity the object shows");
            Program.Same(string.Join(" ", Made(Method(kiln, "<Purr>Heard0"))), "Kiln.Ring", "an [On<T>, Local] that waits is run for each event");
            Program.Check(Method(kiln, "<Purr>Heard0").Body.Instructions.Any(i => i.OpCode.Code == Code.Pop), "...its task nobody's");

            // The static ones: the class keeps the one task, or each entity's
            var once = yard.Fields.FirstOrDefault(f => f.Name == "<Purr>StaticWaits0");
            var each = yard.Fields.FirstOrDefault(f => f.Name == "<Purr>StaticWaits1");
            Program.Check(once != null && once.IsStatic && once.FieldType.Name == "PurrTask", "a static [View] that waits has its task kept by its class");
            Program.Check(each != null && each.IsStatic && each.FieldType.Name == "IdentityWaits", "...and one for each entity, each entity's");
            Program.Same(string.Join(" ", Made(Method(yard, "<Purr>StaticView0"))), "IdentityWeave.Waits IdentityWeave.Single<Shift> Yard.Count", "the first isn't run, nor handed anything, while it waits");
            var weigh = Made(Method(yard, "<Purr>StaticView1"));
            Program.Same(string.Join(" ", weigh), "IdentityWeave.Waiting IdentityEntities.Next IdentityWeave.Waits IdentityWeave.TryRead<Load> Yard.Weigh IdentityWeave.Began IdentityWeave.Threw",
                "the second drops the tasks of the entities that left, skips those it waits for, and keeps each one's it starts");
        }

        // The entities a static [View] is handed, as the test lists them
        sealed class Listed : Sim.IdentityEntities
        {
            public readonly List<Sim.Entity> All = new List<Sim.Entity>();
            int at;

            internal override void Begin() => at = 0;

            public override bool Next(out Sim.SimulatedIdentity one, out Sim.Entity entity)
            {
                one = null;
                entity = at < All.Count ? All[at] : default;
                return at++ < All.Count;
            }
        }

        static void NativeCalls(Type terrain)
        {
            var fill = (Func<int[], int>)terrain.GetMethod("Fill").CreateDelegate(typeof(Func<int[], int>));
            var sample = (Func<float, float>)terrain.GetMethod("Sample").CreateDelegate(typeof(Func<float, float>));
            // The test can also run the same woven methods against the library purr unity built.
            var path = Environment.GetEnvironmentVariable("PURR_TEST_NATIVE_LIBRARY");
            var address = path == null ? IntPtr.Zero : System.Runtime.InteropServices.NativeLibrary.GetExport(
                System.Runtime.InteropServices.NativeLibrary.Load(path), "purr_native_call");
            Sim.NativeArgument.Invoke = (id, slots, count) =>
            {
                if (address != IntPtr.Zero) return ((delegate* unmanaged[Cdecl]<uint, IntPtr, int, int>)address)(id, slots, count);
                var a = (Sim.NativeArgument*)slots;
                if (count != 2 || a[0].count != -1 || a[0].stride != 4 || a[1].stride != 4) return -1;
                if (id == Name("Terrain_Fill") && a[1].shape == 3)
                {
                    GC.Collect();
                    for (int i = 0; i < a[1].count; i++) ((int*)a[1].address)[i] = i + 1;
                    *(int*)a[0].address = a[1].count;
                }
                else if (id == Name("Terrain_Sample") && a[1].shape == 5)
                    *(float*)a[0].address = *(float*)a[1].address * 2 + 1;
                else return 0;
                return 1;
            };
            static uint Name(string name)
            {
                uint h = 2166136261;
                foreach (char ch in name) h = unchecked((h ^ ch) * 16777619);
                return h;
            }
            try
            {
                var values = new int[31];
                Program.Check(fill(values) == 31 && values[30] == 31 && fill(Array.Empty<int>()) == 0, "native array writes and an empty buffer");
                Program.Check(sample(3) == 7, "native scalar call");
                Sim.NativeArgument.Invoke = (_, _, _) => -1;
                try { sample(2); Program.Check(false, "stale native frames must fail"); }
                catch (InvalidOperationException e) { Program.Check(e.Message.Contains("Terrain_Sample"), "native mismatch names the method"); }
            }
            finally { Sim.NativeArgument.Invoke = null; }
        }

        static void Running()
        {
            var context = new WovenContext(Path.Combine(Program.Here, "workers"));
            var works = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "workers", "Weaver.Workers.dll"));
            NativeCalls(works.GetType("Terrain", true));
            var kilnType = works.GetType("Works.Kiln", true);
            var yardType = works.GetType("Works.Yard", true);
            var orderType = works.GetType("Works.Order", true);
            var loadType = works.GetType("Works.Load", true);
            var shiftType = works.GetType("Works.Shift", true);
            var rangType = works.GetType("Works.Rang", true);
            var seen = works.GetType("Works.Seen", true);
            int Seen(string name) => (int)seen.GetField(name).GetValue(null);
            works.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any).Invoke(null, null);
            var fire = Sim.IdentityWeave.Views.First(v => v.Class == kilnType && v.Method == "Fire");
            var ring = Sim.IdentityWeave.Hearings.First(h => h.Class == kilnType && h.Method == "Ring");
            var count = Sim.IdentityWeave.StaticViews.First(v => v.Class == yardType && v.Method == "Count");
            var weigh = Sim.IdentityWeave.StaticViews.First(v => v.Class == yardType && v.Method == "Weigh");
            var bake = kilnType.GetMethod("Bake");
            object Order(int size, params int[] parts)
            {
                var order = Activator.CreateInstance(orderType);
                orderType.GetField("size").SetValue(order, size);
                orderType.GetField("parts").SetValue(order, parts.ToList());
                return order;
            }

            void Refused()
            {
                try { bake.Invoke(null, new[] { Order(3, 1, 2), 4 }); }
                catch (TargetInvocationException error) when (error.InnerException is InvalidOperationException failure &&
                    failure.Message.Contains("Kiln.Bake") && failure.Message.Contains("Rebuild")) { return; }
                Program.Check(false, "a missing or incompatible worker must ask for a rebuild");
            }
            Sim.IdentityHost.Current = null;
            Refused();
            var idle = (Sim.PurrTask)kilnType.GetMethod("Idle").Invoke(null, new object[] { false });
            var told = (Sim.PurrTask<int>)kilnType.GetMethod("Told").Invoke(null, new object[] { 3 });
            Program.Check(idle.state == null && told.state == null && told.value == 3, "an async method that returns before it waits for anything makes no task");
            using var host = new Host();
            Sim.IdentityHost.Current = host;
            host.Generation++;
            Refused();
            host.Workers.Add("Works.Kiln_Bake");
            host.RefuseWork = true;
            Refused();
            Program.Check(Seen("Ran") == 0 && host.Works.Count == 0, "a refused worker never runs on the caller");
            host.RefuseWork = false;

            var bytes = (byte*)Marshal.AllocHGlobal(8);
            try
            {
                host.Workers.Add("Works.Kiln_Label");
                var kiln = (Sim.SimulatedIdentity)Activator.CreateInstance(kilnType);
                var first = new Sim.Entity(4, 4);
                kiln.shown = first;
                kiln.beside = new[] { kiln };
                kilnType.GetField("heat").SetValue(kiln, 7);

                // A [View] that waits: the game's worker is begun, given its values and started; the view isn't
                // run again while it waits, and goes on in the frame the result is there
                fire.Call(kiln);
                Program.Check(Seen("Fired") == 1 && Seen("Ran") == 0, "a [View] that waits runs to its await, the worker's own code not run");
                Program.Same(host.Works.Count, 1, "...the game's worker started");
                var work = host.Works[0];
                Program.Check(work.Name == "Works.Kiln_Bake" && work.Priority == 0 && work.Given.Count == 2 && work.Given[0].GetType() == orderType && (int)work.Given[1] == 7,
                    "...by its name, at its priority, given each value the call passed");
                fire.Call(kiln);
                fire.Call(kiln);
                Program.Check(Seen("Fired") == 1 && host.Works.Count == 1, "the view isn't run again while it waits");
                work.Finish(40);
                Program.Same(Seen("Cooled"), 40, "it goes on with the result once that is there");
                fire.Call(kiln);
                Program.Check(Seen("Fired") == 2 && host.Works.Count == 2, "...and is run again after");

                // The object shows another entity while it waits (the runner's pool): that work is ended, the view
                // run for the new entity, and the old result changes nothing
                int Built() => (int)kilnType.GetField("built").GetValue(kiln);
                Program.Same(Built(), 40, "the previous result survives another view of the same entity");
                Sim.IdentityWeave.Classes[kilnType].ClearLocals(kiln);
                kiln.shown = new Sim.Entity(5, 5);
                Program.Same(Built(), 0, "the pooled object starts fresh before the new view");
                fire.Call(kiln);
                Program.Check(host.Works[1].Ended && Seen("Fired") == 3 && host.Works.Count == 3, "for another entity the waiting view's work is ended and the view run anew");
                host.Works[1].Finish(99);
                Program.Same(Seen("Cooled"), 40, "...and a result that comes for the old one is dropped");
                Program.Same(Built(), 0, "the old worker cannot mark the new entity built");
                host.Works[2].Finish(50);
                Program.Same(Built(), 50, "the new worker can");
                Program.Same(Seen("Cooled"), 50, "...the new one's kept");

                // An [On<T>, Local] that waits: one for each event, whatever waits
                var rang = Activator.CreateInstance(rangType);
                rangType.GetField("times").SetValue(rang, 3);
                Marshal.StructureToPtr(rang, (IntPtr)bytes, false);
                ring.Find(host, out _);
                ring.Read((IntPtr)bytes, 4); ring.Call(kiln);
                ring.Read((IntPtr)bytes, 4); ring.Call(kiln);
                Program.Same(host.Works.Count, 5, "an [On<T>, Local] that waits starts its work for each event it hears");
                var labelled = host.Works[3];
                Program.Check(labelled.Name == "Works.Kiln_Label" && labelled.Priority == 2 && (string)labelled.Given[0] == "r" && (int?)labelled.Given[1] == 3,
                    "...at the priority its [Worker(...)] says, given text and a value that may be none");
                host.Works[3].Finish("r3");
                host.Works[4].Finish("r3");
                Program.Check(Seen("Rung") == 2 && (string)seen.GetField("Label").GetValue(null) == "r3", "...each going on with its result");

                // A static [View] that waits: one at a time
                var shift = Activator.CreateInstance(shiftType);
                shiftType.GetField("number").SetValue(shift, 6);
                host.Singles[shiftType] = shift;
                count.Call();
                count.Call();
                Program.Check(Seen("Counted") == 1 && host.Works.Count == 6 && (int)host.Works[5].Given[1] == 6, "a static [View] that waits isn't run again while it waits");
                host.Works[5].Finish(2);
                count.Call();
                Program.Check(Seen("Counted") == 202 && host.Works.Count == 7, "...and is, once it is done");
                host.Works[6].Finish(0);

                // ...and one for each entity: each waits for its own, and one that left has its work ended
                var listed = new Listed();
                var a = new Sim.Entity(10, 10);
                var b = new Sim.Entity(11, 11);
                foreach (var (entity, weight) in new[] { (a, 1), (b, 2) })
                {
                    var load = Activator.CreateInstance(loadType);
                    loadType.GetField("weight").SetValue(load, weight);
                    host.Values[(entity, loadType)] = load;
                    listed.All.Add(entity);
                }
                void Each() { listed.Begin(); weigh.Each(listed); }
                Each();
                Each();
                Program.Check(Seen("Weighed") == 2 && host.Works.Count == 9, "a static [View] for each entity that waits is run once for each");
                host.Works[7].Finish(1);
                Each();
                Program.Check(Seen("Weighed") == 102 && host.Works.Count == 10 && (int)host.Works[9].Given[1] == 1, "...and again for the one that is done, the other still waiting");
                listed.All.Remove(b);
                Each();
                Each();
                Program.Check(host.Works[8].Ended && !host.Works[9].Ended, "an entity that left has its work ended, the others' kept");
                host.Works[8].Finish(5);
                Program.Same(Seen("Weighed"), 102, "...and its result changes nothing");
                // A frame shows the match first, then lets what is back go on, and runs the views last: the entity is
                // gone, and no view has run since that would drop its task
                host.Left.Add(a);
                host.Works[9].Finish(1);
                Program.Same(Seen("Weighed"), 102, "a result that comes in the frame its entity left in changes nothing");
                listed.All.Remove(a);
                Each();
                Program.Same(host.Works.Count, 10, "...and starts nothing again");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)bytes);
                Sim.IdentityHost.Current = null;
            }
        }
    }
}
