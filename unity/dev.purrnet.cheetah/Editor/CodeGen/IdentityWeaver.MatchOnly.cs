// The methods only the match calls, though nothing marks them and no line names them from a [Simulate] method of their
// own class: a class's method for an interface (`target.Damage(5)` runs Door.Damage), an override (a Gun's [Simulate]
// calls `Shots()`, which a Burst has), and what a state class or any other plain class of the game's calls for the match
// (`state.Tick(this)`). The simulation runs them as the lowering wrote them, so none reads a frame's values, and what a
// frame can't show is no trouble there: they are scanned as any plain C# is, last, and nothing is said of them.
//
// They are found by the calls of this assembly: what the simulation's methods reach, less what anything else reaches
// (an Update, a [View], a View's line, a plain script). A method nothing here calls is taken as plain C#'s own, since a
// button of the Inspector or another assembly may call it.

using System;
using System.Collections.Generic;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        readonly HashSet<MethodDefinition> matchOnly = new HashSet<MethodDefinition>();
        bool scansMatchOnly; // Whether the method being scanned is one of them: nothing is said of it (Say)

        // `methods`: the assembly's, with a body; `steps`: the classes the compiler made of its coroutines and async
        // methods; `plainRoot`: whether something else than a call of this assembly runs a method as plain C#
        void FindMatchOnly(List<MethodDefinition> methods, Dictionary<TypeDefinition, MethodDefinition> steps, Func<MethodDefinition, bool> plainRoot)
        {
            var inPlaceOf = InPlaceOf();
            var shown = new HashSet<MethodDefinition>(); // The lambdas handed to a View, which run as plain C#

            HashSet<MethodDefinition> Reached(IEnumerable<MethodDefinition> from)
            {
                var into = new HashSet<MethodDefinition>();
                var left = new Stack<MethodDefinition>();
                void Go(MethodDefinition to)
                {
                    if (to == null || !into.Add(to)) return;
                    left.Push(to);
                    if (inPlaceOf.TryGetValue(to, out var others))
                        foreach (var other in others) Go(other);
                }
                foreach (var method in from) Go(method);
                while (left.Count > 0)
                {
                    var method = left.Pop();
                    if (!method.HasBody) continue;
                    if (StepsOf(method) is TypeDefinition machine && machine.Module == module)
                        foreach (var step in machine.Methods) Go(step);
                    foreach (var instruction in method.Body.Instructions)
                    {
                        var code = instruction.OpCode.Code;
                        if (code != Code.Call && code != Code.Callvirt && code != Code.Ldftn && code != Code.Ldvirtftn && code != Code.Newobj) continue;
                        var called = Here(instruction.Operand as MethodReference);
                        if (called == null) continue;
                        if (code == Code.Ldftn && HandedToView(instruction)) shown.Add(called);
                        else Go(called);
                    }
                }
                return into;
            }

            // A behavior tree is made as its class is: what its leaves name, the match calls
            var match = Reached(methods.Where(m => lowered.Contains(m) || (m.Name == ".cctor"
                && m.DeclaringType.Fields.Any(f => f.IsStatic && f.FieldType.Name.StartsWith("BehaviorTree`", StringComparison.Ordinal)))));
            var plain = Reached(methods.Where(m => !lowered.Contains(m) && !steps.ContainsKey(m.DeclaringType)
                && (Simulated(m.DeclaringType) ? plainRoot(m) : !match.Contains(m) && !OfLowered(m))).Concat(shown).ToList());
            foreach (var method in match)
                if (!plain.Contains(method)) matchOnly.Add(method);
        }

        // Whether the function an `ldftn` loads is the lambda of a `View(() => ...)`: it goes into a delegate, which may be
        // kept for the next time, and then to the call
        static bool HandedToView(Instruction at)
        {
            for (var next = at.Next; next != null; next = next.Next)
            {
                var code = next.OpCode.Code;
                if (code == Code.Newobj || code == Code.Dup || code == Code.Stsfld || code == Code.Nop) continue;
                return (code == Code.Call || code == Code.Callvirt) && next.Operand is MethodReference called && called.Name == "View";
            }
            return false;
        }

        // The assembly's own method a reference names, or null: nearly every call is of Unity's or .NET's, which their
        // class says without finding the method
        MethodDefinition Here(MethodReference reference)
        {
            if (reference is MethodDefinition here) return here.Module == module ? here : null;
            if (reference == null || Here(reference.DeclaringType) == null) return null;
            var found = reference.Resolve();
            return found != null && found.Module == module ? found : null;
        }

        TypeDefinition Here(TypeReference reference)
        {
            if (reference == null || reference is ArrayType || reference is GenericParameter) return null;
            var of = reference.GetElementType();
            if (of is TypeDefinition here) return here.Module == module ? here : null;
            if (of.Scope is AssemblyNameReference) return null;
            var found = Resolve(of);
            return found != null && found.Module == module ? found : null;
        }

        // The methods a call of one may run in its place, of this assembly: each override under it, and each class's own
        // for an interface's
        Dictionary<MethodDefinition, List<MethodDefinition>> InPlaceOf()
        {
            var found = new Dictionary<MethodDefinition, List<MethodDefinition>>();
            void Runs(MethodDefinition method, MethodDefinition of)
            {
                if (of == null || of == method) return;
                if (!found.TryGetValue(of, out var list)) found[of] = list = new List<MethodDefinition>();
                if (!list.Contains(method)) list.Add(method);
            }
            foreach (var type in module.GetTypes())
            {
                if (type.IsInterface) continue;
                foreach (var method in type.Methods)
                {
                    if (!method.IsVirtual) continue;
                    foreach (var of in method.Overrides) Runs(method, Here(of)); // `void IHurt.Damage(int amount)`
                    if (method.IsNewSlot) continue;
                    for (var above = Here(type.BaseType); above != null; above = Here(above.BaseType)) Runs(method, above.Methods.FirstOrDefault(m => Alike(m, method)));
                }
                foreach (var of in Interfaces(type))
                {
                    foreach (var asked in of.Methods)
                    {
                        MethodDefinition own = null;
                        for (var on = type; on != null && own == null; on = Here(on.BaseType)) own = on.Methods.FirstOrDefault(m => Alike(m, asked));
                        if (own != null) Runs(own, asked);
                    }
                }
            }
            return found;
        }

        // A type's interfaces of this assembly, with those they are under (C# lists them all; another compiler may not)
        IEnumerable<TypeDefinition> Interfaces(TypeDefinition type)
        {
            var all = new List<TypeDefinition>();
            void Add(TypeDefinition of)
            {
                foreach (var one in of.Interfaces)
                {
                    var at = Here(one.InterfaceType);
                    if (at == null || all.Contains(at)) continue;
                    all.Add(at);
                    Add(at);
                }
            }
            Add(type);
            return all;
        }

        // Whether one may run in place of the other: the same name and parameters, one of a `T` taken as any
        static bool Alike(MethodDefinition one, MethodDefinition other)
        {
            if (!one.IsVirtual || one.IsStatic || one.Name != other.Name || one.Parameters.Count != other.Parameters.Count) return false;
            for (var i = 0; i < one.Parameters.Count; i++)
            {
                TypeReference a = one.Parameters[i].ParameterType, b = other.Parameters[i].ParameterType;
                if (!a.ContainsGenericParameter && !b.ContainsGenericParameter && a.FullName != b.FullName) return false;
            }
            return true;
        }
    }
}
