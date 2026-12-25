// Unity's messages under their own names (the package's IdentityMessages.cs): a method the simulation runs is left no
// name Unity sends a message to, and everything else keeps its own. The fixture is an assembly of its own,
// Weaver.Messages, woven with no facts: what is renamed is read from the assembly alone.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Mono.Cecil;
using PurrNet.Cheetah.CodeGen;

namespace WeaverTests
{
    static class Hidden
    {
        // What Unity looks for on a MonoBehaviour: its messages, by name, whatever their access
        static readonly string[] Messages = { "Awake", "OnEnable", "Start", "Update", "FixedUpdate", "LateUpdate", "OnDisable", "OnDestroy" };

        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;

        public static void Run()
        {
            var said = new List<WeaveMessage>();
            Program.Check(Program.Weave("Weaver.Messages", null, "woven", said), "the messages' fixture is woven");

            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Path.Combine(Program.Here, "woven"));
            resolver.AddSearchDirectory(Program.Here);
            using var before = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.Messages.dll"), new ReaderParameters { AssemblyResolver = resolver });
            using var after = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "woven", "Weaver.Messages.dll"), new ReaderParameters { AssemblyResolver = resolver });

            var was = before.MainModule.GetType("Messaged.Walker");
            var walker = after.MainModule.GetType("Messaged.Walker");
            // As compiled, the class has every message Unity would send, marked or not
            Program.Set(was.Methods.Select(m => m.Name).Where(Messages.Contains), "Awake OnEnable Start Update FixedUpdate OnDisable OnDestroy LateUpdate", "the messages the class is compiled with");
            // Woven, Unity finds the unmarked one alone
            Program.Set(walker.Methods.Select(m => m.Name).Where(Messages.Contains), "LateUpdate", "the messages Unity finds on the woven class");
            Program.Set(walker.Methods.Where(m => m.Name.StartsWith(IdentityMessages.Prefix, StringComparison.Ordinal) && m.Name != IdentityWeaver.FillName && m.Name != IdentityWeaver.FillAnyName && m.Name != IdentityWeaver.PutName).Select(m => m.Name),
                "<Purr>Awake <Purr>OnEnable <Purr>Start <Purr>Update <Purr>FixedUpdate <Purr>OnDisable <Purr>OnDestroy <Purr>Tick <Purr>Show <Purr>Grow <Purr>ClearLocals", "the renamed simulation methods and local reset");
            Program.Check(walker.Methods.Any(m => m.Name == "Poke") && walker.Methods.Any(m => m.Name == "Count"), "a command and an unmarked method keep their names");
            // Renamed and nothing else: each keeps its body, its marks and its place
            foreach (var method in was.Methods.Where(m => Messages.Contains(m.Name) && m.Name != "LateUpdate"))
            {
                var now = walker.Methods.FirstOrDefault(m => m.Name == IdentityMessages.Prefix + method.Name);
                Program.Check(now != null && now.MetadataToken.RID == method.MetadataToken.RID && now.Body.Instructions.Count == method.Body.Instructions.Count
                              && now.CustomAttributes.Count == method.CustomAttributes.Count && now.Attributes == method.Attributes, $"{method.Name} is renamed and otherwise as it was compiled");
            }
            // The compiler's class for an async method's steps keeps the name it was given: nothing looks for the method by it
            Program.Check(walker.NestedTypes.Any(t => t.Name.StartsWith("<Grow>", StringComparison.Ordinal)), "an async method's steps keep their class");

            // A Start that is a coroutine is hidden as any marked method is: found, Unity would run it as its own.
            // The coroutine it starts is no message and keeps its name, and so do the compiler's classes for their steps
            var sleeper = after.MainModule.GetType("Messaged.Sleeper");
            Program.Set(sleeper.Methods.Where(m => !m.IsConstructor && !m.Name.StartsWith("<Purr>", StringComparison.Ordinal)).Select(m => m.Name), "Nap", "the names Unity finds on a class whose Start is a coroutine");
            Program.Check(sleeper.Methods.Any(m => m.Name == "<Purr>Start" && m.ReturnType.FullName == "System.Collections.IEnumerator"), "a coroutine Start is renamed, an IEnumerator still");
            Program.Check(sleeper.NestedTypes.Any(t => t.Name.StartsWith("<Start>", StringComparison.Ordinal)) && sleeper.NestedTypes.Any(t => t.Name.StartsWith("<Nap>", StringComparison.Ordinal)), "a coroutine's steps keep their class");

            // Touch messages marked [On] are hidden as any marked method is, what they are handed kept; an unmarked one
            // keeps Unity's name
            var toucher = after.MainModule.GetType("Messaged.Toucher");
            Program.Set(toucher.Methods.Where(m => !m.IsConstructor && m.Name != IdentityWeaver.FillName && m.Name != IdentityWeaver.FillAnyName && m.Name != IdentityWeaver.PutName).Select(m => m.Name),
                "<Purr>OnTriggerEnter <Purr>OnCollisionExit OnCollisionStay", "the names Unity finds on a class with touch messages");
            Program.Check(toucher.Methods.Any(m => m.Name == "<Purr>OnTriggerEnter" && m.Parameters.Count == 1 && m.Parameters[0].ParameterType.Name == "Collider"), "a marked OnTriggerEnter keeps its Collider");

            // What is no simulated class, and what is no class Unity sends messages to, is as it was
            var bystander = after.MainModule.GetType("Messaged.Bystander");
            Program.Set(bystander.Methods.Select(m => m.Name).Where(Messages.Contains), "Update Start", "a plain MonoBehaviour's messages are Unity's");
            Program.Set(after.MainModule.GetType("Messaged.Systems").Methods.Select(m => m.Name), "Update", "a static class's system keeps its name");
            Program.Same(said.Count(m => m.Error), 0, "nothing is refused" + Program.Told(said));

            // The steps alone, on an assembly as it was compiled: once renames, twice finds nothing to rename
            using (var alone = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "Weaver.Messages.dll"), new ReaderParameters { AssemblyResolver = resolver, InMemory = true }))
            {
                Program.Check(IdentityMessages.Hide(alone.MainModule), "the fixture has methods to rename");
                Program.Check(!IdentityMessages.Hide(alone.MainModule), "a method renamed is not renamed again");
                Program.Check(alone.MainModule.GetType("Messaged.Walker").Methods.All(m => !m.Name.StartsWith(IdentityMessages.Prefix + IdentityMessages.Prefix, StringComparison.Ordinal)), "...nor named twice over");
            }
            // The fixture's game has none of Unity's names marked, and its marked methods are renamed all the same
            using (var game = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, "woven", "Weaver.Game.dll"), new ReaderParameters { AssemblyResolver = resolver }))
            {
                var quiet = game.MainModule.GetType("Fixture.Quiet");
                Program.Check(quiet.Methods.Any(m => m.Name == "<Purr>Tick") && !quiet.Methods.Any(m => m.Name == "Tick"), "a system under a name of its own is renamed too");
                Program.Check(game.MainModule.GetType("Fixture.Body").Methods.Any(m => m.Name == "Update"), "the game's plain Update is Unity's still");
            }

            Program.Part("the woven messages, loaded", Loaded);
        }

        sealed class WovenMessages : System.Runtime.Loader.AssemblyLoadContext
        {
            public WovenMessages() : base("woven messages") { }

            protected override Assembly Load(AssemblyName name)
            {
                var path = Path.Combine(Program.Here, "woven", name.Name + ".dll");
                return File.Exists(path) ? LoadFromAssemblyPath(path) : null;
            }
        }

        // The woven assembly as a runtime loads it: what Unity's own lookup of a message by its name would find. The
        // plain message runs as C#, and reads what it read before.
        static void Loaded()
        {
            // In a context of its own, as Ran.cs loads the woven game: beside the tests is the assembly as it was compiled
            var context = new WovenMessages();
            var assembly = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Messages.dll"));
            var walker = assembly.GetType("Messaged.Walker", true);
            foreach (var message in Messages)
            {
                var found = walker.GetMethod(message, Any);
                Program.Check(message == "LateUpdate" ? found != null : found == null, message == "LateUpdate" ? "Unity finds the unmarked LateUpdate" : $"Unity finds no {message} to call");
            }
            Program.Check(walker.GetMethod("<Purr>Update", Any) != null && walker.GetMethod("<Purr>Start", Any) != null, "the simulation's methods are there under their new names");
            var one = Activator.CreateInstance(walker);
            walker.GetField("ticks").SetValue(one, 5);
            walker.GetField("started").SetValue(one, 1);
            walker.GetMethod("LateUpdate", Any).Invoke(one, null);
            Program.Same((int)walker.GetField("frames").GetValue(one), 6, "the plain message runs as it was written");
            Program.Same((int)walker.GetMethod("Count", Any).Invoke(one, null), 5, "an unmarked method is called by its name");
        }
    }
}
