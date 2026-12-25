using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
#if UNITY_6000_4_OR_NEWER
using Id = UnityEngine.EntityId; // Unity 6.4 names an object by its EntityId, and 6.6 refuses its instance ID
#else
using Id = System.Int32;
#endif

namespace PurrNet.Cheetah.Editor
{
    // A component's own title bar, the same in Edit and Play, and a dot in the Hierarchy in Edit. The Hierarchy only
    // asks for cached hints, worked out between frames. An inspected object's is worked out as its header is first
    // drawn, so its marks never appear a moment after it.
    [InitializeOnLoad]
    static class PurrObjectHintsGUI
    {
        static readonly Dictionary<Id, PurrObjectHint> worked = new Dictionary<Id, PurrObjectHint>();
        static readonly HashSet<Id> wanted = new HashSet<Id>();
        static readonly List<Id> taking = new List<Id>();
        static int serial = -1;
        static double lookedAt;
        static UnityEditor.Editor shownIn;
        static GUIStyle badgeStyle;
        static bool triedHeader;
        static bool loaded;
        static bool dirty = true;
        static int forgotten; // How many times: an inspected object's hint older than the last is worked out again as it's drawn
        static readonly GUIContent Included = new GUIContent("S", "Included in the simulation");
        static readonly GUIContent SkippedContent = new GUIContent("S", "Not included in the simulation");

        static PurrObjectHintsGUI()
        {
            if (AssetDatabase.IsAssetImportWorkerProcess() || Application.isBatchMode) return;
            UnityEditor.Editor.finishedDefaultHeaderGUI += Header;
#if UNITY_6000_4_OR_NEWER
            EditorApplication.hierarchyWindowItemByEntityIdOnGUI += Row;
#else
            EditorApplication.hierarchyWindowItemOnGUI += Row;
#endif
            EditorApplication.update += Update;
            EditorApplication.hierarchyChanged += Forget;
            Undo.undoRedoPerformed += Forget;
            EditorApplication.playModeStateChanged += _ => Forget();
            ObjectChangeEvents.changesPublished += ObjectsChanged;
            EditorApplication.delayCall += () =>
            {
                if (On) Load();
            };
        }

        static void Load()
        {
            loaded = true;
            PurrObjectHints.Load();
        }

        static bool On => PurrSettings.instance.hintInInspector || PurrSettings.instance.hintInHierarchy;

        // A moving Transform doesn't change which components participate. Structural changes still matter in Play.
        static void ObjectsChanged(ref ObjectChangeEventStream changes)
        {
            for (var i = 0; i < changes.length; i++)
            {
                if (Application.isPlaying && changes.GetEventType(i) == ObjectChangeKind.ChangeGameObjectOrComponentProperties) continue;
                Forget();
                return;
            }
        }

        // Keep the previous marks until Update can replace them. Unity can repaint between invalidation and Update.
        internal static void Forget()
        {
            dirty = true;
            forgotten++;
        }

        /// <summary>Draws the windows the hints show in again: a switch was turned.</summary>
        internal static void Changed()
        {
            Forget();
            if (On) PurrObjectHints.Load();
            EditorApplication.RepaintHierarchyWindow();
            UnityEditorInternal.InternalEditorUtility.RepaintAllViews();
        }

