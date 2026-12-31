// The game's own Resources: the match has one as the number of its row in the build, and plain code is given the project's own
// (runtime/resources_shown.gd, which loads each as it's first shown).
using System;
using System.Collections.Generic;
using Godot;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        static readonly Dictionary<(Type Type, int Number), Resource> ResourceOf = new Dictionary<(Type Type, int Number), Resource>();

        // A Resource class of the game's, and none of Godot's own
        static bool IsRow(Type type) => typeof(Resource).IsAssignableFrom(type) && type.Assembly != typeof(Resource).Assembly;

        // The class whose rows the match numbers: a class that extends another of the game's has that one's
        static Type RowsOf(Type type)
        {
            while (IsRow(type.BaseType)) type = type.BaseType;
            return type;
        }

        static Resource Row(Type type, int number)
        {
            if (number == 0) return null;
            var its = RowIn(RowsOf(type), number);
            return type.IsInstanceOfType(its) ? its : null;
        }

        static Resource RowIn(Type type, int number)
        {
            if (ResourceOf.TryGetValue((type, number), out var known) && GodotObject.IsInstanceValid(known)) return known;
            var runner = Runner();
            if (runner == null) return null;
            using var said = runner.Call("_resource_of", QualifiedName(type), number);
            var made = said.AsGodotObject() as Resource;
            if (made != null) ResourceOf[(type, number)] = made;
            return made;
        }

        // Another build of the game has other rows
        internal static void LoseResources() => ResourceOf.Clear();
    }
}
