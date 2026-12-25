// What Unity keeps of an object of a class declared inside another, saved in a prefab: the bake refuses a simulated
// class declared so, as Unity gives it no script and saves an object given it from code with `m_Script: {fileID: 0}`.
// 6000.6 writes the class's name beside it (`m_EditorClassIdentifier`), which may let it
// find the class again: the prefab is saved, its text read, and loaded again from its file.

using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using UnityEditor;
using UnityEngine;

namespace Identities.EditorTests
{
    public class NestedClassTests
    {
        public class Holder
        {
            public class Inner : MonoBehaviour
            {
                public int kept = 5;
            }
        }

        const string Path = "Assets/NestedClassMeasured.prefab";

        [TearDown]
        public void Gone() => AssetDatabase.DeleteAsset(Path);

        [Test]
        public void ANestedClassesObjectSavedInAPrefab()
        {
            var made = new GameObject("Nested");
            made.AddComponent<Holder.Inner>().kept = 7;
            PrefabUtility.SaveAsPrefabAsset(made, Path);
            Object.DestroyImmediate(made);
            var text = File.ReadAllText(Path);
            string Line(string key) => Regex.Match(text, $"^  {key}:.*$", RegexOptions.Multiline).Value.Trim();
            var script = Line("m_Script");
            var named = Line("m_EditorClassIdentifier");
            var kept = Line("kept");

            AssetDatabase.ImportAsset(Path, ImportAssetOptions.ForceUpdate);
            var loaded = PrefabUtility.LoadPrefabContents(Path);
            try
            {
                var back = loaded.GetComponent<Holder.Inner>();
                var components = string.Join(", ", loaded.GetComponents<Component>().Select(c => c == null ? "a missing script" : c.GetType().Name));
                Debug.Log($"[measured] a nested class's object in a prefab, Unity {Application.unityVersion}: saved with `{script}`, `{named}`, `{kept}`; " +
                          $"loaded again from its file: {(back != null ? $"an Inner with kept {back.kept}" : "no Inner")} ({components})");
                Assert.AreEqual("m_Script: {fileID: 0}", script, "Unity gives a class inside another no script");
            }
            finally
            {
                PrefabUtility.UnloadPrefabContents(loaded);
            }
        }
    }
}
