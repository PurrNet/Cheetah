using System;
using System.Globalization;
using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // A model's objects as purr reads a prefab's: a scene or prefab
    // that instances an FBX (or another model file Unity imports) and adds something to it, a PurrAnimator, a simulated
    // class or a collider, names the model's GameObjects and Transforms by the IDs Unity's import gave them, which purr
    // can't read in the model's own file. A build lists each such model (Library/Purr/meshes/wanted.txt, a line `<guid> 0
    // model`), and this writes its objects as Library/Purr/models/<guid>.prefab: each GameObject's name, tag, layer and
    // whether it's active, and each Transform's place, rotation, scale and children, under their IDs, in the text Unity
    // writes a prefab in; beside it a .txt whose first line is what it was exported from (the model's dependency hash,
    // which its import settings are part of). purr reads it in the model's place. Nothing is said when it's written.
    static class PurrModels
    {
        const uint Version = 1;

        static string Folder => Path.Combine(PurrLibrary.BuildFolder, "models");

        /// <summary>Writes the model's objects where the export is missing or older than the model; whether it wrote.</summary>
        internal static bool Export(string guid)
        {
            var path = AssetDatabase.GUIDToAssetPath(guid);
            if (string.IsNullOrEmpty(path)) return false; // Not in the project: purr says so at the instance
            var file = Path.Combine(Folder, guid + ".prefab");
            var beside = Path.Combine(Folder, guid + ".txt");
            var from = $"PURRMODEL {Version} {AssetDatabase.GetAssetDependencyHash(path)}";
            try
            {
                if (File.Exists(file) && File.Exists(beside) && File.ReadAllText(beside).Split('\n')[0] == from) return false;
            }
            catch (IOException)
            {
            }
            var root = AssetDatabase.LoadAssetAtPath<GameObject>(path);
            if (root == null)
            {
                Debug.LogWarning($"purr: can't read the model {path}, so objects added to its instances are missing from the match. " +
                                 "Reimport the model, or unpack its instances (Prefab > Unpack Completely).");
                return false;
            }
            var text = new StringBuilder("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n");
            Write(root.transform, 0, text);
            Directory.CreateDirectory(Folder);
            File.WriteAllText(file + ".tmp", text.ToString());
            File.Copy(file + ".tmp", file, true);
            File.Delete(file + ".tmp");
            File.WriteAllText(beside, from + "\n" + path + "\n");
            return true;
        }

        static long Id(UnityEngine.Object o) => AssetDatabase.TryGetGUIDAndLocalFileIdentifier(o, out string _, out long id) ? id : 0;

        static string Num(float f) => f.ToString("R", CultureInfo.InvariantCulture);

        // A name as Unity writes one: plain, or single-quoted where YAML would read it as something else
        static string Text(string s)
        {
            var plain = s.Length > 0 && s.Trim() == s && s.IndexOfAny(":#{}[],&*!|>'\"%@`".ToCharArray()) < 0 && s != "~" && s != "null";
            return plain ? s : "'" + s.Replace("'", "''") + "'";
        }

        static void Write(Transform t, long father, StringBuilder o)
        {
            var go = t.gameObject;
            long g = Id(go), id = Id(t);
            o.Append("--- !u!1 &").Append(g).Append("\nGameObject:\n  m_Component:\n  - component: {fileID: ").Append(id).Append("}\n")
                .Append("  m_Layer: ").Append(go.layer).Append("\n  m_Name: ").Append(Text(go.name)).Append("\n  m_TagString: ").Append(Text(go.tag))
                .Append("\n  m_IsActive: ").Append(go.activeSelf ? 1 : 0).Append('\n');
            var p = t.localPosition;
            var r = t.localRotation;
            var s = t.localScale;
            o.Append("--- !u!4 &").Append(id).Append("\nTransform:\n  m_GameObject: {fileID: ").Append(g).Append("}\n")
                .Append("  m_LocalRotation: {x: ").Append(Num(r.x)).Append(", y: ").Append(Num(r.y)).Append(", z: ").Append(Num(r.z)).Append(", w: ").Append(Num(r.w)).Append("}\n")
                .Append("  m_LocalPosition: {x: ").Append(Num(p.x)).Append(", y: ").Append(Num(p.y)).Append(", z: ").Append(Num(p.z)).Append("}\n")
                .Append("  m_LocalScale: {x: ").Append(Num(s.x)).Append(", y: ").Append(Num(s.y)).Append(", z: ").Append(Num(s.z)).Append("}\n")
                .Append("  m_Children:");
            if (t.childCount == 0) o.Append(" []");
            o.Append('\n');
            for (var i = 0; i < t.childCount; i++) o.Append("  - {fileID: ").Append(Id(t.GetChild(i))).Append("}\n");
            o.Append("  m_Father: {fileID: ").Append(father).Append("}\n");
            for (var i = 0; i < t.childCount; i++) Write(t.GetChild(i), id, o);
        }
    }
}
