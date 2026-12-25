using System.Linq;
using System.Text;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        // A caller-owned stack frame, with one slot for the result followed by the arguments.
        // No object[], reflection invocation or boxing. The fixed locals keep every managed
        // buffer pinned across later argument evaluation and the unmanaged call.
        void Native(MethodDefinition method)
        {
            var slot = api.GetType(Space + ".NativeArgument");
            if (slot == null || !method.IsStatic || method.HasGenericParameters || method.DeclaringType.HasGenericParameters ||
                method.Parameters.Any(p => p.ParameterType.IsByReference) || method.ReturnType.IsByReference) return;
            MethodReference Bridge(string name) => module.ImportReference(slot.Methods.Single(m => m.Name == name));
            MethodReference Of(string name, TypeReference t)
            {
                var call = new GenericInstanceMethod(Bridge(name));
                call.GenericArguments.Add(t);
                return call;
            }
            var body = method.Body = new MethodBody(method) { InitLocals = true };
            method.DebugInformation.SequencePoints.Clear();
            method.DebugInformation.Scope = null;
            var il = body.GetILProcessor();
            var slots = Variable(body, module.TypeSystem.IntPtr);
            int count = method.Parameters.Count + 1;
            il.Emit(OpCodes.Ldc_I4, count * 24);
            il.Emit(OpCodes.Conv_U);
            il.Emit(OpCodes.Localloc);
            il.Emit(OpCodes.Stloc, slots);
            var result = method.ReturnType.MetadataType == MetadataType.Void ? null : Variable(body, method.ReturnType);
            for (int i = 0; i < count; i++)
            {
                il.Emit(OpCodes.Ldloc, slots);
                il.Emit(OpCodes.Ldc_I4, i * 24);
                il.Emit(OpCodes.Add);
                if (i == 0 && result == null)
                {
                    il.Emit(OpCodes.Initobj, module.ImportReference(slot));
                    continue;
                }
                var parameter = i == 0 ? null : method.Parameters[i - 1];
                var type = parameter?.ParameterType ?? method.ReturnType;
                if (type is GenericInstanceType n && n.ElementType.FullName == "Unity.Collections.NativeArray`1")
                {
                    var element = n.GenericArguments[0];
                    il.Emit(OpCodes.Ldarg, parameter);
                    il.Emit(OpCodes.Sizeof, element);
                    il.Emit(OpCodes.Call, Of("Buffer", element));
                }
                else
                {
                    if (type is ArrayType array)
                    {
                        type = array.ElementType;
                        var pin = Variable(body, new PinnedType(new ByReferenceType(type)));
                        il.Emit(OpCodes.Ldarg, parameter);
                        il.Emit(OpCodes.Call, Of("First", type));
                        il.Emit(OpCodes.Stloc, pin);
                        il.Emit(OpCodes.Ldloc, pin);
                        il.Emit(OpCodes.Conv_I);
                        il.Emit(OpCodes.Ldarg, parameter);
                        il.Emit(OpCodes.Ldlen);
                        il.Emit(OpCodes.Conv_I4);
                    }
                    else
                    {
                        if (parameter == null) il.Emit(OpCodes.Ldloca, result);
                        else il.Emit(OpCodes.Ldarga, parameter);
                        il.Emit(OpCodes.Conv_I);
                        il.Emit(OpCodes.Ldc_I4_M1);
                    }
                    il.Emit(OpCodes.Sizeof, type);
                    il.Emit(OpCodes.Call, Of("Value", type));
                }
                il.Emit(OpCodes.Stobj, module.ImportReference(slot));
            }
            string qualified = StaticName(method);
            uint id = 2166136261;
            foreach (byte b in Encoding.UTF8.GetBytes(qualified)) id = unchecked((id ^ b) * 16777619);
            il.Emit(OpCodes.Ldc_I4, unchecked((int)id));
            il.Emit(OpCodes.Ldloc, slots);
            il.Emit(OpCodes.Ldc_I4, count);
            il.Emit(OpCodes.Ldstr, qualified);
            il.Emit(OpCodes.Call, Bridge("Call"));
            if (result != null) il.Emit(OpCodes.Ldloc, result);
            il.Emit(OpCodes.Ret);
            changed = true;
        }
    }
}
