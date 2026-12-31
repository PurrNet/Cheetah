// What Unity's editor runs, with no match

using UnityEngine;

namespace UnityEngine
{
    // (The stand-ins for Unity have neither)
    public sealed class ContextMenu : System.Attribute { public ContextMenu(string name) { } }
}

namespace UnityEditor
{
    public class Editor { }
}

public class CrateEditor : UnityEditor.Editor
{
    public Crate target;
    public void OnInspectorGUI() => target.transform.position = Vector3.zero;
}
