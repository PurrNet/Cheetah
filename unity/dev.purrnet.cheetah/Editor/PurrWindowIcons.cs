using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The title of a window of the package's, with the picture its tab shows: Editor/Icons/<the window's class>.png,
    // drawn from tools/icons. A menu entry of Unity's has no picture. Each
    // window sets it as it is enabled, so one a layout brings back has it too.
    static class PurrWindowIcons
    {
        internal static GUIContent Title<T>(string text, string tooltip) where T : EditorWindow
        {
            var icon = AssetDatabase.LoadAssetAtPath<Texture2D>("Packages/dev.purrnet.cheetah/Editor/Icons/" + typeof(T).Name + ".png");
            return new GUIContent(text, icon, tooltip);
        }
    }
}
