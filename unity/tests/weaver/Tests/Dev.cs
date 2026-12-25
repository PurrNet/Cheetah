// What is [Dev] (the fixture Weaver.Dev), woven as a development build's compile is and as a release's: the first as
// any code, and the second with none of its code or its text, no command, view or handler of it said to the runtime,
// and its methods there, empty, for what names one by its name (an Inspector's button).

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.Loader;
using Mono.Cecil;
using Mono.Cecil.Cil;
using PurrNet.Cheetah.CodeGen;

namespace WeaverTests
{
    static class Developed
    {
        public static void Run()
        {
            foreach (var release in new[] { false, true })
            {
                var said = new List<WeaveMessage>();
                var into = release ? "dev-release" : "dev-editor";
                var facts = IdentityFacts.Read(Path.Combine(Program.Here, "facts-dev"), "Weaver.Dev");
                Program.Check(Program.Weave("Weaver.Dev", facts, into, said, release: release, player: release), "the fixture of [Dev] is woven");
                Program.Same(said.Count, 0, "nothing is said of it" + Program.Told(said));
                Program.Part("[Dev], written", () => Written(into, release));
            }
            Program.Part("[Dev], run in a release", Ran);
        }

        static IEnumerable<TypeDefinition> All(ModuleDefinition module) => module.GetTypes();

        static void Written(string into, bool release)
        {
            var build = release ? "a release" : "a development build";
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Program.Here);
            using var assembly = AssemblyDefinition.ReadAssembly(Path.Combine(Program.Here, into, "Weaver.Dev.dll"), new ReaderParameters { AssemblyResolver = resolver });
            var module = assembly.MainModule;
            var bodies = All(module).SelectMany(t => t.Methods).Where(m => m.HasBody).ToList();
            var texts = bodies.SelectMany(m => m.Body.Instructions).Where(i => i.OpCode.Code == Code.Ldstr).Select(i => (string)i.Operand).Where(t => t.StartsWith("cheat: ")).Select(t => t.Substring(7));
            Program.Set(texts, release ? "" : "refill view heard range draw count lambda local flash table try tools inner", "the dev code's text in " + build);

            // [On<T>] and [With<T>], which IL2CPP before Unity 6000.5 can't read (IdentityWeaver.Marks.cs)
            var marks = bodies.SelectMany(m => m.CustomAttributes).Where(a => a.AttributeType is GenericInstanceType).Select(a => a.AttributeType.Name);
            Program.Set(marks, release ? "" : "OnAttribute`1 OnAttribute`1 WithAttribute`1", "the marks with a type argument, which a player's assemblies are left none of, in " + build);

            var gun = module.GetType("DevGame", "Gun");
            var range = module.GetType("DevGame", "GunRange");
            List<string> Calls(TypeDefinition type) => type.Methods.Where(m => m.Name.StartsWith("<Purr>View") || m.Name.StartsWith("<Purr>Heard"))
                .SelectMany(m => m.Body.Instructions).Select(i => i.Operand as MethodReference).Where(m => m != null && m.DeclaringType.Name == type.Name).Select(m => m.Name).ToList();
            Program.Set(Calls(gun), release ? "Show" : "Show DrawAmmo Heard", "what the runtime calls of a class in " + build);
            Program.Set(Calls(range), release ? "" : "Draw", "...and of a [Dev] class");
            bool Submits(string name) => gun.Methods.First(m => m.Name == name).Body.Instructions.Any(i => i.Operand is MethodReference m && m.DeclaringType.Name.StartsWith("Identity"));
            Program.Check(Submits("Reload"), "a command's call submits it in " + build);
            Program.Same(Submits("GiveAmmo"), !release, "...and a [Dev] one's in a development build alone");
            var registered = module.GetType("PurrNet.Cheetah.Woven", "Identities").Methods.SelectMany(m => m.Body.Instructions)
                .SelectMany(i => i.Operand is TypeReference t ? new[] { t.Name } : i.Operand is GenericInstanceMethod g ? g.GenericArguments.Select(a => a.Name).ToArray() : new string[0]).ToHashSet();
            Program.Check(registered.Contains("Gun"), "a simulated class is said as the assembly loads in " + build);
            Program.Same(registered.Contains("GunRange"), !release, "...and a [Dev] one in a development build alone");
        }

        static void Ran()
        {
            var context = new AssemblyLoadContext("dev-release");
            context.Resolving += (_, name) => AssemblyLoadContext.Default.LoadFromAssemblyName(name);
            var game = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "dev-release", "Weaver.Dev.dll"));
            var seen = game.GetType("DevGame.Seen");
            int Number(string name) => (int)seen.GetField(name).GetValue(null);
            object Call(object on, string method, params object[] with) => on.GetType().GetMethod(method, with.Select(w => w.GetType()).ToArray()).Invoke(on, with);
            var hud = Activator.CreateInstance(game.GetType("DevGame.Hud"));
            Program.Same(Call(hud, "Count", 2), (object)3, "plain code every build has runs as it was written, its lambda too");
            var blink = (System.Collections.IEnumerator)Call(hud, "Blink");
            while (blink.MoveNext()) { }
            Program.Same(Number("Kept"), 1, "...and its coroutine");
            Program.Same(Call(hud, "Count"), (object)0, "an overload that is [Dev] does nothing, and gives its type's default");
            Program.Same(Call(hud, "Flash"), null, "...a coroutine none");
            Program.Same(Call(hud, "Table"), null, "...a reference null");
            Program.Same(Call(hud, "When"), (object)default(DateTime), "...a struct its default");
            Program.Same(hud.GetType().GetMethod("Same").MakeGenericMethod(typeof(long)).Invoke(hud, new object[] { 4L }), (object)0L, "...and a type parameter's");
            Call(hud, "Try");
            var tools = Activator.CreateInstance(game.GetType("DevGame.Tools"));
            Call(tools, "Run");
            Program.Same(tools.GetType().GetProperty("Doubled").GetValue(tools), (object)0, "a [Dev] class's property too");
            Program.Same(Number("Dev"), 0, "no [Dev] code ran");
            Program.Check(seen.GetField("Said").GetValue(null) == null, "...nor said anything");
        }
    }
}
