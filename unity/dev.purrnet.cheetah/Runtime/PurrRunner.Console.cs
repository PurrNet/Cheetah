// Match the native command exports and [Dev] stripping. A runtime check would ship the console in release builds.
// Unity 7 has the Label, Button, TextField and ScrollView in a module of their own (UIElementsControls): a project
// without it has no console.
#pragma warning disable UAC0009
#if (UNITY_EDITOR || DEVELOPMENT_BUILD || (UNITY_7000_0_OR_NEWER && DEBUG)) && (!UNITY_7000_0_OR_NEWER || PURR_UI_CONTROLS)
#pragma warning restore UAC0009
using UnityEngine;
using UnityEngine.UIElements;
using Cursor = UnityEngine.Cursor;

namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        UIDocument consoleDocument;
        PanelSettings consolePanel;
        Label consoleHint;
        ScrollView consoleScroll, consoleHints;
        int consoleLogLength;
        Font consoleFont = null;
        Texture2D consoleShadow;
        TextField consoleField;
        VisualElement consoleBox;
        Label consoleNotice;
        IVisualElementScheduledItem hideNotice;
        int boundKeys;
        static readonly int FirstFunctionKey = System.Array.IndexOf(PurrInputReader.Keys, "f1");
        static string BindingsKey => "Cheetah.Console.v1." + Application.identifier + "." + Application.productName;
        bool consoleOpen;
        int closedFrame = -1;
        KeyCode consoleKey; // What the program was last told opens the console
        int consoleKeyAt = -1; // Its place in PurrInputReader.Keys, -1 for none
        bool consoleOpening; // The press that opened the console isn't let go yet: what it types isn't for the field
        CursorLockMode previousLock;
        bool previousCursor;

        LocalCommands localCommands;

        string ConsoleLine(string line, uint mode)
        {
            if (localCommands == null && mode < 9)
            {
                localCommands = new LocalCommands();
                library.ConsoleLine(embed, "", 12);
                foreach (var signature in localCommands.Signatures)
                {
                    string error = library.ConsoleLine(embed, signature, 11);
                    if (error.Length != 0) Debug.LogError(signature + "  " + error);
                }
            }
            string result = library.ConsoleLine(embed, line, mode);
            if ((mode != 0 && mode != 6 && mode != 8) || !result.StartsWith("~", System.StringComparison.Ordinal)) return result;
            result = localCommands.Invoke(result);
            if (mode == 6 && result[0] == '+') library.ConsoleLine(embed, line, 13);
            return mode == 6 ? result : result.Substring(1);
        }

        // From Project Settings, or as the development build was made with
        static KeyCode ConsoleKeySet => FindConsoleKey != null ? FindConsoleKey() : PurrBuilt.ConsoleKey;

        // A key the console types or edits with only opens it, and Esc closes it then
        static bool ClosesConsole(KeyCode key) =>
            key is KeyCode.BackQuote or KeyCode.Insert or KeyCode.PageUp or KeyCode.PageDown or >= KeyCode.F1 and <= KeyCode.F12;

        void TakeConsoleKey()
        {
            consoleKey = ConsoleKeySet;
            consoleKeyAt = System.Array.IndexOf(PurrInputReader.KeyCodes, consoleKey);
            if (consoleKeyAt < 0 && consoleKey != KeyCode.None)
                Debug.LogError($"Cheetah's console can't open with {consoleKey}, which isn't one of the keyboard's keys it reads. Pick another Console key in Project Settings > PurrNet Cheetah > Debugging.", this);
            consoleOpening = false;
            ConsoleLine(consoleKey.ToString(), 14); // It takes no shortcut
        }

        void LoadShortcuts()
        {
            localCommands = null;
            TakeConsoleKey();
            string saved = PlayerPrefs.GetString(BindingsKey, "");
            if (saved.Length != 0) ConsoleLine(saved, 10);
            IndexShortcuts(saved);
        }

        void IndexShortcuts(string saved)
        {
            boundKeys = 0;
            if (saved.Length == 0) return;
            foreach (string line in saved.Split('\n'))
            {
                int space = line.IndexOf(' ');
                if (space > 1 && line[0] == 'F' && int.TryParse(line.Substring(1, space - 1), out int key) && key >= 1 && key <= 12)
                    boundKeys |= 1 << (key - 1);
            }
        }

        void ConsoleShortcuts(ref PurrEmbedInput devices)
        {
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
            var keyboard = UnityEngine.InputSystem.Keyboard.current;
            if (keyboard == null || keyboard.shiftKey.isPressed || keyboard.ctrlKey.isPressed || keyboard.altKey.isPressed ||
                keyboard.leftMetaKey.isPressed || keyboard.rightMetaKey.isPressed) return;
#elif ENABLE_LEGACY_INPUT_MANAGER
            if (Input.GetKey(KeyCode.LeftShift) || Input.GetKey(KeyCode.RightShift) || Input.GetKey(KeyCode.LeftControl) ||
                Input.GetKey(KeyCode.RightControl) || Input.GetKey(KeyCode.LeftAlt) || Input.GetKey(KeyCode.RightAlt) ||
                Input.GetKey(KeyCode.LeftCommand) || Input.GetKey(KeyCode.RightCommand)) return;
#endif
            for (int i = 0; i < 12; ++i)
            {
                if ((boundKeys & (1 << i)) == 0) continue;
                int bit = FirstFunctionKey + i;
                devices.keys[bit >> 3] &= (byte)~(1 << (bit & 7));
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
                if (keyboard[UnityEngine.InputSystem.Key.F1 + i].wasPressedThisFrame) ConsoleShortcut(i);
#elif ENABLE_LEGACY_INPUT_MANAGER
                if (Input.GetKeyDown(KeyCode.F1 + i)) ConsoleShortcut(i);
#endif
            }
        }

        void ConsoleShortcut(int index)
        {
            string key = "F" + (index + 1);
            string reply = ConsoleLine(key, 8);
            if (reply.Length == 0) return;
            CreateConsole();
            ConsoleAppend(key, reply);
            consoleNotice.text = key + "   " + reply.Split('\n')[0];
            consoleNotice.style.display = DisplayStyle.Flex;
            hideNotice?.Pause();
            hideNotice = consoleNotice.schedule.Execute(() => consoleNotice.style.display = DisplayStyle.None).StartingIn(2600);
        }

        bool ConsoleCapturesInput()
        {
            if (consoleKey != ConsoleKeySet) TakeConsoleKey(); // Changed during Play
            if (consoleOpening) consoleOpening = PurrInputReader.IsHeld(consoleKeyAt);
            if (consoleKeyAt >= 0 && PurrInputReader.WentDown(consoleKeyAt) && closedFrame != Time.frameCount)
            {
                if (!consoleOpen)
                {
                    OpenConsole();
                    consoleOpening = true;
                }
                else if (ClosesConsole(consoleKey)) CloseConsole();
            }
            return consoleOpen || closedFrame == Time.frameCount;
        }

        static Label ConsoleLabel(string text, string style)
        {
            var label = new Label(text) { enableRichText = false };
            label.AddToClassList(style);
            return label;
        }

        static VisualElement ConsoleElement(string style)
        {
            var element = new VisualElement();
            element.AddToClassList(style);
            return element;
        }

        // A nine-slice keeps the same soft edge as the panel grows, without a blur pass.
        VisualElement ConsoleShadow()
        {
            const int slice = 38, size = 2 * slice + 1;
            var shadow = ConsoleElement("console-shadow");
            shadow.pickingMode = PickingMode.Ignore;
            consoleShadow = new Texture2D(size, size, TextureFormat.RGBA32, false) { wrapMode = TextureWrapMode.Clamp };
            var pixels = new Color32[size * size];
            float Fade(int i) => Mathf.SmoothStep(1, 0, Mathf.Abs(i - slice) / (float)slice);
            for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                pixels[y * size + x] = new Color32(0, 0, 0, (byte)(102 * Fade(x) * Fade(y)));
            consoleShadow.SetPixels32(pixels);
            consoleShadow.Apply(false, true);
            shadow.style.backgroundImage = consoleShadow;
            shadow.style.unitySliceLeft = shadow.style.unitySliceRight = slice;
            shadow.style.unitySliceTop = shadow.style.unitySliceBottom = slice;
            shadow.style.unitySliceScale = 2;
            return shadow;
        }

        void CreateConsole()
        {
            if (consoleDocument) return;
            consolePanel = Instantiate(PurrBuilt.ConsolePanel);
            var go = new GameObject("Cheetah dev console") { hideFlags = HideFlags.DontSave };
            go.SetActive(false);
            go.transform.SetParent(transform, false);
            consoleDocument = go.AddComponent<UIDocument>();
            consoleDocument.panelSettings = consolePanel;
            go.SetActive(true);
            var root = consoleDocument.rootVisualElement;
            root.styleSheets.Add(PurrBuilt.ConsoleStyle);
            root.pickingMode = PickingMode.Ignore;
#if UNITY_EDITOR || UNITY_STANDALONE
            // Linux TextCore can fail to open even families returned by GetOSInstalledFontNames.
            if (!Application.isBatchMode && Application.platform != RuntimePlatform.LinuxEditor &&
                Application.platform != RuntimePlatform.LinuxPlayer)
            {
                var installed = Font.GetOSInstalledFontNames();
                foreach (var family in new[] { "Consolas", "Menlo", "DejaVu Sans Mono", "Liberation Mono", "Courier New" })
                {
                    if (System.Array.IndexOf(installed, family) < 0) continue;
                    consoleFont = Font.CreateDynamicFontFromOSFont(family, 14);
                    if (consoleFont) break;
                }
            }
#endif
            if (consoleFont) root.style.unityFontDefinition = FontDefinition.FromFont(consoleFont);
#if UNITY_6000_0_OR_NEWER // (2022.3 draws no text in it where the machine has no Arial: there it's the theme's own font)
            else root.style.unityFontDefinition = FontDefinition.FromFont(Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf"));
#endif
            consoleNotice = ConsoleLabel("", "console-notice");
            consoleNotice.pickingMode = PickingMode.Ignore;
            consoleNotice.style.display = DisplayStyle.None;
            root.Add(consoleNotice);

            consoleBox = ConsoleElement("console-frame");
            consoleBox.style.display = DisplayStyle.None;
            root.Add(consoleBox);
            consoleBox.Add(ConsoleShadow());
            var panel = ConsoleElement("console-panel");
            consoleBox.Add(panel);
            var header = ConsoleElement("console-header");
            header.Add(ConsoleLabel("CHEETAH", "console-accent"));
            header.Add(ConsoleLabel("DEV CONSOLE", "console-title"));
            var close = new Button(CloseConsole) { text = "×", tooltip = "Close console", focusable = false };
            close.AddToClassList("console-close");
            header.Add(close);
            panel.Add(header);

            consoleLogLength = 0;
            consoleScroll = new ScrollView();
            consoleScroll.AddToClassList("console-log");
            panel.Add(consoleScroll);
            var prompt = ConsoleElement("console-prompt");
            prompt.Add(ConsoleLabel(">", "console-accent"));
            consoleField = new TextField();
#if UNITY_6000_0_OR_NEWER // (Unity 2022.3's fields have no placeholder)
            consoleField.textEdition.placeholder = "Enter a command";
            consoleField.textEdition.hidePlaceholderOnFocus = false;
#endif
            consoleField.AddToClassList("console-field");
            consoleField.RegisterValueChangedCallback(_ => ConsoleSuggest());
            consoleField.RegisterCallback<KeyUpEvent>(_ => ConsoleCaretHint());
            consoleField.RegisterCallback<PointerUpEvent>(_ => ConsoleCaretHint());
            consoleField.RegisterCallback<KeyDownEvent>(ConsoleKey, TrickleDown.TrickleDown);
            consoleField.RegisterCallback<FocusInEvent>(_ => prompt.AddToClassList("console-focused"));
            consoleField.RegisterCallback<FocusOutEvent>(_ => prompt.RemoveFromClassList("console-focused"));
            prompt.RegisterCallback<ClickEvent>(_ => consoleField.Focus());
            prompt.Add(consoleField);
            panel.Add(prompt);

            consoleHints = new ScrollView();
            consoleHints.AddToClassList("console-hints");
            consoleHint = ConsoleLabel("", "console-text");
            consoleHints.Add(consoleHint);
            panel.Add(consoleHints);
            var footer = ConsoleElement("console-footer");
            void Shortcut(string keys, string action)
            {
                var item = ConsoleElement("console-shortcut");
                item.Add(ConsoleLabel(keys, "console-keys"));
                item.Add(ConsoleLabel(action, "console-action"));
                footer.Add(item);
            }
            Shortcut("Tab / Shift Tab", "cycle");
            Shortcut("↑ ↓", "history");
            Shortcut("Ctrl L", "clear");
            Shortcut("Esc", "close");
            panel.Add(footer);

            // Match the web panel's viewport limits in UI Toolkit's scaled coordinates.
            void Fit(float height)
            {
                consoleBox.style.maxHeight = Mathf.Max(0, height - 24);
                consoleScroll.style.maxHeight = height * 0.36f;
                consoleHints.style.maxHeight = height * 0.18f;
            }
            root.RegisterCallback<GeometryChangedEvent>(evt => Fit(evt.newRect.height));
            Fit(root.layout.height > 0 ? root.layout.height : Screen.height);
        }

        void OpenConsole()
        {
            CreateConsole();
            ConsoleLine("", 7);
            consoleNotice.style.display = DisplayStyle.None;
            previousLock = Cursor.lockState;
            previousCursor = Cursor.visible;
            Cursor.lockState = CursorLockMode.None;
            Cursor.visible = true;
            consoleOpen = true;
            consoleBox.style.display = DisplayStyle.Flex;
            ConsoleSuggest();
            consoleField.Focus();
        }

        void ConsoleSuggest(string prefix = null)
        {
            prefix ??= consoleField.value;
            consoleHints.scrollOffset = Vector2.zero;
            consoleHint.text = string.IsNullOrEmpty(prefix) ? "Type help for commands or calc to evaluate an expression." : ConsoleLine(prefix, 1);
        }

        void ConsoleCaretHint()
        {
            int at = Mathf.Clamp(consoleField.cursorIndex, 0, consoleField.value.Length);
            if (at < consoleField.value.Length) ConsoleSuggest(consoleField.value.Substring(0, at));
            else ConsoleSuggest();
        }

        void ConsoleAppend(string line, string reply, bool error = false)
        {
            var row = ConsoleElement("console-entry");
            var command = ConsoleLabel("> " + line, "console-command");
            var answer = ConsoleLabel(reply, "console-text");
            if (error) answer.AddToClassList("console-error");
            command.selection.isSelectable = answer.selection.isSelectable = true;
            row.Add(command);
            row.Add(answer);
            consoleScroll.Add(row);
            consoleLogLength += command.text.Length + reply.Length;
            while (consoleScroll.childCount > 64 || (consoleScroll.childCount > 1 && consoleLogLength > 32768))
            {
                var oldest = consoleScroll[0];
                consoleLogLength -= ((Label)oldest[0]).text.Length + ((Label)oldest[1]).text.Length;
                oldest.RemoveFromHierarchy();
            }
            // Wait for wrapping and scrollbar layout, including entries added while the panel is closed.
            void Shown(GeometryChangedEvent _)
            {
                row.UnregisterCallback<GeometryChangedEvent>(Shown);
                consoleScroll.schedule.Execute(() => consoleScroll.verticalScroller.value = consoleScroll.verticalScroller.highValue);
            }
            row.RegisterCallback<GeometryChangedEvent>(Shown);
        }

        void ConsoleSubmit()
        {
            string line = consoleField.value.Trim();
            if (line.Length == 0) return;
            string result = ConsoleLine(line, 6);
            if (result.Length == 0) return;
            string reply = result.Substring(1);
            if (result[0] == '=')
            {
                string saved = ConsoleLine("", 9);
                IndexShortcuts(saved);
                try
                {
                    if (saved.Length == 0) PlayerPrefs.DeleteKey(BindingsKey);
                    else PlayerPrefs.SetString(BindingsKey, saved);
                    PlayerPrefs.Save();
                }
                catch (PlayerPrefsException) { reply += "\nCould not save shortcuts. Check available storage."; }
            }
            ConsoleAppend(line, reply, result[0] == '!');
            if (result[0] != '!') consoleField.value = "";
        }

        void ConsoleKey(KeyDownEvent key)
        {
            if (consoleOpening)
            {
                key.StopImmediatePropagation();
                return;
            }
            switch (key.keyCode)
            {
                case KeyCode.BackQuote when consoleKey == KeyCode.BackQuote: break;
                case KeyCode.Escape: CloseConsole(); break;
                case KeyCode.L when key.ctrlKey:
                    consoleScroll.Clear();
                    consoleLogLength = 0;
                    break;
                case KeyCode.UpArrow:
                case KeyCode.DownArrow:
                    consoleField.value = ConsoleLine(consoleField.value, key.keyCode == KeyCode.UpArrow ? 4u : 5u);
                    consoleField.SelectRange(consoleField.value.Length, consoleField.value.Length);
                    break;
                case KeyCode.Tab:
                    string text = consoleField.value;
                    int at = Mathf.Clamp(Mathf.Min(consoleField.cursorIndex, consoleField.selectIndex), 0, text.Length);
                    int end = Mathf.Clamp(Mathf.Max(consoleField.cursorIndex, consoleField.selectIndex), at, text.Length);
                    string candidate = ConsoleLine(text.Substring(0, at), key.shiftKey ? 3u : 2u);
                    if (candidate.Length == 0) break;
                    while (end < text.Length && !char.IsWhiteSpace(text[end])) ++end;
                    while (end < text.Length && char.IsWhiteSpace(text[end])) ++end;
                    consoleField.SetValueWithoutNotify(candidate + text.Substring(end));
                    consoleField.SelectRange(candidate.Length, candidate.Length);
                    ConsoleSuggest(candidate);
                    break;
                case KeyCode.Return:
                case KeyCode.KeypadEnter:
                    ConsoleSubmit();
                    break;
                default:
                    if (consoleKey != KeyCode.BackQuote || (key.character != 96 && key.character != '~')) return;
                    break;
            }
            key.StopImmediatePropagation();
        }

        void CloseConsole()
        {
            if (!consoleOpen) return;
            consoleOpen = false;
            closedFrame = Time.frameCount;
            if (consoleDocument)
            {
                consoleField.Blur();
                consoleBox.style.display = DisplayStyle.None;
            }
            Cursor.lockState = previousLock;
            Cursor.visible = previousCursor;
        }

        void DestroyConsole()
        {
            CloseConsole();
            if (consoleDocument) Destroy(consoleDocument.gameObject);
            if (consolePanel) Destroy(consolePanel);
            if (consoleFont) Destroy(consoleFont);
            if (consoleShadow) Destroy(consoleShadow);
            consoleDocument = null;
        }
    }
}
#endif
