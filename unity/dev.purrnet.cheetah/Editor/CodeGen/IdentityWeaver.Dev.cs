// What is [Dev], in a release player's compile: its code is taken out before anything else reads
// the assembly. A [Dev] method, and each of a [Dev] class's, is left there empty, since what names one by its name (an
// Inspector's button, a class saved on an object) would be missing it; what the compiler made of its code apart from
// it (a coroutine's steps, a lambda, a local function) is emptied too. It loses its marks, so no command, view or
// handler of it is said to the runtime, and a [Dev] simulated class is a script of no entity, as purr's release build
// bakes none of it. The C# every build has doesn't call any of it: the lowering says so where it would (PCS0599).

using System;
using System.Collections.Generic;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        static bool Developed(TypeDefinition type)
        {
            for (; type != null; type = type.DeclaringType)
            {
                if (Marked(type, "DevAttribute")) return true;
            }
            return false;
        }

        static bool Developed(MethodDefinition method)
        {
            if (Marked(method, "DevAttribute") || Developed(method.DeclaringType)) return true;
            if (!method.IsGetter && !method.IsSetter) return false;
            var property = method.DeclaringType.Properties.FirstOrDefault(p => p.GetMethod == method || p.SetMethod == method);
            return property != null && Marked(property, "DevAttribute");
        }

        void LeaveOutDev()
        {
            var emptied = new HashSet<MethodDefinition>();
            var open = new Stack<MethodDefinition>();
            foreach (var type in module.GetTypes())
            {
                foreach (var method in type.Methods)
                {
                    // (An object's constructor sets its fields and calls its base's: Unity makes one of any script)
                    if (method.HasBody && Developed(method) && !(method.IsConstructor && !method.IsStatic) && emptied.Add(method)) open.Push(method);
                }
            }
            if (emptied.Count == 0) return;
            changed = true;
            while (open.Count > 0)
            {
                var method = open.Pop();
                foreach (var instruction in method.Body.Instructions)
                {
                    var made = (instruction.Operand as MethodReference)?.Resolve();
                    if (made == null || made.Module != module) continue;
                    if (made.IsConstructor && made.DeclaringType.Name.StartsWith("<", StringComparison.Ordinal) && made.DeclaringType.Name.Contains(">d"))
                    {
                        // A coroutine's or an async method's steps: a class of its own
                        foreach (var step in made.DeclaringType.Methods)
                        {
                            if (step.HasBody && !step.IsConstructor && emptied.Add(step)) open.Push(step);
                        }
                    }
                    else if (made.HasBody && made.Name.StartsWith("<", StringComparison.Ordinal) && !made.Name.StartsWith(GeneratedPrefix, StringComparison.Ordinal) && emptied.Add(made)) open.Push(made);
                }
                // (...and a struct in an optimized compile, which no constructor makes)
                foreach (var local in method.Body.Variables)
                {
                    var steps = local.VariableType.Resolve();
                    if (steps == null || steps.Module != module || !steps.IsValueType || !steps.Name.StartsWith("<", StringComparison.Ordinal) || !steps.Name.Contains(">d")) continue;
                    foreach (var step in steps.Methods)
                    {
                        if (step.HasBody && emptied.Add(step)) open.Push(step);
                    }
                }
            }
            foreach (var method in emptied)
            {
                if (facts != null) NotCalled(method);
                Empty(method);
                for (int i = method.CustomAttributes.Count - 1; i >= 0; i--)
                {
                    if (method.CustomAttributes[i].AttributeType.Namespace == Space) method.CustomAttributes.RemoveAt(i);
                }
            }
            if (facts == null) return;
            foreach (var type in module.GetTypes())
            {
                if (Developed(type)) facts.ByClass.Remove(type.FullName.Replace('/', '+'));
            }
        }

        // No call of a [View] or a handler is written (IdentityWeaver.Views.cs)
        void NotCalled(MethodDefinition method)
        {
            var metadata = method.DeclaringType.FullName.Replace('/', '+');
            if (facts.ByClass.TryGetValue(metadata, out var identity)) identity.Views.RemoveAll(view => Declared(method.DeclaringType, view) == method);
            facts.StaticViews.RemoveAll(view => view.Class == metadata && DeclaredStatic(method.DeclaringType, view) == method);
        }

        // Nothing, or its type's default
        static void Empty(MethodDefinition method)
        {
            var body = method.Body = new MethodBody(method);
            method.DebugInformation.SequencePoints.Clear();
            method.DebugInformation.CustomDebugInformations.Clear();
            method.DebugInformation.StateMachineKickOffMethod = null;
            method.DebugInformation.Scope = null;
            var il = body.GetILProcessor();
            var returns = method.ReturnType;
            if (returns.IsByReference)
            {
                il.Emit(OpCodes.Ldnull);
                il.Emit(OpCodes.Throw);
                return;
            }
            if (returns.MetadataType != MetadataType.Void)
            {
                body.InitLocals = true;
                body.Variables.Add(new VariableDefinition(returns));
                il.Emit(OpCodes.Ldloc_0);
            }
            il.Emit(OpCodes.Ret);
        }
    }
}
