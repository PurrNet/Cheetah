using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using UnityEngine;
using Object = UnityEngine.Object;

namespace PurrNet.Cheetah.Unity
{
    // What this machine's own code destroyed and the match still has is made again. What a prefab was made for is, by
    // ViewOf. A part of a prefab's instance destroyed alone is here: another of it, from the prefab, where that has it.
    // A scene's own object can't be made again, since Unity keeps no copy of it, and is warned of.
    public sealed unsafe partial class PurrRunner
    {
        // The parts made this frame, still asleep, and whether each wakes
        readonly Dictionary<GameObject, bool> remade = new Dictionary<GameObject, bool>();

        // Whether an object found by a path is another entity's: the next of its name, once one before it was destroyed
        bool Another(Transform found, string path)
        {
            return found.TryGetComponent<PurrEntity>(out var view) && ReferenceEquals(view.runner, this)
                && (view.MadeFrom != null || view.Path != null && view.Path != path);
        }

        // The object at `path` in an instance of a prefab, made again if it was destroyed: with what it is in, if that
        // was too. Null where the prefab has none (another build's)
        Transform PartOf(PurrEntity instance, string path)
        {
            var top = instance.transform;
            var found = FoundIn(top, path);
            if (found != null && !Another(found, path)) return found;
            var prefab = instance.MadeFrom != null ? instance.MadeFrom.transform : null;
            var from = PurrUnityMap.Find(prefab, path);
            if (from == null || path.Length == 0) return null;
            var outer = PurrUnityMap.Outer(path);
            var over = outer.Length > 0 ? PartOf(instance, outer) : top;
            if (over == null) return null;
            found = FoundIn(top, path);
            if (found != null && !Another(found, path)) return found; // It came with what it is in
            var made = Instantiate(from.gameObject, PoolRoot()); // Asleep: nothing of it wakes there
            made.SetActive(false);
            made.name = from.name;
            made.transform.SetParent(over, false);
            made.transform.SetSiblingIndex(from.GetSiblingIndex());
            remade[made] = from.gameObject.activeSelf;
            if (homesIn.TryGetValue(top, out var homes))
            {
                foreach (var pair in PurrUnityMap.Paths(made.transform, null))
                {
                    var at = pair.Key.Length > 0 ? path + "/" + pair.Key : path;
                    if (!homes.TryGetValue(at, out var other) || other == null) homes[at] = pair.Value;
                    else if (other.TryGetComponent<PurrEntity>(out var stray) && stray.Strayed)
                    {
                        // Under another object, and still there: its place in its file is here from now on
                        stray.HomeParent = pair.Value.parent;
                        pair.Value.gameObject.SetActive(false);
                        Destroy(pair.Value.gameObject);
                    }
                }
            }
            Rejoin(top, prefab);
            return made.transform;
        }

        // A scene's own object that this machine's code destroyed, once for each
        void SayLost(PurrEntity lost, int row)
        {
            if (!SourceOf(row, out var asset, out var node) || map.Of(asset) is not { scene: true } a || lost.Path == null) return;
            if (a.Plain(node) >= 0) return; // Unity's side's to destroy: what was in it and is the match's says so itself
            var scene = SceneOf(row, asset);
            if (!scene.IsValid() || !scene.isLoaded) return; // It went with its scene
            Debug.LogWarning($"Purr: something outside the match destroyed \"{lost.Path}\" of {a.path}, which the match still has. " +
                "Nothing shows it on this machine for the rest of this match, as Unity can't make a scene's object again, and the next match " +
                "loads the scene again rather than keep it. Destroy it in simulated code, or hide it with SetActive or its renderer.", this);
        }