        static void Update()
        {
            if (!On || (Application.isPlaying && !PurrSettings.instance.hintInInspector)) return;
            // What purr answered in the background, and a record a build wrote, looked at once a second
            var changed = PurrObjectHints.Poll();
            if (EditorApplication.timeSinceStartup - lookedAt > 1)
            {
                lookedAt = EditorApplication.timeSinceStartup;
                PurrObjectHints.Follow();
            }
            if (changed || serial != PurrObjectHints.Serial)
            {
                if (serial != PurrObjectHints.Serial && PurrObjectHints.RecordKnown) PurrObjectHints.Load(); // Another purr, after a build
                serial = PurrObjectHints.Serial;
                dirty = true;
            }
            bool repaintHierarchy = dirty && !Application.isPlaying;
            if (dirty)
            {
                dirty = false;
                worked.Clear();
                if (PurrSettings.instance.hintInInspector)
                {
                    var go = shownIn != null ? shownIn.target as GameObject : Selection.activeGameObject;
                    if (go != null) wanted.Add(IdOf(go));
                }
            }
            if (repaintHierarchy) EditorApplication.RepaintHierarchyWindow();
            if (wanted.Count == 0) return;
            taking.Clear();
            taking.AddRange(wanted);
            wanted.Clear();
            var any = false;
            foreach (var id in taking)
            {
#if UNITY_6000_3_OR_NEWER // 6.3 made InstanceIDToObject obsolete; its instance ID is an EntityId there
                var go = EditorUtility.EntityIdToObject(id) as GameObject;
#else
                var go = EditorUtility.InstanceIDToObject(id) as GameObject;
#endif
                if (go == null) continue;
                worked[id] = Made(go);
                any = true;
            }
            if (!any) return;
            if (!repaintHierarchy && !Application.isPlaying) EditorApplication.RepaintHierarchyWindow();
            if (shownIn != null) shownIn.Repaint();
        }

        // What is drawn of a hint, made with it
        internal static PurrObjectHint Made(GameObject go)
        {
            var hint = PurrObjectHints.Of(go);
            hint.madeAt = forgotten;
            if (!hint.shown) return hint;
            if (!Application.IsPlaying(go)) hint.markContent = new GUIContent("", hint.tooltip);
            return hint;
        }

        // The hint of the object `id` if it was worked out, else null, and it is wanted
        static PurrObjectHint Find(Id id)
        {
            if (worked.TryGetValue(id, out var hint)) return hint;
            wanted.Add(id);
            return null;
        }

        // ...or worked out now, for the object an Inspector draws: the first time, and after a change
        internal static PurrObjectHint Inspected(GameObject go)
        {
            var id = IdOf(go);
            if (worked.TryGetValue(id, out var hint) && hint.madeAt == forgotten) return hint;
            if (!loaded) Load();
            return worked[id] = Made(go);
        }

        static Color Amber => EditorGUIUtility.isProSkin ? new Color(1f, 0.71f, 0.28f) : new Color(0.72f, 0.42f, 0f);
        static Color Marked => EditorGUIUtility.isProSkin ? new Color(0.45f, 0.68f, 0.95f) : new Color(0.16f, 0.42f, 0.75f);
        static Color Skipped => EditorGUIUtility.isProSkin ? new Color(0.63f, 0.63f, 0.63f) : new Color(0.4f, 0.4f, 0.4f);

        // finishedDefaultHeaderGUI is the GameObject header, never an individual component. Unity 6 builds its
        // internal list of title bar items (help, presets, ...) lazily. Take the first slot next to the menu so the
        // marks line up even where there's no Help icon. Leave the Inspector alone if the API changes.
        static void Header(UnityEditor.Editor editor)
        {
            if (!PurrSettings.instance.hintInInspector || !(editor.target is GameObject go)) return;
            shownIn = editor;
            if (!triedHeader) InstallHeaderItem(go);
            Inspected(go);
        }

        static readonly FieldInfo HeaderItems = typeof(EditorGUIUtility).GetField("s_EditorHeaderItemsMethods", BindingFlags.Static | BindingFlags.NonPublic);

        static readonly MethodInfo DrawHeaderItems = typeof(EditorGUIUtility).GetMethod("DrawEditorHeaderItems", BindingFlags.Static | BindingFlags.NonPublic,
            null, new[] { typeof(Rect), typeof(Object[]), typeof(float) }, null);

        // Unity makes the list as the first component's title bar is drawn after each domain reload, which entering Play
        // is. Have it made as the object's header is laid out, before any component's, so no title bar is drawn
        // without the mark. With that call gone from a later Unity, the mark comes with the second drawing.
        internal static bool InstallHeaderItem(GameObject go)
        {
            if (HeaderItems == null) return false;
            if (HeaderItems.GetValue(null) == null)
            {
                if (DrawHeaderItems == null || Event.current?.type != EventType.Layout) return false;
                try
                {
                    DrawHeaderItems.Invoke(null, new object[] { new Rect(), new Object[] { go.transform }, 0f });
                }
                catch (TargetInvocationException)
                {
                    // An item's own, with the list made by then: the title bar that draws it reports it
                }
            }
            if (!(HeaderItems.GetValue(null) is IList items)) return false;
            triedHeader = true;
            var types = HeaderItems.FieldType.GetGenericArguments();
            if (types.Length != 1 || !typeof(System.MulticastDelegate).IsAssignableFrom(types[0]) || items.IsReadOnly || items.IsFixedSize) return false;
            var draw = System.Delegate.CreateDelegate(types[0], Mark, false);
            if (draw == null) return false;
            if (!items.Contains(draw)) items.Insert(0, draw);
            return true;
        }

