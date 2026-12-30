// What purr's C# nodes of a project's .purr components are made of (res://purr.generated/Duel/DuelPlayer.cs): what each is in
// the match, and what the Inspector sets of a field that Godot has no [Export] for in C#.
using System;
using System.ComponentModel;
using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>The node class of a component that a .purr file declares, by its name there. Cheetah writes these.</summary>
    [AttributeUsage(AttributeTargets.Class, Inherited = false), EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class PurrNodeAttribute : Attribute
    {
        public string Component { get; }
        public PurrNodeAttribute(string component) => Component = component;
    }

    /// <summary>A command that a .purr file declares, by its name there, as a method of the component it is for. Cheetah writes these.</summary>
    [AttributeUsage(AttributeTargets.Method), EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class PurrCommandAttribute : Attribute
    {
        public string Command { get; }
        public PurrCommandAttribute(string command) => Command = command;
    }

    /// <summary>What the Inspector set, as a .purr component has it.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static class PurrInspector
    {
        /// <summary>One of Godot's own collections, in the component's.</summary>
        public static T Taken<T>(Variant set) => (T)PurrGodotBridge.FromVariant(set, typeof(T));
    }
}
