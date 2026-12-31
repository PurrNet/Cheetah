// The fields plain C# is shown whole: one the runtime makes and fills by what the C# type holds (PurrCodecs), where a
// value of its own for each part won't do (IdentityWeaver.Lay). An object of a class of the game's, an array, a queue, a
// list of lists, a struct that holds one of those.
//
// The objects a frame made are filled again by the next, and no others: `static readonly Calm Rest` may be the state of a
// hundred guards. So each such field has another beside it, hidden and unsaved, with what the last frame stored
// (IdentityWeave.Kept).

using System;
using System.Collections.Generic;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        const string KeptObjectsPrefix = "<Purr>Kept_";

        // Null where plain C# is handed a value of `type` whole. Otherwise what of it, or of what it holds, it isn't.
        // A method an object holds is the match's alone: the object has none there
        string Unshown(TypeReference type, HashSet<string> seen = null, bool inObject = false)
        {
            seen ??= new HashSet<string>();
            if (!seen.Add(type.FullName)) return null;
            if (Laid(type, out _, out _) != AsNone || IsReference(type) || IsBody(type) || IsRow(type)) return null;
            if (type is ArrayType array) return array.Rank > 3 ? $"arrays of {array.Rank} dimensions" : Unshown(array.ElementType, seen, inObject);
            if (type.IsGenericParameter) return type.Name + " values";
            var of = type as GenericInstanceType;
            if (of != null && !OwnGeneric(type))
                return IsHolder(of.ElementType) ? of.GenericArguments.Select(argument => Unshown(argument, seen, inObject)).FirstOrDefault(lacks => lacks != null) : type.Name + " values";
            var found = Resolve(type);
            // (Unity's own, set in the Inspector, may be no object of the match's: a field of the class's own keeps what was set)
            if (inObject && (type.FullName == "UnityEngine.GameObject" || type.FullName == "UnityEngine.Transform" || IsMethod(found))) return null;
            if (found == null || !Own(found) || !found.IsValueType && !IsObject(found)) return type.IsValueType ? "structs that hold more than numbers (" + type.Name + ")" : type.Name + " values";
            foreach (var one in found.IsValueType ? new[] { found } : Family(found))
            {
                for (var at = one; at != null && at.FullName != "System.Object"; at = at.IsValueType || at.BaseType == null ? null : Resolve(at.BaseType))
                {
                    foreach (var field in at.Fields)
                    {
                        if (!field.IsStatic && Unshown(new Hop(field, of).Type, seen, inObject || !found.IsValueType) is string lacks) return lacks;
                    }
                }
            }
            return null;
        }

        // .NET's that the match keeps as its own, by what they hold
        static bool IsHolder(TypeReference generic)
        {
            var name = generic.FullName;
            return name == ListName || name == "System.Collections.Generic.Dictionary`2" || name == "System.Collections.Generic.HashSet`1" || name == "System.Collections.Generic.Queue`1"
                || name == "System.Collections.Generic.Stack`1" || name == "System.Nullable`1" || name.StartsWith("System.ValueTuple`", StringComparison.Ordinal);
        }

        static bool IsMethod(TypeDefinition type) => type?.BaseType != null && type.BaseType.FullName == "System.MulticastDelegate";

        // Whether a type is a class of the game's own whose objects are values of the match's (a state, an item), or an
        // interface of such classes
        bool IsObject(TypeDefinition type)
        {
            if (type == null || type.IsValueType || type.HasGenericParameters || IsMethod(type) || !Own(type) || IsReference(type) || UnityObject(type)) return false;
            var space = Outermost(type).Namespace ?? "";
            return space != "System" && !space.StartsWith("System.", StringComparison.Ordinal) && type.Module.Assembly.Name.Name != ApiAssembly;
        }

        // The classes an object in a field of `type` may be of: itself, and each under it, or that implements it, in this
        // assembly and in its own
        IEnumerable<TypeDefinition> Family(TypeDefinition type)
        {
            if (families.TryGetValue(type, out var known)) return known;
            var found = new List<TypeDefinition>();
            foreach (var other in type.Module == module ? module.GetTypes() : type.Module.GetTypes().Concat(module.GetTypes()))
            {
                if (other == type || other.IsClass && !other.IsValueType && Is(other, type)) found.Add(other);
            }
            return families[type] = found;
        }

        readonly Dictionary<TypeDefinition, List<TypeDefinition>> families = new Dictionary<TypeDefinition, List<TypeDefinition>>();

        bool Is(TypeDefinition type, TypeDefinition above, int depth = 0)
        {
            for (var at = type; at != null && depth < 64; at = at.BaseType == null ? null : Resolve(at.BaseType), depth++)
            {
                if (at == above) return true;
                if (above.IsInterface && at.Interfaces.Any(i => Resolve(i.InterfaceType) is TypeDefinition face && Is(face, above, depth + 1))) return true;
            }
            return false;
        }

        // Every class of the game's a value of `type` may have objects of, however deep
        void Objects(TypeReference type, HashSet<TypeDefinition> into, int depth = 0)
        {
            if (type is ArrayType array) type = array.ElementType;
            if (type is GenericInstanceType generic)
            {
                foreach (var of in generic.GenericArguments) Objects(of, into, depth + 1);
            }
            if (depth > 16 || type.IsPrimitive || type.IsGenericParameter || type.IsArray) return;
            var found = Resolve(type);
            if (found == null || found.IsEnum || !Own(found) || !found.IsValueType && !IsObject(found)) return;
            foreach (var one in found.IsValueType ? new[] { found } : Family(found))
            {
                if (!into.Add(one)) continue;
                for (var at = one; at != null && at.FullName != "System.Object"; at = at.IsValueType || at.BaseType == null ? null : Resolve(at.BaseType))
                {
                    foreach (var field in at.Fields)
                    {
                        if (!field.IsStatic) Objects(field.FieldType, into, depth + 1);
                    }
                }
            }
        }

        // The runtime makes the objects by their class alone, found by its name, so a player's build that strips code
        // is told to leave each class, and what its constructors keep of it
        void Preserve(TypeReference of)
        {
            var preserve = UnityType("PreserveAttribute", "UnityEngine.Scripting")?.Methods.FirstOrDefault(m => m.IsConstructor && !m.IsStatic && m.Parameters.Count == 0);
            if (preserve == null) return;
            var held = new HashSet<TypeDefinition>();
            Objects(of, held);
            foreach (var type in held)
            {
                if (type.Module != module || type.IsValueType || type.IsInterface || !preserved.Add(type)) continue;
                if (!Marked(type, "PreserveAttribute", "UnityEngine.Scripting")) type.CustomAttributes.Add(new CustomAttribute(module.ImportReference(preserve)));
                foreach (var method in type.Methods)
                {
                    if (method.IsConstructor && !method.IsStatic && !Marked(method, "PreserveAttribute", "UnityEngine.Scripting"))
                        method.CustomAttributes.Add(new CustomAttribute(module.ImportReference(preserve)));
                }
                changed = true;
            }
        }

        readonly HashSet<TypeDefinition> preserved = new HashSet<TypeDefinition>();

        // had = IdentityWeave.Kept<T>(row, place, had, ref kept): with the row and the place loaded, and `one` the object,
        // or null for a static
        void Whole(ILProcessor il, VariableDefinition one, Leaf leaf)
        {
            Current(il, one, leaf);
            if (leaf.Kept == null)
            {
                var field = leaf.Path[0].Field;
                leaf.Kept = new FieldDefinition(KeptObjectsPrefix + leaf.Name, FieldAttributes.Private | FieldAttributes.NotSerialized | (field.IsStatic ? FieldAttributes.Static : 0), module.ImportReference(leaf.Type));
                field.DeclaringType.Fields.Add(leaf.Kept);
                Preserve(leaf.Type);
            }
            if (leaf.Kept.IsStatic) il.Emit(OpCodes.Ldsflda, leaf.Kept);
            else
            {
                il.Emit(OpCodes.Ldloc, one);
                il.Emit(OpCodes.Ldflda, leaf.Kept);
            }
            il.Emit(OpCodes.Call, Generic("Kept", 4, leaf.Type));
        }
    }
}
