// The API's marks with a type argument ([On<T>], [Before<T>], [After<T>], [With<T>], [Without<T>]) are taken out of a
// player's assemblies once all is woven. Nothing of a player reads one, and IL2CPP before Unity 6000.5 can't convert an
// assembly that has one (an InvalidCastException, MethodRefOnTypeInst to MethodDefinition): a WebGL or a phone's build
// of any game with [On<T>] failed, but where Managed Stripping Level was High, which leaves attributes out. Another
// assembly's weave reads the compiled one, which keeps them.

using Mono.Cecil;

namespace PurrNet.Cheetah.CodeGen
{
    public sealed partial class IdentityWeaver
    {
        static bool LeaveOutMarks(ModuleDefinition module)
        {
            var found = false;
            foreach (var type in module.GetTypes())
            {
                found |= Unmark(type);
                foreach (var method in type.Methods)
                {
                    found |= Unmark(method);
                    foreach (var parameter in method.Parameters) found |= Unmark(parameter);
                }
            }
            return found;
        }

        static bool Unmark(ICustomAttributeProvider on)
        {
            if (!on.HasCustomAttributes) return false;
            var found = false;
            for (int i = on.CustomAttributes.Count - 1; i >= 0; i--)
            {
                if (!(on.CustomAttributes[i].AttributeType is GenericInstanceType mark) || mark.ElementType.Namespace != Space) continue;
                on.CustomAttributes.RemoveAt(i);
                found = true;
            }
            return found;
        }
    }
}
