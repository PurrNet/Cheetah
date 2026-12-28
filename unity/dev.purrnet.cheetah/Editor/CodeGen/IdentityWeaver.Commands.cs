// A command and an identity share the layout of C# structs and lists (Lay, IdentityClass.Place).
// The command writes the fields in the opposite direction, from typed arguments to the running game's bytes.
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        // The wire takes no maps, sets or lists whose elements hold text or another list. Refuse an
        // inaccessible field here rather than emitting a field load the runtime would reject.
        bool CommandLeaf(Leaf leaf) =>
            leaf.Kind != AsCollection && !(leaf.Kind == AsText && leaf.In != null) &&
            leaf.Path.All(hop => hop.Field.IsPublic || (hop.Field.Module == module && (hop.Field.IsAssembly || hop.Field.IsFamilyOrAssembly)));

        static void CommandPlace(ILProcessor il, VariableDefinition at, int k)
        {
            il.Emit(OpCodes.Ldloc, at);
            il.Emit(OpCodes.Ldc_I4, k);
            il.Emit(OpCodes.Ldelem_I4);
        }

        // Read a command argument or a list element, down the path of a struct's fields if needed.
        void CommandRead(ILProcessor il, Leaf leaf, VariableDefinition item)
        {
            if (item != null && leaf.List != null)
            {
                // A scalar element. The path names the list in its parent, already read before the loop.
                il.Emit(OpCodes.Ldloc, item);
                return;
            }
            if (item != null) il.Emit(OpCodes.Ldloca, item);
            else il.Emit(leaf.Path.Length == 0 ? OpCodes.Ldarg : OpCodes.Ldarga, leaf.Of.Argument);
            for (var k = 0; k < leaf.Path.Length; k++)
                il.Emit(k + 1 == leaf.Path.Length ? OpCodes.Ldfld : OpCodes.Ldflda, Field(leaf.Path[k]));
        }

        // Write one leaf in the command or in an element. A list of scalars has no per-element field
        // offsets, only the stride (the top byte of the list's place, also the width for an enum).
        void CommandWrite(ILProcessor il, VariableDefinition command, VariableDefinition bytes,
            VariableDefinition at, Leaf leaf, int k, VariableDefinition item)
        {
            if (leaf.Kind == AsText)
            {
                il.Emit(OpCodes.Ldloc, command);
                il.Emit(OpCodes.Ldc_I4, k);
                CommandRead(il, leaf, item);
                il.Emit(OpCodes.Call, Api("Put", 3, "System.String"));
                return;
            }
            il.Emit(OpCodes.Ldloc, bytes);
            if (leaf.List == null)
            {
                CommandPlace(il, at, k);
                if (leaf.Kind == AsBytes) il.Emit(OpCodes.Add);
            }
            else if (leaf.Kind == AsReference) il.Emit(OpCodes.Ldc_I4_0);
            else if (leaf.Kind != AsBytes)
            {
                CommandPlace(il, at, k);
                il.Emit(OpCodes.Ldc_I4, unchecked((int)0xFF000000));
                il.Emit(OpCodes.And);
            }
            CommandRead(il, leaf, item);
            switch (leaf.Kind)
            {
            case AsBytes:
                il.Emit(OpCodes.Unaligned, (byte)1);
                il.Emit(OpCodes.Stobj, module.ImportReference(leaf.Type));
                return;
            case AsReference:
                Naming(il, leaf.Type);
                return;
            case AsWhole:
                il.Emit(leaf.Whole == MetadataType.Byte || leaf.Whole == MetadataType.UInt16 || leaf.Whole == MetadataType.UInt32 || leaf.Whole == MetadataType.UInt64 ? OpCodes.Conv_U8 : OpCodes.Conv_I8);
                break;
            case AsRow:
                il.Emit(OpCodes.Call, Generic("RowOf", 1, leaf.Type));
                break;
            case AsPlayer:
                il.Emit(OpCodes.Call, Api("PlaceOf", 1));
                break;
            case AsLetter:
                il.Emit(OpCodes.Conv_U8);
                break;
            }
            il.Emit(OpCodes.Call, Api("Whole", 3));
        }

        void CommandList(MethodBody body, ILProcessor il, VariableDefinition command, VariableDefinition at, Leaf leaf, int k)
        {
            var actual = leaf.Path.Length == 0 ? leaf.Of.Argument.ParameterType : leaf.Path[leaf.Path.Length - 1].Type;
            var list = Variable(body, module.ImportReference(actual));
            var generic = list.VariableType as GenericInstanceType;
            var int32 = module.TypeSystem.Int32;
            var count = Variable(body, int32);
            var start = Variable(body, int32);
            var stride = Variable(body, int32);
            var index = Variable(body, int32);
            var pinned = Variable(body, new PinnedType(new ByReferenceType(module.TypeSystem.Byte)));
            var into = Variable(body, module.TypeSystem.IntPtr);
            var item = Variable(body, module.ImportReference(leaf.Type));
            var done = Instruction.Create(OpCodes.Nop);
            var loop = Instruction.Create(OpCodes.Ldloc, list);

            // A null or empty list keeps the zero handle the command began with.
            CommandRead(il, leaf, null);
            il.Emit(OpCodes.Stloc, list);
            il.Emit(OpCodes.Ldloc, list);
            il.Emit(OpCodes.Brfalse, done);
            il.Emit(OpCodes.Ldloc, list);
            if (generic == null)
            {
                il.Emit(OpCodes.Ldlen);
                il.Emit(OpCodes.Conv_I4);
            }
            else il.Emit(OpCodes.Callvirt, OfList(generic, "get_Count", int32));
            il.Emit(OpCodes.Stloc, count);
            il.Emit(OpCodes.Ldloc, count);
            il.Emit(OpCodes.Brfalse, done);

            // fixed (byte* into = &IdentityWeave.CommandItems(command, k, count, out start, out stride)[start])
            il.Emit(OpCodes.Ldloc, command);
            il.Emit(OpCodes.Ldc_I4, k);
            il.Emit(OpCodes.Ldloc, count);
            il.Emit(OpCodes.Ldloca, start);
            il.Emit(OpCodes.Ldloca, stride);
            il.Emit(OpCodes.Call, Api("CommandItems", 5));
            il.Emit(OpCodes.Ldloc, start);
            il.Emit(OpCodes.Ldelema, module.TypeSystem.Byte);
            il.Emit(OpCodes.Stloc, pinned);
            il.Emit(OpCodes.Ldloc, pinned);
            il.Emit(OpCodes.Conv_U);
            il.Emit(OpCodes.Stloc, into);

            // for (int i = 0; i < count; ++i, into += stride) { var item = list[i]; ... }
            il.Emit(OpCodes.Ldc_I4_0);
            il.Emit(OpCodes.Stloc, index);
            il.Append(loop);
            il.Emit(OpCodes.Ldloc, index);
            if (generic == null) il.Emit(OpCodes.Ldelem_Any, item.VariableType);
            else
            {
                if (generic.ElementType.GenericParameters.Count == 0) generic.ElementType.GenericParameters.Add(new GenericParameter(generic.ElementType));
                il.Emit(OpCodes.Callvirt, OfList(generic, "get_Item", generic.ElementType.GenericParameters[0], int32));
            }
            il.Emit(OpCodes.Stloc, item);
            if (leaf.Kind == AsFields)
            {
                // Lay puts each field immediately after its list in the command's layout.
                foreach (var sub in leaf.Subs) CommandWrite(il, command, into, at, sub, ++k, item);
            }
            else CommandWrite(il, command, into, at, leaf, k, item);
            il.Emit(OpCodes.Ldloc, into);
            il.Emit(OpCodes.Ldloc, stride);
            il.Emit(OpCodes.Add);
            il.Emit(OpCodes.Stloc, into);
            il.Emit(OpCodes.Ldloc, index);
            il.Emit(OpCodes.Ldc_I4_1);
            il.Emit(OpCodes.Add);
            il.Emit(OpCodes.Dup);
            il.Emit(OpCodes.Stloc, index);
            il.Emit(OpCodes.Ldloc, count);
            il.Emit(OpCodes.Blt, loop);
            il.Emit(OpCodes.Ldc_I4_0);
            il.Emit(OpCodes.Conv_U);
            il.Emit(OpCodes.Stloc, pinned);
            il.Append(done);
        }
    }
}
