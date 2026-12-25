// Unity sends a MonoBehaviour its messages by their names: a method named `Update` is called every frame and one
// named `Start` once, whatever it is marked with. A method the simulation runs ([Simulate], [On<T>], [View]) is lowered
// and run as the game's own code, on every machine, and must not run as C# on this one too. So each is renamed in the
// built assembly, to a name no message has and no C# can write (`<Purr>Update`): Unity finds no `Update` on the
// class, and calls nothing. Every method the simulation runs is renamed, not only those named as a message today,
// so there is no list of Unity's messages here to fall behind an editor's.
//
// Nothing can be calling one: the lowering refuses a call of such a method from lowered code (PCS0106) and from
// plain C# (PCS0507), and its body is never run as C#. A [Command] keeps its name: plain C# calls it, and its body
// is replaced (IdentityWeaver.cs). So does a [View] or [On<T>, Local] method of a class's object, and a static [View],
// which are plain C# the runtime calls and no message's name (IdentityWeaver.Views.cs): the weaver hands those over to
// be left. Outside Unity there is no post-processor and nothing that calls a method by its
// name. This file uses Mono.Cecil alone, as IdentityWeaver.cs does, and is tested with it (unity/tests/weaver).

using System;
using System.Collections.Generic;
using Mono.Cecil;

namespace PurrNet.Cheetah.CodeGen
{
    public static class IdentityMessages
    {
        public const string Prefix = "<Purr>";

        const string Space = "PurrNet.Cheetah";

        // Renames each method of `module` that the simulation runs, on a class Unity sends messages to, but those of
        // `kept`. True where one was renamed. A method renamed already is left as it is.
        public static bool Hide(ModuleDefinition module, ICollection<MethodDefinition> kept = null)
        {
            var changed = false;
            foreach (var type in module.GetTypes())
            {
                if (!type.IsClass || type.IsValueType || !type.HasMethods) continue;
                var sent = 0; // 0: not asked yet, 1: Unity sends it messages, 2: it sends it none
                foreach (var method in type.Methods)
                {
                    if (!Run(method) || method.Name.StartsWith(Prefix, StringComparison.Ordinal) || (kept != null && kept.Contains(method))) continue;
                    if (sent == 0) sent = Sent(type) ? 1 : 2;
                    if (sent == 2) break;
                    method.Name = Prefix + method.Name;
                    changed = true;
                }
            }
            return changed;
        }

        // Whether the simulation runs a method: marked [Simulate], [On<T>] or [View]
        static bool Run(MethodDefinition method)
        {
            if (!method.HasCustomAttributes) return false;
            foreach (var a in method.CustomAttributes)
            {
                if (a.AttributeType.Namespace != Space) continue;
                var name = a.AttributeType.Name;
                if (name == "SimulateAttribute" || name == "OnAttribute`1" || name == "ViewAttribute") return true;
            }
            return false;
        }

        // Whether Unity sends a class messages: a MonoBehaviour, which every simulated class is. A base that can't
        // be found is taken for one: a method the simulation runs loses nothing by its name.
        static bool Sent(TypeDefinition type)
        {
            for (var depth = 0; depth < 64; depth++)
            {
                var b = type.BaseType;
                if (b == null) return false;
                if (b.FullName == "UnityEngine.MonoBehaviour" || b.FullName == Space + ".SimulatedIdentity") return true;
                if (b.FullName == "System.Object" || b.FullName == "System.ValueType") return false;
                try
                {
                    type = b.Resolve();
                }
                catch (AssemblyResolutionException)
                {
                    return true;
                }
                if (type == null) return true;
            }
            return true;
        }
    }
}
