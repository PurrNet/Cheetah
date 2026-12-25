// A package's field that is its answer (Box2D.Joint's force and torque: its unity.json's "readBack") is no field of
// Unity's serialization, so no Inspector draws it: the generated component's
// SerializedObject has its authored fields and not those. Found by the attribute, as this project's game has the
// Box2D package's joints and the test's assembly doesn't reference the generated one.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using Object = UnityEngine.Object;

namespace Yard2D.EditorTests
{
    public class ReadBackTests
    {
        [Test]
        public void AReadBackFieldIsNoSerializedProperty()
        {
            var marked = new List<(Type type, FieldInfo field)>();
            foreach (var field in TypeCache.GetFieldsWithAttribute<PurrReadBackAttribute>())
            {
                var type = field.DeclaringType;
                if (type.Assembly.GetName().Name != "PurrNet.Cheetah.Game" || field.IsStatic) continue;
                if (typeof(MonoBehaviour).IsAssignableFrom(type) && !type.IsAbstract) marked.Add((type, field));
            }
            Assert.IsNotEmpty(marked, "the generated package has a component with a [PurrReadBack] field (Box2D.Joint's force and torque)");

            var said = new List<string>();
            foreach (var group in marked.GroupBy(m => m.type))
            {
                var made = new GameObject(group.Key.Name);
                try
                {
                    var component = made.AddComponent(group.Key);
                    var serialized = new SerializedObject(component);
                    var authored = new List<string>();
                    for (var property = serialized.GetIterator(); property.NextVisible(true);)
                        if (property.depth == 0) authored.Add(property.name);
                    said.Add($"{group.Key.FullName}: drawn {string.Join(", ", authored)}");
                    foreach (var (_, field) in group)
                    {
                        Assert.IsNull(serialized.FindProperty(field.Name), $"{group.Key.Name}.{field.Name} is no serialized property, so no Inspector draws it");
                        Assert.IsTrue(field.IsNotSerialized, $"...as it is [NonSerialized]");
                    }
                }
                finally
                {
                    Object.DestroyImmediate(made);
                }
            }
            Debug.Log($"[measured] [PurrReadBack] fields, Unity {Application.unityVersion}: {string.Join("; ", marked.Select(m => $"{m.type.Name}.{m.field.Name}"))} are in no SerializedObject; {string.Join("; ", said)}");
        }
    }
}
