// The objects plain C# is handed of what the match keeps in the game's own classes: a state of a class for each
// (`Mood Mood = new Calm();`), an item (`Bag Bag;`), and those a list, an array, a dictionary or a struct has. The match has
// no objects: it sends each as a struct's fields by their names, a class with others under it or beside it (its family)
// with a number first that says which class it is, 0 for null, and the game's schema names each number by its class.
//
// As in Unity (PurrObjects.cs of its package), an object is made once and filled where it is from then on, while the
// match has the same class there: what a HUD keeps goes on showing the match. It is made with no code of the game's run,
// neither its constructor nor its fields' initializers, since every field is then the match's.
//
// Beside them, what the match keeps in a struct of its own for .NET's: Queue<T>, Stack<T>, T[,] and T[,,].
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.CompilerServices;
using Godot;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        // What plain code isn't shown: which method a field holds, a number of the match's that only the match runs, and a
        // class of .NET's the match has none of. Such a field keeps what it was made with, and the build says so where plain
        // code reads it (PCS0601: compiler/csharp/Lowering/Lowerer.Identity.Unshown.cs)
        static bool Unmade(Type type)
        {
            if (type.IsArray) return Unmade(type.GetElementType());
            if (type.IsValueType || type == typeof(string) || type.Assembly == typeof(GodotObject).Assembly || typeof(GodotObject).IsAssignableFrom(type)) return false;
            if (IsCollection(type) || IsLine(type)) return Array.Exists(type.GetGenericArguments(), Unmade);
            return typeof(Delegate).IsAssignableFrom(type) || type.Assembly == typeof(object).Assembly || typeof(IEnumerable).IsAssignableFrom(type);
        }

        static bool IsCollection(Type type) =>
            type.IsGenericType && type.GetGenericTypeDefinition() is var generic && (generic == typeof(List<>) || generic == typeof(HashSet<>) || generic == typeof(Dictionary<,>));

        // A Queue<T> or a Stack<T>
        static bool IsLine(Type type) => type.IsGenericType && type.GetGenericTypeDefinition() is var generic && (generic == typeof(Queue<>) || generic == typeof(Stack<>));

        static bool IsGrid(Type type) => type.IsArray && type.GetArrayRank() > 1;

        // Whether a value of the type is, or has in it, what is filled where it is
        static bool Holds(Type type)
        {
            if (type.IsPrimitive || type.IsEnum || type == typeof(string) || typeof(GodotObject).IsAssignableFrom(type) || type.Assembly == typeof(GodotObject).Assembly) return false;
            if (Holding.TryGetValue(type, out bool holds)) return holds;
            Holding[type] = false; // (while a struct's own fields are asked)
            if (IsGrid(type) || IsLine(type)) holds = true;
            else if (type.IsArray) holds = Holds(type.GetElementType());
            else if (IsCollection(type)) holds = Array.Exists(type.GetGenericArguments(), Holds);
            else if (type.IsValueType) holds = Array.Exists(type.GetFields(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance), field => Holds(field.FieldType));
            else holds = !Unmade(type);
            return Holding[type] = holds;
        }

        static readonly Dictionary<Type, bool> Holding = new Dictionary<Type, bool>();

        // The objects and grids made here, which alone are filled again: another that a field holds is the game's own, and
        // may be anywhere else too
        static readonly ConditionalWeakTable<object, object> Ours = new ConditionalWeakTable<object, object>();

        static T Mine<T>(T made) where T : class
        {
            Ours.Add(made, null);
            return made;
        }

        // The classes of a family, by the number the match's value has of its own, in the field `Tag`
        sealed class Family
        {
            public string Tag;
            public Type[] Classes;
        }

        static readonly Dictionary<Type, Family> Families = new Dictionary<Type, Family>(); // null for a class alone. Of one match: LoseTypes

        static Family FamilyOf(Type type)
        {
            if (Families.TryGetValue(type, out var family)) return family;
            var runner = Runner();
            if (runner == null) return null;
            using var said = runner.Call(Asks.Families);
            foreach (var each in said.Obj as Godot.Collections.Array ?? new Godot.Collections.Array())
            {
                if (!(each.Obj is Godot.Collections.Dictionary one)) continue;
                var classes = new List<Type> { null };
                foreach (var name in one["classes"].Obj as string[] ?? Array.Empty<string>())
                    classes.Add(ClassNamed(type, name) is { IsAbstract: false } found ? found : null);
                if (!classes.Exists(found => found != null)) continue;
                family = new Family { Tag = one["tag"].AsString(), Classes = classes.ToArray() };
                break;
            }
            return Families[type] = family;
        }

        // The class the match names `name`, where one can be a `type`: of the assembly the type is in, or of another. The match has a '.'
        // before one that is inside another, where .NET has a '+'
        static Type ClassNamed(Type type, string name)
        {
            Type of(Assembly assembly)
            {
                string named = name;
                for (int at = name.Length; ;)
                {
                    var found = assembly.GetType(named);
                    if (found != null) return type.IsAssignableFrom(found) ? found : null;
                    if ((at = at > 0 ? named.LastIndexOf('.', at - 1) : -1) < 0) return null;
                    named = named.Substring(0, at) + "+" + named.Substring(at + 1);
                }
            }
            if (of(type.Assembly) is Type near) return near;
            foreach (var assembly in AppDomain.CurrentDomain.GetAssemblies())
                if (assembly != type.Assembly && !assembly.IsDynamic && of(assembly) is Type far) return far;
            return null;
        }

        // Each field of a class and of those above it, by the names the match may have it under
        sealed class ObjectInfo
        {
            public readonly List<(FieldInfo Field, string Name, string CamelName, bool Holds)> Fields = new List<(FieldInfo, string, string, bool)>();

            public ObjectInfo(Type type)
            {
                for (; type != null && type != typeof(object); type = type.BaseType)
                    foreach (var field in type.GetFields(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.DeclaredOnly))
                    {
                        // (an auto-property's is `<Level>k__BackingField`)
                        string name = field.Name[0] == '<' && field.Name.IndexOf('>') is > 1 and var end ? field.Name.Substring(1, end - 1) : field.Name;
                        Fields.Add((field, name, char.ToLowerInvariant(name[0]) + name.Substring(1), PurrGodotBridge.Holds(field.FieldType)));
                    }
            }
        }

        static readonly Dictionary<Type, ObjectInfo> ObjectInfos = new Dictionary<Type, ObjectInfo>();

        // An object of the game's class `type`, or of the one of its family the value says, null for none: `had` filled
        // again where it can be, or a new one
        static object FromObject(Godot.Collections.Dictionary fields, Type type, Presentation presentation, object had)
        {
            var family = FamilyOf(type);
            if (family != null)
            {
                int number = fields.TryGetValue(family.Tag, out var said) ? said.AsInt32() : 0;
                type = number > 0 && number < family.Classes.Length ? family.Classes[number] : null;
            }
            if (type == null || type.IsAbstract) return null;
            var made = had != null && had.GetType() == type && Ours.TryGetValue(had, out _) ? had : Mine(RuntimeHelpers.GetUninitializedObject(type));
            if (!ObjectInfos.TryGetValue(type, out var info)) ObjectInfos[type] = info = new ObjectInfo(type);
            foreach (var (field, name, camel, holds) in info.Fields)
            {
                if (!fields.TryGetValue(name, out var value) && !fields.TryGetValue(camel, out value)) continue;
                object to = FromVariant(value, field.FieldType, presentation, holds ? field.GetValue(made) : null);
                if (to == null ? !field.FieldType.IsValueType : field.FieldType.IsInstanceOfType(to)) field.SetValue(made, to);
            }
            return made;
        }

        // A Queue<T> or a Stack<T>, `had` filled again: a list, and how many of a queue's first are taken already
        static object FromLine(Godot.Collections.Dictionary fields, Type type, Presentation presentation, object had)
        {
            var element = type.GetGenericArguments()[0];
            bool stack = type.GetGenericTypeDefinition() == typeof(Stack<>);
            int from = !stack && fields.TryGetValue("head", out var head) ? Math.Max(0, head.AsInt32()) : 0;
            Array before = null; // In the order the match's list has them, so each object is filled where it was
            if (had is ICollection { Count: > 0 } held && Holds(element))
            {
                before = Array.CreateInstance(element, from + held.Count);
                held.CopyTo(before, from);
                if (stack) Array.Reverse(before);
            }
            var items = Items(fields, element, presentation, before);
            var made = had ?? Activator.CreateInstance(type);
            type.GetMethod("Clear").Invoke(made, null);
            var add = type.GetMethod(stack ? "Push" : "Enqueue");
            for (int i = from; i < items.Length; i++) add.Invoke(made, new[] { items.GetValue(i) });
            return made;
        }

        // A T[,] or a T[,,]: its values row by row in one list, and its lengths
        static object FromGrid(Godot.Collections.Dictionary fields, Type type, Presentation presentation, object had)
        {
            var element = type.GetElementType();
            var grid = had is Array held && Ours.TryGetValue(had, out _) ? held : null;
            var lengths = new int[type.GetArrayRank()];
            long count = 1;
            for (int i = 0; i < lengths.Length; i++)
            {
                lengths[i] = fields.TryGetValue("length" + i, out var length) ? Math.Max(0, length.AsInt32()) : 0;
                count *= lengths[i];
                if (grid != null && grid.GetLength(i) != lengths[i]) grid = null;
            }
            Array before = null;
            if (grid != null && Holds(element))
            {
                before = Array.CreateInstance(element, grid.Length);
                int at = 0;
                foreach (object one in grid) before.SetValue(one, at++);
            }
            var items = Items(fields, element, presentation, before);
            if (count != items.Length) (grid, lengths) = (null, new int[lengths.Length]);
            grid ??= Mine(Array.CreateInstance(element, lengths));
            if (element.IsPrimitive) Buffer.BlockCopy(items, 0, grid, 0, Buffer.ByteLength(grid));
            else
            {
                var place = new int[lengths.Length];
                for (int i = 0; i < grid.Length; i++)
                {
                    grid.SetValue(items.GetValue(i), place);
                    for (int d = place.Length - 1; d >= 0 && ++place[d] == lengths[d]; d--) place[d] = 0;
                }
            }
            return grid;
        }

        static Array Items(Godot.Collections.Dictionary fields, Type element, Presentation presentation, Array before) =>
            (fields.TryGetValue("items", out var items) ? FromVariant(items, element.MakeArrayType(), presentation, before) as Array : null) ?? Array.CreateInstance(element, 0);
    }
}
