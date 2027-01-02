// Plain-C# event subscriptions (PurrEvents.Subscribe<T> and SimulatedIdentity.Subscribe<T>):
// verifies IL weaving in a plain-only assembly (no SimulatedIdentity subclasses), global and entity-targeted
// predicted vs verified dispatch, pooling/despawn cleanup, re-entrancy safety, exception isolation, and
// zero-allocation dispatch.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Mono.Cecil;
using Mono.Cecil.Cil;
using PurrNet.Cheetah.CodeGen;
using Sim = PurrNet.Cheetah;

namespace WeaverTests
{
    static unsafe class Subscriptions
    {
        struct DamageEvent : Sim.IEvent
        {
            public int Amount;
            public DamageEvent(int amount) { Amount = amount; }
        }

        sealed class DummyIdentity : Sim.SimulatedIdentity { }

        public static void Run()
        {
            Program.Part("plain-only assembly weaving for Subscribe<T>", PlainOnlyAssemblyWeaving);
            Program.Part("PurrEvents global subscribe, dispatch, and unsubscribe", GlobalSubscriptions);
            Program.Part("SimulatedIdentity entity subscribe, dispatch, and pooling cleanup", EntitySubscriptions);
            Program.Part("re-entrancy and exception isolation", ReentrancyAndExceptions);
            Program.Part("zero-allocation dispatch", ZeroAllocation);
        }

        static void PlainOnlyAssemblyWeaving()
        {
            // Build an in-memory assembly with NO SimulatedIdentity classes, only a plain class calling
            // PurrEvents.Subscribe<Events.PlayerJoined>(Action), and verify IdentityWeaver emits
            // PurrNet.Cheetah.Woven.Identities.Register() with IdentityWeave.Subscribed<Events.PlayerJoined>().
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Program.Here);
            var asm = AssemblyDefinition.CreateAssembly(
                new AssemblyNameDefinition("PlainSubscriber", new Version(1, 0, 0, 0)),
                "PlainSubscriber.dll", ModuleKind.Dll);
            var module = asm.MainModule;
            using var api = AssemblyDefinition.ReadAssembly(System.IO.Path.Combine(Program.Here, "PurrNet.Cheetah.Api.dll"),
                new ReaderParameters { AssemblyResolver = resolver });

            var purrEventsDef = api.MainModule.GetType("PurrNet.Cheetah", "PurrEvents");
            var eventsDef = api.MainModule.GetType("PurrNet.Cheetah", "Events");
            var joinedDef = eventsDef.NestedTypes.First(t => t.Name == "PlayerJoined");
            var subscribeDef = purrEventsDef.Methods.First(m => m.Name == "Subscribe" && m.Parameters.Count == 2 && m.Parameters[0].ParameterType.Name == "Action");

            var hud = new TypeDefinition("Plain", "Hud", TypeAttributes.Public | TypeAttributes.Class, module.TypeSystem.Object);
            module.Types.Add(hud);
            var hook = new MethodDefinition("Hook", MethodAttributes.Public | MethodAttributes.Static, module.TypeSystem.Void);
            hud.Methods.Add(hook);
            var callRef = new GenericInstanceMethod(module.ImportReference(subscribeDef));
            callRef.GenericArguments.Add(module.ImportReference(joinedDef));
            var il = hook.Body.GetILProcessor();
            il.Append(il.Create(OpCodes.Ldnull));
            il.Append(il.Create(OpCodes.Ldc_I4_0));
            il.Append(il.Create(OpCodes.Call, callRef));
            il.Append(il.Create(OpCodes.Ret));

            var said = new List<WeaveMessage>();
            var changed = IdentityWeaver.Weave(module, null, said);
            Program.Check(changed, "a plain-only assembly calling PurrEvents.Subscribe<T> is woven");
            Program.Same(said.Count, 0, "...with no diagnostics" + Program.Told(said));
            var wovenType = module.GetType(IdentityWeaver.WovenSpace, IdentityWeaver.WovenType);
            Program.Check(wovenType != null, "...and gets a woven Identities registration type");
            if (wovenType != null)
            {
                var register = wovenType.Methods.FirstOrDefault(m => m.Name == IdentityWeaver.WovenMethod);
                Program.Check(register != null, "...with Register()");
                var calls = register.Body.Instructions
                    .Where(i => i.OpCode.Code == Code.Call && i.Operand is GenericInstanceMethod g && g.DeclaringType.Name == "IdentityWeave" && g.Name == "Subscribed")
                    .Select(i => ((GenericInstanceMethod)i.Operand).GenericArguments[0].Name)
                    .ToList();
                Program.Set(calls, "PlayerJoined", "...calling IdentityWeave.Subscribed<PlayerJoined>()");
            }
        }

