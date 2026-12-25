// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
#pragma warning disable UAC0009
#if UNITY_EDITOR || DEVELOPMENT_BUILD || (GODOT && DEBUG)
#pragma warning restore UAC0009
#nullable enable
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Reflection;
#if GODOT
using Godot;
#else
using UnityEngine;
#endif

namespace PurrNet.Cheetah
{
    // Discover once. Resolve the receiver at invocation time so scene changes cannot leave stale objects.
    internal sealed class LocalCommands
    {
        readonly Dictionary<string, MethodInfo?> methods = new Dictionary<string, MethodInfo?>(StringComparer.OrdinalIgnoreCase);
        internal readonly List<string> Signatures = new List<string>();

#if GODOT
        static readonly Type CommandMark = typeof(CommandAttribute), LocalMark = typeof(LocalAttribute), DevMark = typeof(DevAttribute);
#else
        // The API assembly references the runner. The constructor checks that each was found.
        static readonly Type CommandMark = Type.GetType("PurrNet.Cheetah.CommandAttribute, PurrNet.Cheetah.Api")!;
        static readonly Type LocalMark = Type.GetType("PurrNet.Cheetah.LocalAttribute, PurrNet.Cheetah.Api")!;
        static readonly Type DevMark = Type.GetType("PurrNet.Cheetah.DevAttribute, PurrNet.Cheetah.Api")!;
#endif

        internal LocalCommands()
        {
            if (CommandMark == null || LocalMark == null || DevMark == null) return;
#if UNITY_EDITOR
            foreach (var method in UnityEditor.TypeCache.GetMethodsWithAttribute(CommandMark)) Add(method);
#else
            var api = CommandMark.Assembly;
            var apiName = api.GetName().Name;
#pragma warning disable UAC0005
            foreach (var assembly in AppDomain.CurrentDomain.GetAssemblies())
#pragma warning restore UAC0005
            {
                if (assembly.IsDynamic || assembly != api && !Array.Exists(assembly.GetReferencedAssemblies(), r => r.Name == apiName)) continue;
                Type?[] types;
                try { types = assembly.GetTypes(); }
                catch (ReflectionTypeLoadException ex) { types = ex.Types; }
                foreach (var type in types)
                {
                    if (type == null || type.ContainsGenericParameters) continue;
                    foreach (var method in type.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.DeclaredOnly | BindingFlags.Public | BindingFlags.NonPublic))
                        if (method.IsDefined(CommandMark, false)) Add(method);
                }
            }
#endif
            Signatures.Sort(StringComparer.Ordinal);
        }

        void Add(MethodInfo method)
        {
            if (!method.IsDefined(LocalMark, false) || method.ContainsGenericParameters) return;
            var owner = method.DeclaringType;
            if (owner?.FullName == null) return;
            bool dev = method.IsDefined(DevMark, false);
            for (Type? t = owner; t != null && !dev; t = t.DeclaringType) dev = t.IsDefined(DevMark, false);
            if (!dev) return;
            string name = owner.FullName.Replace('+', '.') + "." + method.Name;
            string signature = name;
            foreach (var p in method.GetParameters())
            {
                var kind = Kind(p.ParameterType);
                if (kind == null) return;
                signature += " " + kind + " " + p.Name;
            }
            if (methods.ContainsKey(name)) methods[name] = null;
            else { methods.Add(name, method); Signatures.Add(signature); }
        }

        static string? Kind(Type type)
        {
            if (type.IsEnum) return type.Name + "=" + string.Join(",", Enum.GetNames(type));
            if (type == typeof(string)) return "string";
            if (type == typeof(bool)) return "bool";
            if (type == typeof(byte)) return "byte";
            if (type == typeof(int)) return "int";
            if (type == typeof(long)) return "long";
            if (type == typeof(float)) return "float";
            if (type == typeof(double)) return "double";
            if (type == typeof(Vector2)) return "float2";
            if (type == typeof(Vector3)) return "float3";
            if (type == typeof(Vector4)) return "float4";
#if GODOT
            if (type == typeof(Vector2I)) return "int2";
            if (type == typeof(Vector3I)) return "int3";
            if (type == typeof(Vector4I)) return "int4";
#else
            if (type == typeof(Vector2Int)) return "int2";
            if (type == typeof(Vector3Int)) return "int3";
#endif
            return null;
        }

        static object Value(Type type, string text)
        {
            if (type.IsEnum) return Enum.Parse(type, text);
            var culture = CultureInfo.InvariantCulture;
            if (type.IsPrimitive || type == typeof(string)) return Convert.ChangeType(text, type, culture);
            var parts = text.Split(',');
            float F(int i) => float.Parse(parts[i], culture);
            int I(int i) => int.Parse(parts[i], culture);
            if (type == typeof(Vector2)) return new Vector2(F(0), F(1));
            if (type == typeof(Vector3)) return new Vector3(F(0), F(1), F(2));
            if (type == typeof(Vector4)) return new Vector4(F(0), F(1), F(2), F(3));
#if GODOT
            if (type == typeof(Vector2I)) return new Vector2I(I(0), I(1));
            if (type == typeof(Vector3I)) return new Vector3I(I(0), I(1), I(2));
            return new Vector4I(I(0), I(1), I(2), I(3));
#else
            if (type == typeof(Vector2Int)) return new Vector2Int(I(0), I(1));
            return new Vector3Int(I(0), I(1), I(2));
#endif
        }

        static IEnumerable<object> Receivers(Type type)
        {
#if GODOT
            var nodes = new Stack<Node>();
            nodes.Push(((SceneTree)Engine.GetMainLoop()).Root);
            while (nodes.Count != 0)
            {
                var node = nodes.Pop();
                if (node.IsQueuedForDeletion()) continue;
                if (type.IsInstanceOfType(node)) yield return node;
                foreach (var child in node.GetChildren()) nodes.Push(child);
            }
#else
#if UNITY_6000_5_OR_NEWER
            var objects = UnityEngine.Object.FindObjectsByType(type);
#else
            var objects = UnityEngine.Object.FindObjectsByType(type, FindObjectsSortMode.None);
#endif
            foreach (var obj in objects)
                if (obj is MonoBehaviour behaviour && behaviour.isActiveAndEnabled) yield return obj;
#endif
        }

        internal string Invoke(string request)
        {
            var words = request.Substring(1).Split('\n');
            if (!methods.TryGetValue(words[0], out var method)) return "!Local command unavailable.";
            if (method == null) return "!Overloaded local command. Give each method a distinct name.";
            try
            {
                object? receiver = null;
                if (!method.IsStatic)
                {
                    var owner = method.DeclaringType!; // Add only registers methods with a declaring type.
                    foreach (var instance in Receivers(owner))
                    {
                        if (receiver != null) return "!Several active " + owner.Name + " instances. Use a static command or keep one active.";
                        receiver = instance;
                    }
                    if (receiver == null) return "!No active " + owner.Name + " in this scene.";
                }
                var parameters = method.GetParameters();
                var args = new object[parameters.Length];
                for (int i = 0; i < args.Length; i++) args[i] = Value(parameters[i].ParameterType, words[i + 1]);
                return "+" + (method.Invoke(receiver, args) as string ?? "Ran " + method.Name);
            }
            catch (Exception ex) { return "!" + method.Name + " failed. " + ex.GetBaseException().Message; }
        }
    }
}
#endif