        static readonly MethodInfo Mark = typeof(PurrObjectHintsGUI).GetMethod(nameof(ComponentHeader), BindingFlags.Static | BindingFlags.NonPublic);

        // How many times the mark is among Unity's title bar items, and how many others are (the tests)
        internal static int Installed(out int others)
        {
            var marks = others = 0;
            if (!(HeaderItems?.GetValue(null) is IList items)) return 0;
            foreach (System.Delegate item in items)
            {
                if (item.Method == Mark) marks++;
                else others++;
            }
            return marks;
        }

        internal static PurrHintRow Badge(PurrObjectHint hint, Component component)
        {
            if (hint == null || !hint.shown || hint.entityAmber) return null;
            // Index only objects opened in an Inspector. A build note takes precedence over the kind's usual hint.
            if (hint.badges == null)
            {
                hint.badges = new Dictionary<Component, PurrHintRow>();
                foreach (var row in hint.rows)
                {
                    if (row.source == null || row.word == PurrHintWord.Unity) continue;
                    if (row.word == PurrHintWord.NotTaken || !hint.badges.ContainsKey(row.source)) hint.badges[row.source] = row;
                }
            }
            // What the component is to the simulation, and not whether a match shows it this moment: a mark that went
            // while Play starts, stops or waits for a match would only distract
            return hint.badges.TryGetValue(component, out var found) ? found : null;
        }

        internal static GUIContent BadgeContent(PurrHintRow row) => row.word == PurrHintWord.NotTaken ? SkippedContent : Included;

        static Id IdOf(GameObject go)
        {
#if UNITY_6000_4_OR_NEWER
            return go.GetEntityId();
#else
            return go.GetInstanceID();
#endif
        }

        static bool ComponentHeader(Rect rect, Object[] targets)
        {
            if (!PurrSettings.instance.hintInInspector || targets.Length != 1 || !(targets[0] is Component component) || component == null) return false;
            var row = Badge(Inspected(component.gameObject), component);
            if (row == null) return false;
            if (Event.current.type != EventType.Repaint) return true;
            badgeStyle ??= new GUIStyle(EditorStyles.miniBoldLabel)
            {
                alignment = TextAnchor.MiddleCenter, padding = new RectOffset(), fixedHeight = 0,
                normal = { textColor = EditorGUIUtility.isProSkin ? new Color(0.1f, 0.12f, 0.15f) : Color.white }
            };
            var box = new Rect(Mathf.Round(rect.center.x - 7), Mathf.Round(rect.center.y - 7), 14, 14);
            var tint = row.word == PurrHintWord.NotTaken ? Skipped : Marked;
            EditorGUI.DrawRect(new Rect(box.x + 1, box.y, 12, 14), tint);
            EditorGUI.DrawRect(new Rect(box.x, box.y + 1, 14, 12), tint);
            GUI.Label(box, BadgeContent(row), badgeStyle);
            return true;
        }

        static void Row(Id id, Rect rect)
        {
            if (!PurrSettings.instance.hintInHierarchy || EditorApplication.isPlayingOrWillChangePlaymode) return;
            var hint = Find(id);
            if (hint == null || !hint.marked || hint.markContent == null) return;
            // A dot at the right of the row, short of where Unity draws a prefab instance's arrow
            var dot = new Rect(rect.xMax - 22, rect.y + (rect.height - 6) * 0.5f, 6, 6);
            EditorGUI.DrawRect(dot, hint.notTaken ? Amber : Marked);
            GUI.Label(new Rect(dot.x - 3, rect.y, 12, rect.height), hint.markContent, GUIStyle.none);
        }
    }
}