        static void GlobalSubscriptions()
        {
            Sim.IdentityEvents.ResetAll();
            using var host = new Host();
            host.Events[typeof(DamageEvent)] = (7, 4u);
            var bytes = (byte*)Marshal.AllocHGlobal(8);
            try
            {
                // Pre-registration creates the channel for IL2CPP/AOT without marking it active
                var v0 = Sim.IdentityEvents.Version;
                Sim.IdentityWeave.Subscribed<DamageEvent>();
                Program.Same(Sim.IdentityEvents.ActiveCount, 0, "IdentityWeave.Subscribed<T>() leaves ActiveCount at 0 until subscribed");
                var ch = Sim.IdentityEvents.Channels.First(c => c.EventType == typeof(DamageEvent));
                Program.Check(!ch.HasAny, "...and the channel has no active subscribers yet");
                Program.Same(ch.Find(host, out var size), 7, "...and finds the event type in the host");
                Program.Same(size, 4u, "...with its byte size");

                int predSum = 0, predZero = 0, verSum = 0, verZero = 0;
                Action<DamageEvent> onPred = e => predSum += e.Amount;
                Action onPredZero = () => predZero++;
                Action<DamageEvent> onVer = e => verSum += e.Amount;
                Action onVerZero = () => verZero++;

                Sim.PurrEvents.Subscribe(onPred);
                var vAfterFirst = Sim.IdentityEvents.Version;
                Sim.PurrEvents.Subscribe<DamageEvent>(onPredZero);
                Program.Check(!Sim.IdentityEvents.Verified, "nothing waits for the server to confirm an event yet");
                Sim.PurrEvents.Subscribe(onVer, verified: true);
                Program.Check(Sim.IdentityEvents.Verified, "...and a verified subscriber does, which PurrRunner tells the match");
                Sim.PurrEvents.Subscribe<DamageEvent>(onVerZero, verified: true);
                Program.Check(vAfterFirst > v0, "first subscribe advances IdentityEvents.Version");
                Program.Same(Sim.IdentityEvents.Version, vAfterFirst, "additional subscribers on an already-active channel do not churn Version");
                Program.Same(Sim.IdentityEvents.ActiveCount, 1, "ActiveCount counts active event channels");
                Program.Check(ch.HasGlobal(false) && ch.HasGlobal(true) && !ch.HasEntity(false), "channel flags distinguish global vs entity and predicted vs verified");

                *(int*)bytes = 15;
                ch.Read((IntPtr)bytes, 4);
                ch.DispatchGlobal(false);
                ch.Forget();
                Program.Same(predSum, 15, "predicted Action<T> receives event value");
                Program.Same(predZero, 1, "predicted parameterless Action runs");
                Program.Same(verSum, 0, "verified Action<T> does not run on predicted dispatch");
                Program.Same(verZero, 0, "verified Action does not run on predicted dispatch");

                *(int*)bytes = 42;
                ch.Read((IntPtr)bytes, 4);
                ch.DispatchGlobal(true);
                ch.Forget();
                Program.Same(verSum, 42, "verified Action<T> receives confirmed event value");
                Program.Same(verZero, 1, "verified parameterless Action runs");
                Program.Same(predSum, 15, "predicted handler does not run on verified dispatch");

                var vBefore = Sim.IdentityEvents.Version;
                Sim.PurrEvents.Unsubscribe(onPred);
                Sim.PurrEvents.Unsubscribe<DamageEvent>(onPredZero);
                Sim.PurrEvents.Unsubscribe(onVer, verified: true);
                Sim.PurrEvents.Unsubscribe<DamageEvent>(onVerZero, verified: true);
                Program.Same(Sim.IdentityEvents.ActiveCount, 0, "unsubscribing all returns ActiveCount to 0");
                Program.Check(!ch.HasAny && !ch.HasGlobal(false) && !ch.HasGlobal(true), "...and clears all channel flags so PurrRunner stops requesting the event");
                Program.Check(Sim.IdentityEvents.Version > vBefore, "...and advances Version so SendReads refreshes");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)bytes);
                Sim.IdentityEvents.ResetAll();
            }
        }

        static void EntitySubscriptions()
        {
            Sim.IdentityEvents.ResetAll();
            using var host = new Host();
            host.Events[typeof(DamageEvent)] = (7, 4u);
            host.Events[typeof(Sim.Events.Destroyed)] = (11, 0u);
            var bytes = (byte*)Marshal.AllocHGlobal(8);
            try
            {
                var a = new DummyIdentity();
                var b = new DummyIdentity();
                int aPred = 0, aVer = 0, aZero = 0, bPred = 0, aDestroyed = 0, globalHits = 0;

                Sim.PurrEvents.Subscribe<DamageEvent>(e => globalHits += e.Amount);
                a.Subscribe<DamageEvent>(e => aPred += e.Amount);
                a.Subscribe<DamageEvent>(() => aZero++);
                a.Subscribe<DamageEvent>(e => aVer += e.Amount, verified: true);
                b.Subscribe<DamageEvent>(e => bPred += e.Amount);
                a.Subscribe<Sim.Events.Destroyed>(() => aDestroyed++);

                var dmg = Sim.IdentityEvents.Channels.First(c => c.EventType == typeof(DamageEvent));
                dmg.Find(host, out _);
                var destroyed = Sim.IdentityEvents.Channels.First(c => c.EventType == typeof(Sim.Events.Destroyed));
                destroyed.Find(host, out _);
                Program.Check(dmg.HasEntity(false) && dmg.HasEntity(true), "entity subscriptions track predicted and verified separately");

                *(int*)bytes = 9;
                dmg.Read((IntPtr)bytes, 4);
                dmg.DispatchEntity(new Sim.SimulatedIdentity[] { a }, false);
                dmg.Forget();
                Program.Same(aPred, 9, "entity Action<T> runs for the matching identity");
                Program.Same(aZero, 1, "entity parameterless Action runs for the matching identity");
                Program.Same(aVer, 0, "verified entity handler does not run on predicted dispatch");
                Program.Same(bPred, 0, "other entity's handler is not called");

                // Lost identities are skipped
                a.lost = true;
                dmg.Read((IntPtr)bytes, 4);
                dmg.DispatchEntity(new Sim.SimulatedIdentity[] { a }, false);
                dmg.Forget();
                Program.Same(aPred, 9, "a lost identity's handler is skipped");
                a.lost = false;

                // Verified dispatch
                *(int*)bytes = 25;
                dmg.Read((IntPtr)bytes, 4);
                dmg.DispatchEntity(new Sim.SimulatedIdentity[] { a, b }, true);
                dmg.Forget();
                Program.Same(aVer, 25, "verified entity handler runs when confirmed");
                Program.Same(bPred, 0, "sibling predicted handler does not run on verified dispatch");

                // Leaving entity hears Destroyed before Clear(a) unbinds/pools it
                destroyed.Read((IntPtr)bytes, 0);
                destroyed.DispatchEntity(new Sim.SimulatedIdentity[] { a }, false);
                destroyed.Forget();
                Program.Same(aDestroyed, 1, "leaving entity hears Events.Destroyed before pooling cleanup");

                var versionBeforeClear = Sim.IdentityEvents.Version;
                Sim.IdentityEvents.Clear(a);
                Program.Check(a.subscribedChannels == null || a.subscribedChannels.Count == 0, "Clear(identity) empties its channel list");
                Program.Check(Sim.IdentityEvents.Version > versionBeforeClear, "...and advances Version");
                Program.Check(!destroyed.HasAny, "...and drops empty channels' active flags");
                Program.Check(dmg.HasEntity(false) && !dmg.HasEntity(true), "...while keeping other entities' subscriptions");
                Program.Check(dmg.HasGlobal(false), "...and keeping global PurrEvents subscriptions intact");

                // ClearAllEntities (match restart in same Play session) keeps global PurrEvents subscriptions
                Sim.IdentityEvents.ClearAllEntities();
                Program.Check(!dmg.HasEntity(false), "ClearAllEntities drops remaining entity subscriptions");
                Program.Check(dmg.HasGlobal(false), "...while preserving global PurrEvents subscriptions");
                Program.Same(Sim.IdentityEvents.ActiveCount, 1, "...leaving only the global subscription active");

                // Verify global still fires
                *(int*)bytes = 3;
                dmg.Read((IntPtr)bytes, 4);
                dmg.DispatchGlobal(false);
                dmg.Forget();
                Program.Same(globalHits, 3, "global subscription still fires after ClearAllEntities");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)bytes);
                Sim.IdentityEvents.ResetAll();
            }
        }

        static void ReentrancyAndExceptions()
        {
            Sim.IdentityEvents.ResetAll();
            using var host = new Host();
            host.Events[typeof(DamageEvent)] = (7, 4u);
            var bytes = (byte*)Marshal.AllocHGlobal(8);
            var caught = new List<Exception>();
            Sim.IdentityEvents.OnException = (ex, ctx) => caught.Add(ex);
            try
            {
                int first = 0, second = 0, added = 0;
                Action<DamageEvent> h1 = null;
                Action<DamageEvent> h2 = e => second += e.Amount;
                Action<DamageEvent> h3 = e => added += e.Amount;
                h1 = e =>
                {
                    first += e.Amount;
                    Sim.PurrEvents.Unsubscribe(h1);
                    Sim.PurrEvents.Subscribe(h3);
                    throw new InvalidOperationException("boom");
                };
                Sim.PurrEvents.Subscribe(h1);
                Sim.PurrEvents.Subscribe(h2);

                var ch = Sim.IdentityEvents.Channels.First(c => c.EventType == typeof(DamageEvent));
                ch.Find(host, out _);
                *(int*)bytes = 5;
                ch.Read((IntPtr)bytes, 4);
                ch.DispatchGlobal(false);
                ch.Forget();

                Program.Same(first, 5, "first handler runs");
                Program.Same(second, 5, "second handler still runs after first unsubscribes itself and throws");
                Program.Same(added, 0, "handler subscribed during callback does not run in the same dispatch snapshot");
                Program.Same(caught.Count, 1, "exception is forwarded to IdentityEvents.OnException");

                // Second dispatch: h1 is gone, h2 and h3 run
                ch.Read((IntPtr)bytes, 4);
                ch.DispatchGlobal(false);
                ch.Forget();
                Program.Same(first, 5, "unsubscribed handler does not run again");
                Program.Same(second, 10, "kept handler runs again");
                Program.Same(added, 5, "newly subscribed handler runs on next dispatch");

                // Entity unsubscribe-during-callback
                var id = new DummyIdentity();
                int e1Count = 0, e2Count = 0;
                Action e1 = null;
                Action e2 = () => e2Count++;
                e1 = () =>
                {
                    e1Count++;
                    id.Unsubscribe<DamageEvent>(e1);
                    throw new InvalidOperationException("entity-boom");
                };
                id.Subscribe<DamageEvent>(e1);
                id.Subscribe<DamageEvent>(e2);
                var beside = new Sim.SimulatedIdentity[] { id };
                ch.Read((IntPtr)bytes, 4);
                ch.DispatchEntity(beside, false);
                ch.Forget();
                Program.Same(e1Count, 1, "entity handler runs before unsubscribing itself");
                Program.Same(e2Count, 1, "second entity handler still runs after first unsubscribes and throws");
                Program.Same(caught.Count, 2, "entity exception is forwarded to IdentityEvents.OnException");
            }
            finally
            {
                Sim.IdentityEvents.OnException = null;
                Marshal.FreeHGlobal((IntPtr)bytes);
                Sim.IdentityEvents.ResetAll();
            }
        }

        static void ZeroAllocation()
        {
            Sim.IdentityEvents.ResetAll();
            using var host = new Host();
            host.Events[typeof(DamageEvent)] = (7, 4u);
            var bytes = (byte*)Marshal.AllocHGlobal(8);
            try
            {
                var id = new DummyIdentity();
                var beside = new Sim.SimulatedIdentity[] { id };
                int total = 0;
                Sim.PurrEvents.Subscribe<DamageEvent>(e => total += e.Amount);
                Sim.PurrEvents.Subscribe<DamageEvent>(() => total++);
                id.Subscribe<DamageEvent>(e => total += e.Amount);
                id.Subscribe<DamageEvent>(() => total++);

                var ch = Sim.IdentityEvents.Channels.First(c => c.EventType == typeof(DamageEvent));
                ch.Find(host, out _);
                *(int*)bytes = 2;

                // Warmup JIT & caches
                for (var i = 0; i < 4; i++)
                {
                    ch.Read((IntPtr)bytes, 4);
                    ch.DispatchEntity(beside, false);
                    ch.DispatchGlobal(false);
                    ch.Forget();
                }

                // Measure 1,000 dispatches: must allocate 0 bytes
                var before = GC.GetAllocatedBytesForCurrentThread();
                for (var i = 0; i < 1000; i++)
                {
                    ch.Read((IntPtr)bytes, 4);
                    ch.DispatchEntity(beside, false);
                    ch.DispatchGlobal(false);
                    ch.Forget();
                }
                var allocated = GC.GetAllocatedBytesForCurrentThread() - before;
                Program.Same(allocated, 0L, "1000 global + entity event dispatches allocate 0 bytes");
                Program.Same(total, 1004 * 6, "all dispatches ran the expected number of times");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)bytes);
                Sim.IdentityEvents.ResetAll();
            }
        }
    }
}