        // Once a part of an instance was made again: what in it names an object of the prefab outside it names that one
        // of the instance, and what in the rest of the instance named the last one names this one
        void Rejoin(Transform instance, Transform prefab)
        {
            var paths = new Dictionary<Transform, string>();
            foreach (var pair in PurrUnityMap.Paths(prefab, null)) paths[pair.Value] = pair.Key;
            foreach (var pair in paths)
            {
                var at = FoundIn(instance, pair.Value);
                if (at == null) continue;
                foreach (var theirs in pair.Key.GetComponents<MonoBehaviour>())
                {
                    if (theirs != null && Beside(theirs, pair.Key, at) is { } mine) Rejoin(mine, theirs, theirs.GetType(), instance, paths, 0);
                }
            }
        }

        // The component of `at` that `component` of `of` is: of its class, and as many of that class before it
        static Component Beside(Component component, Transform of, Transform at)
        {
            var type = component.GetType();
            var nth = 0;
            foreach (var one in of.GetComponents(type))
            {
                if (one == component) break;
                if (one != null && one.GetType() == type) nth++;
            }
            foreach (var one in at.GetComponents(type))
            {
                if (one != null && one.GetType() == type && nth-- == 0) return one;
            }
            return null;
        }

        // Every field of `mine` that Unity saves, held to that one of the prefab's
        void Rejoin(object mine, object theirs, Type type, Transform instance, Dictionary<Transform, string> paths, int depth)
        {
            for (; type != null && type != typeof(MonoBehaviour) && type != typeof(object); type = type.BaseType)
            {
                foreach (var field in type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                {
#pragma warning disable SYSLIB0050 // [NonSerialized] is asked for, and nothing is serialized
                    if (field.IsInitOnly || field.IsNotSerialized || !field.IsPublic && !field.IsDefined(typeof(SerializeField), false)) continue;
#pragma warning restore SYSLIB0050
                    if (!Names(field.FieldType)) continue;
                    var had = field.GetValue(mine);
                    var now = Rejoined(had, field.GetValue(theirs), field.FieldType, instance, paths, depth);
                    if (!ReferenceEquals(now, had)) field.SetValue(mine, now);
                }
            }
        }

        // Whether a value of `type` can name an object
        static bool Names(Type type)
        {
            if (type.IsArray) return type.GetArrayRank() == 1 && Names(type.GetElementType());
            if (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(List<>)) return Names(type.GetGenericArguments()[0]);
#pragma warning disable SYSLIB0050 // [Serializable] is asked for, and nothing is serialized
            return typeof(Object).IsAssignableFrom(type) || !type.IsPrimitive && !type.IsEnum && !type.IsPointer && type != typeof(string) && type.IsSerializable;
#pragma warning restore SYSLIB0050
        }

        object Rejoined(object mine, object theirs, Type type, Transform instance, Dictionary<Transform, string> paths, int depth)
        {
            if (mine is null || theirs is null || depth > 7) return mine; // (Unity saves no deeper)
            if (typeof(Object).IsAssignableFrom(type))
            {
                var was = theirs as Object;
                var of = was is GameObject item ? item.transform : was is Component part && part != null ? part.transform : null;
                if (of == null || !paths.TryGetValue(of, out var path)) return mine;
                var now = mine as Object;
                if (now != null && now != was) return mine;
                var at = FoundIn(instance, path);
                if (at == null) return mine;
                if (was is GameObject) return at.gameObject;
                var one = Beside((Component)was, of, at);
                return one != null ? one : mine;
            }
            if (mine is IList list)
            {
                if (theirs is not IList others || others.Count != list.Count) return mine;
                var each = type.IsArray ? type.GetElementType() : type.GetGenericArguments()[0];
                for (var i = 0; i < list.Count; i++)
                {
                    var had = list[i];
                    var now = Rejoined(had, others[i], each, instance, paths, depth + 1);
                    if (!ReferenceEquals(now, had)) list[i] = now;
                }
                return mine;
            }
            if (mine.GetType() != theirs.GetType()) return mine;
            if (!type.IsValueType)
            {
                Rejoin(mine, theirs, mine.GetType(), instance, paths, depth + 1);
                return mine;
            }
            object copy = System.Runtime.CompilerServices.RuntimeHelpers.GetObjectValue(mine);
            Rejoin(copy, theirs, type, instance, paths, depth + 1);
            return copy;
        }
    }
}
