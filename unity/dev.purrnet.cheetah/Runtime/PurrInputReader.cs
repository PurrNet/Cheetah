using UnityEngine;
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.Controls;
using UnityEngine.InputSystem.LowLevel;
#endif

namespace PurrNet.Cheetah.Unity
{
    // What Unity's input says this frame, as a window of Purr's own would say
    // it (PurrEmbedInput): Purr latches presses and adds up movement itself.
    // Reads the Input System where the project uses it, else the Input Manager.
    public static class PurrInputReader
    {
        // Purr's keys, in its keyboard's order (purr/devices.h, PURR_KEYBOARD_KEYS): Unity Input System names in camelCase.
        public static readonly string[] Keys =
        {
            // <embed_api unityNames>
            "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q", "r", "s", "t", "u",
            "v", "w", "x", "y", "z", "digit0", "digit1", "digit2", "digit3", "digit4", "digit5", "digit6", "digit7",
            "digit8", "digit9", "space", "enter", "escape", "tab", "backspace", "insert", "delete", "home", "end",
            "pageUp", "pageDown", "upArrow", "downArrow", "leftArrow", "rightArrow", "leftShift", "rightShift",
            "leftCtrl", "rightCtrl", "leftAlt", "rightAlt", "capsLock", "f1", "f2", "f3", "f4", "f5", "f6", "f7",
            "f8", "f9", "f10", "f11", "f12", "minus", "equals", "leftBracket", "rightBracket", "backslash",
            "semicolon", "quote", "comma", "period", "slash", "backquote", "numpad0", "numpad1", "numpad2",
            "numpad3", "numpad4", "numpad5", "numpad6", "numpad7", "numpad8", "numpad9", "numpadEnter",
            "numpadPlus", "numpadMinus", "numpadMultiply", "numpadDivide", "numpadPeriod",
            // </embed_api>
        };

        // The embed's pad button (its bit, purr/devices.h's order) of each of the Input Manager's joystick buttons by
        // Unity's number: Unity numbers them as on the pad its defaults are written for (an Xbox pad on Windows), 6
        // Back and 7 Start, 8 and 9 the sticks pressed in, where the embed has the sticks at 6 and 7, Start at 8 and
        // Select (Back) at 9. The lowering reads `KeyCode.JoystickButton6` and "joystick button 6" as Select.
        // <embed_api unityJoystick>
        internal static readonly int[] JoystickButtonBits = { 0, 1, 2, 3, 4, 5, 9, 8, 6, 7 };
        // </embed_api>

        // The Input Manager's entries the runner reads a pad's sticks, triggers and d-pad by, where the project reads
        // input with it alone: Unity gives a joystick's axis only under a name its file has. The editor adds them to the
        // file itself (Editor/PurrJoystickAxes.cs: as it loads, as Play starts, before a player build, which carries
        // the file). Each is Unity's axis by its number, as Unity numbers
        // an Xbox pad's on Windows (from memory of Unity's table, not seen with a pad), read as the part of
        // the embed's pad below: the sticks' Y down, as the embed has them.
        internal static readonly string[] JoystickAxisNames =
        {
            "Purr Joystick X Axis", "Purr Joystick Y Axis", "Purr Joystick 4th Axis", "Purr Joystick 5th Axis",
            "Purr Joystick 6th Axis", "Purr Joystick 7th Axis", "Purr Joystick 9th Axis", "Purr Joystick 10th Axis",
        };
        internal static readonly int[] JoystickAxisNumbers = { 0, 1, 3, 4, 5, 6, 8, 9 };
        internal static readonly string[] JoystickAxisParts =
        {
            "the left stick across", "the left stick down", "the right stick across", "the right stick down",
            "the d-pad across", "the d-pad up", "the left trigger", "the right trigger",
        };

        // Whether this runner reads the pad through the Input System, where the Input Manager's entries need nothing
        internal static readonly bool ReadsPadItself =
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
            true;
#else
            false;
#endif

        // The Input Manager's KeyCode for each of Keys. Project Settings names the console's key by it in every project.
        internal static readonly KeyCode[] KeyCodes =
        {
            // <embed_api unityKeyCodes>
            KeyCode.A, KeyCode.B, KeyCode.C, KeyCode.D, KeyCode.E, KeyCode.F, KeyCode.G, KeyCode.H, KeyCode.I,
            KeyCode.J, KeyCode.K, KeyCode.L, KeyCode.M, KeyCode.N, KeyCode.O, KeyCode.P, KeyCode.Q, KeyCode.R,
            KeyCode.S, KeyCode.T, KeyCode.U, KeyCode.V, KeyCode.W, KeyCode.X, KeyCode.Y, KeyCode.Z, KeyCode.Alpha0,
            KeyCode.Alpha1, KeyCode.Alpha2, KeyCode.Alpha3, KeyCode.Alpha4, KeyCode.Alpha5, KeyCode.Alpha6,
            KeyCode.Alpha7, KeyCode.Alpha8, KeyCode.Alpha9, KeyCode.Space, KeyCode.Return, KeyCode.Escape,
            KeyCode.Tab, KeyCode.Backspace, KeyCode.Insert, KeyCode.Delete, KeyCode.Home, KeyCode.End,
            KeyCode.PageUp, KeyCode.PageDown, KeyCode.UpArrow, KeyCode.DownArrow, KeyCode.LeftArrow,
            KeyCode.RightArrow, KeyCode.LeftShift, KeyCode.RightShift, KeyCode.LeftControl, KeyCode.RightControl,
            KeyCode.LeftAlt, KeyCode.RightAlt, KeyCode.CapsLock, KeyCode.F1, KeyCode.F2, KeyCode.F3, KeyCode.F4,
            KeyCode.F5, KeyCode.F6, KeyCode.F7, KeyCode.F8, KeyCode.F9, KeyCode.F10, KeyCode.F11, KeyCode.F12,
            KeyCode.Minus, KeyCode.Equals, KeyCode.LeftBracket, KeyCode.RightBracket, KeyCode.Backslash,
            KeyCode.Semicolon, KeyCode.Quote, KeyCode.Comma, KeyCode.Period, KeyCode.Slash, KeyCode.BackQuote,
            KeyCode.Keypad0, KeyCode.Keypad1, KeyCode.Keypad2, KeyCode.Keypad3, KeyCode.Keypad4, KeyCode.Keypad5,
            KeyCode.Keypad6, KeyCode.Keypad7, KeyCode.Keypad8, KeyCode.Keypad9, KeyCode.KeypadEnter,
            KeyCode.KeypadPlus, KeyCode.KeypadMinus, KeyCode.KeypadMultiply, KeyCode.KeypadDivide,
            KeyCode.KeypadPeriod,
            // </embed_api>
        };

        // Whether a key of Keys went down this frame, and whether it's held
        internal static bool WentDown(int key)
        {
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
            return Keyboard.current is Keyboard keyboard && keyboard[inputSystemKeys[key]].wasPressedThisFrame;
#elif ENABLE_LEGACY_INPUT_MANAGER
            return Input.GetKeyDown(KeyCodes[key]);
#else
            return false;
#endif
        }

        internal static bool IsHeld(int key)
        {
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
            return Keyboard.current is Keyboard keyboard && keyboard[inputSystemKeys[key]].isPressed;
#elif ENABLE_LEGACY_INPUT_MANAGER
            return Input.GetKey(KeyCodes[key]);
#else
            return false;
#endif
        }

#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
        static readonly Key[] inputSystemKeys =
        {
            // <embed_api unityKeys>
            Key.A, Key.B, Key.C, Key.D, Key.E, Key.F, Key.G, Key.H, Key.I, Key.J, Key.K, Key.L, Key.M, Key.N, Key.O,
            Key.P, Key.Q, Key.R, Key.S, Key.T, Key.U, Key.V, Key.W, Key.X, Key.Y, Key.Z, Key.Digit0, Key.Digit1,
            Key.Digit2, Key.Digit3, Key.Digit4, Key.Digit5, Key.Digit6, Key.Digit7, Key.Digit8, Key.Digit9,
            Key.Space, Key.Enter, Key.Escape, Key.Tab, Key.Backspace, Key.Insert, Key.Delete, Key.Home, Key.End,
            Key.PageUp, Key.PageDown, Key.UpArrow, Key.DownArrow, Key.LeftArrow, Key.RightArrow, Key.LeftShift,
            Key.RightShift, Key.LeftCtrl, Key.RightCtrl, Key.LeftAlt, Key.RightAlt, Key.CapsLock, Key.F1, Key.F2,
            Key.F3, Key.F4, Key.F5, Key.F6, Key.F7, Key.F8, Key.F9, Key.F10, Key.F11, Key.F12, Key.Minus,
            Key.Equals, Key.LeftBracket, Key.RightBracket, Key.Backslash, Key.Semicolon, Key.Quote, Key.Comma,
            Key.Period, Key.Slash, Key.Backquote, Key.Numpad0, Key.Numpad1, Key.Numpad2, Key.Numpad3, Key.Numpad4,
            Key.Numpad5, Key.Numpad6, Key.Numpad7, Key.Numpad8, Key.Numpad9, Key.NumpadEnter, Key.NumpadPlus,
            Key.NumpadMinus, Key.NumpadMultiply, Key.NumpadDivide, Key.NumpadPeriod,
            // </embed_api>
        };

        // Purr's buttons of a mouse and of a pad, in its order (purr/devices.h)
        static ButtonControl[] ButtonsOf(UnityEngine.InputSystem.Mouse mouse) => new[]
        {
            // <embed_api unityMouse>
            mouse.leftButton, mouse.rightButton, mouse.middleButton, mouse.backButton, mouse.forwardButton,
            // </embed_api>
        };

        static ButtonControl[] ButtonsOf(Gamepad pad) => new[]
        {
            // <embed_api unityPad>
            pad.buttonSouth, pad.buttonEast, pad.buttonWest, pad.buttonNorth, pad.leftShoulder, pad.rightShoulder,
            pad.leftStickButton, pad.rightStickButton, pad.startButton, pad.selectButton, pad.dpad.up,
            pad.dpad.down, pad.dpad.left, pad.dpad.right,
            // </embed_api>
        };
#endif

#if ENABLE_LEGACY_INPUT_MANAGER
        static Vector2 lastMouse;
        static bool mouseSeen; // This Play: its first read has no last place to have moved from
#endif

        // Whether the Input Manager has a joystick. Unity makes a new array of the joysticks' names each time it is
        // asked and has no call that makes none, and the Input Manager says nothing as one comes or goes, so it is
        // asked only where one may have: as a game starts and as the application has the focus again (`joystickAsk`).
        // Between those a joystick is known by its first button held, which asks nothing; one taken away is known
        // the next time Unity is asked. `JoystickAsked` counts the times it was: internal for the project's tests,
        // which count what a frame allocates and count a frame that asked apart.
        internal static int JoystickAsked;
#if ENABLE_LEGACY_INPUT_MANAGER
        static bool joystick;
        static bool joystickAsk = true;
#endif
        static bool hearsFocus;

        // Which of JoystickAxisNames the project's Input Manager has, a bit each, asked once a joystick is known
        // and again after Unity is asked of the joysticks (-1 till then): Unity has no call that lists its names, and
        // throws for one it hasn't, so a project with no pad asks nothing
#if ENABLE_LEGACY_INPUT_MANAGER
        static int axesThere = -1;
#endif

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Started()
        {
#if ENABLE_LEGACY_INPUT_MANAGER
            joystick = false;
            joystickAsk = true;
            axesThere = -1;
            mouseSeen = false;
#endif
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
            gathers = false;
#endif
            lostFocus = lettingGo = false;
        }

        /// <summary>
        /// The entries of JoystickAxisNames that the project's Input Manager has, one bit each, or 0 if the project
        /// doesn't read input with it.
        /// </summary>
        internal static int JoystickAxesThere()
        {
            var there = 0;
#if ENABLE_LEGACY_INPUT_MANAGER
            for (var i = 0; i < JoystickAxisNames.Length; i++)
            {
                try
                {
                    Input.GetAxisRaw(JoystickAxisNames[i]);
                    there |= 1 << i;
                }
                catch (System.ArgumentException)
                {
                    // Not in the project's file: the part it is stays 0
                }
            }
#endif
            return there;
        }

        // Which devices there are may be otherwise from here on: Unity is asked in the next frame read
        internal static void DevicesMayHaveChanged()
        {
#if ENABLE_LEGACY_INPUT_MANAGER
            joystickAsk = true;
#endif
        }

        internal static void FocusChanged(bool focused)
        {
            if (focused) DevicesMayHaveChanged();
            else lostFocus = true;
        }

        // What was held as the game lost the focus is let go until it is pressed again, whatever device it is of:
        // the keys' words, then the mouse's buttons and the pad's
        static readonly uint[] letGo = new uint[6];
        static bool lostFocus, lettingGo;

        internal static unsafe void LetGo(ref PurrEmbedInput input)
        {
            if (!lostFocus && !lettingGo) return;
            uint any = 0;
            fixed (byte* keys = input.keys, pressed = input.keysPressed)
            {
                for (var i = 0; i < 4; i++) any |= LetGo(ref ((uint*)keys)[i], ((uint*)pressed)[i], i);
            }
            any |= LetGo(ref input.mouseButtons, input.mousePressed, 4);
            any |= LetGo(ref input.gamepadButtons, input.gamepadPressed, 5);
            lostFocus = false;
            lettingGo = any != 0;
        }

        static uint LetGo(ref uint held, uint pressed, int i)
        {
            var gone = (lostFocus ? held : letGo[i]) & held & ~pressed;
            held &= ~gone;
            return letGo[i] = gone;
        }

        // This frame's input, for a screen of `logical` pixels at `scale` device pixels to one.
        public static void Read(ref PurrEmbedInput input, float scale) => Read(ref input, scale, true);

        // `first`: of a runner's reads in one of Unity's frames, which has the presses since the last
        internal static void Read(ref PurrEmbedInput input, float scale, bool first)
        {
            input = default;
            if (!(scale > 0f)) scale = 1f;
            if (!hearsFocus)
            {
                hearsFocus = true;
                Application.focusChanged += FocusChanged;
            }
            ReadDevices(ref input, scale, Screen.height, first);
            LetGo(ref input);
        }

        static void ReadDevices(ref PurrEmbedInput input, float scale, int height, bool first)
        {
#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
            if (ReadInputSystem(ref input, scale, height, first)) return;
#endif
#if ENABLE_LEGACY_INPUT_MANAGER
            ReadInputManager(ref input, scale, height, first);
#endif
        }

        // What `before`, a frame the simulation had no step for, read once, put before `input`'s own: its presses,
        // scroll, movement, text and touches
        internal static unsafe void Add(ref PurrEmbedInput input, ref PurrEmbedInput before)
        {
            for (var i = 0; i < 16; i++)
            {
                input.keys[i] |= before.keysPressed[i]; // Let go since: held for this one all the same
                input.keysPressed[i] |= before.keysPressed[i];
            }
            input.mouseButtons |= before.mousePressed;
            input.mousePressed |= before.mousePressed;
            input.gamepadButtons |= before.gamepadPressed;
            input.gamepadPressed |= before.gamepadPressed;
            input.wheelX += before.wheelX;
            input.wheelY += before.wheelY;
            input.movedX += before.movedX;
            input.movedY += before.movedY;
            var now = input;
            input.textCount = before.textCount;
            for (var i = 0; i < PurrEmbedInput.TextMax; i++) input.text[i] = before.text[i];
            for (var i = 0; i < now.textCount && input.textCount < PurrEmbedInput.TextMax; i++) input.text[input.textCount++] = now.text[i];
            input.touchCount = before.touchCount;
            fixed (byte* bytes = input.touches, first = before.touches)
            {
                var touches = (PurrEmbedTouch*)bytes;
                for (var i = 0; i < before.touchCount; i++) touches[i] = ((PurrEmbedTouch*)first)[i];
                for (var i = 0; i < now.touchCount && input.touchCount < PurrEmbedInput.TouchMax; i++) touches[input.touchCount++] = ((PurrEmbedTouch*)now.touches)[i];
            }
        }

        // `pressed`: it went down since the last frame, so it counts as held for this one if it was let go since
        static unsafe void Hold(ref PurrEmbedInput input, int key, bool pressed)
        {
            input.keys[key >> 3] |= (byte)(1 << (key & 7));
            if (pressed) input.keysPressed[key >> 3] |= (byte)(1 << (key & 7));
        }

        static unsafe void Type(ref PurrEmbedInput input, string typed)
        {
            fixed (uint* text = input.text)
            {
                for (var i = 0; i < typed.Length && input.textCount < PurrEmbedInput.TextMax; i++)
                {
                    int c = typed[i];
                    if (char.IsHighSurrogate(typed[i]) && i + 1 < typed.Length && char.IsLowSurrogate(typed[i + 1]))
                    {
                        c = char.ConvertToUtf32(typed[i], typed[i + 1]);
                        i++;
                    }
                    if (c < 32 || c == 127) continue; // Enter, backspace and the like are keys
                    text[input.textCount++] = (uint)c;
                }
            }
        }

        static unsafe void Touch(ref PurrEmbedInput input, uint phase, int finger, Vector2 position, float scale, int height)
        {
            if (input.touchCount >= PurrEmbedInput.TouchMax) return;
            fixed (byte* bytes = input.touches)
            {
                var t = (PurrEmbedTouch*)bytes + input.touchCount++;
                t->phase = phase;
                t->source = (uint)finger;
                t->x = position.x / scale;
                t->y = (height - position.y) / scale;
            }
        }

        static void Mouse(ref PurrEmbedInput input, Vector2 position, Vector2 scroll, Vector2 locked, float scale, int height)
        {
            input.mouseX = position.x / scale;
            input.mouseY = (height - position.y) / scale;
            input.wheelX = scroll.x;
            input.wheelY = scroll.y;
            input.mouseLocked = (byte)(Cursor.lockState == CursorLockMode.Locked ? 1 : 0);
            input.movedX = locked.x / scale;
            input.movedY = -locked.y / scale;
        }

#if ENABLE_LEGACY_INPUT_MANAGER
        static void ReadInputManager(ref PurrEmbedInput input, float scale, int height, bool first)
        {
            // Nothing held, and nothing that went down and up again: no key is asked
            var any = Input.anyKey || first && Input.anyKeyDown;
            for (var i = 0; any && i < KeyCodes.Length; i++)
            {
                var pressed = first && Input.GetKeyDown(KeyCodes[i]);
                if (pressed || Input.GetKey(KeyCodes[i])) Hold(ref input, i, pressed);
            }
            Vector2 position = Input.mousePosition;
            var moved = mouseSeen ? position - lastMouse : Vector2.zero;
            lastMouse = position;
            mouseSeen = true;
            // Locked, the cursor stays: its movement is the mouse's own, in the Input Manager's units
            var locked = Cursor.lockState == CursorLockMode.Locked
                ? new Vector2(Input.GetAxisRaw("Mouse X"), Input.GetAxisRaw("Mouse Y")) * 10f
                : moved;
            Mouse(ref input, position, Input.mouseScrollDelta, locked, scale, height);
            for (var b = 0; any && b < 5; b++)
            {
                if (first && Input.GetMouseButtonDown(b)) input.mousePressed |= 1u << b;
                if (Input.GetMouseButton(b)) input.mouseButtons |= 1u << b;
            }
            input.mouseButtons |= input.mousePressed;
            Type(ref input, Input.inputString);
            input.touchscreen = (byte)(Input.touchSupported ? 1 : 0);
            for (var i = 0; i < Input.touchCount; i++)
            {
                var t = Input.GetTouch(i);
                if (t.phase == UnityEngine.TouchPhase.Stationary) continue;
                var phase = t.phase == UnityEngine.TouchPhase.Began ? 0u : t.phase == UnityEngine.TouchPhase.Moved ? 1u
                          : t.phase == UnityEngine.TouchPhase.Ended ? 2u : 3u;
                Touch(ref input, phase, t.fingerId, t.position, scale, height);
            }
            // The first gamepad, by the Input Manager's default joystick buttons, where it has one (`joystick`)
            if (joystickAsk)
            {
                joystickAsk = false;
                JoystickAsked++;
                var names = Input.GetJoystickNames();
                joystick = names.Length > 0 && !string.IsNullOrEmpty(names[0]);
                axesThere = -1;
            }
            // Its buttons are looked at in a frame where something is held (a joystick's buttons are keys to the Input
            // Manager): with no joystick known, one held is a joystick
            for (var b = 0; any && b < JoystickButtonBits.Length; b++)
            {
                if (first && Input.GetKeyDown(KeyCode.JoystickButton0 + b)) input.gamepadPressed |= 1u << JoystickButtonBits[b];
                if (Input.GetKey(KeyCode.JoystickButton0 + b)) input.gamepadButtons |= 1u << JoystickButtonBits[b];
            }
            input.gamepadButtons |= input.gamepadPressed;
            if (input.gamepadButtons != 0) joystick = true;
            input.gamepad = (byte)(joystick ? 1 : 0);
            // Its sticks, triggers and d-pad, by the runner's entries where the project's file has them
            if (!joystick) return;
            if (axesThere < 0) axesThere = JoystickAxesThere();
            if (axesThere == 0) return;
            input.leftX = JoystickAxis(0);
            input.leftY = JoystickAxis(1);
            input.rightX = JoystickAxis(2);
            input.rightY = JoystickAxis(3);
            var across = JoystickAxis(4);
            var up = JoystickAxis(5);
            input.leftTrigger = JoystickAxis(6);
            input.rightTrigger = JoystickAxis(7);
            if (up > 0.5f) input.gamepadButtons |= 1u << 10;
            if (up < -0.5f) input.gamepadButtons |= 1u << 11;
            if (across < -0.5f) input.gamepadButtons |= 1u << 12;
            if (across > 0.5f) input.gamepadButtons |= 1u << 13;
        }

        static float JoystickAxis(int i)
        {
            return (axesThere & (1 << i)) != 0 ? Input.GetAxisRaw(JoystickAxisNames[i]) : 0f;
        }
#endif

#if PURR_INPUT_SYSTEM && ENABLE_INPUT_SYSTEM
        // The devices there are, and their buttons in purr's order
        static Keyboard keysOf;
        static UnityEngine.InputSystem.Mouse mouseOf;
        static Gamepad padOf;
        static ButtonControl[] keyButtons, mouseButtons, padButtons;

        // What went down in the Input System's updates since a frame's read, gathered as each ends: `wasPressedThisFrame` is
        // of one update, and a project that has them in FixedUpdate, or runs them itself, has several in a frame, or none
        static readonly byte[] pressedKeys = new byte[16];
        static uint pressedMouse, pressedPad;
        static int pressedFrame = -1; // Of the last update
        static int pressedRead = -1;  // The frame that read them, -1 for none yet
        static bool gathers;

        static void Gather()
        {
            var update = InputState.currentUpdateType;
            if (update == InputUpdateType.Editor || update == InputUpdateType.BeforeRender) return;
            var frame = Time.frameCount;
            if (pressedRead >= 0 || unchecked((uint)(frame - pressedFrame)) > 1) // What no frame read is of a time with no game
            {
                pressedRead = -1;
                System.Array.Clear(pressedKeys, 0, pressedKeys.Length);
                pressedMouse = pressedPad = 0;
            }
            pressedFrame = frame;
            if (keysOf != null && keysOf.wasUpdatedThisFrame)
            {
                for (var i = 0; i < keyButtons.Length; i++)
                {
                    if (keyButtons[i].wasPressedThisFrame) pressedKeys[i >> 3] |= (byte)(1 << (i & 7));
                }
            }
            if (mouseOf != null && mouseOf.wasUpdatedThisFrame) pressedMouse |= Pressed(mouseButtons);
            if (padOf != null && padOf.wasUpdatedThisFrame) pressedPad |= Pressed(padButtons);
        }

        static uint Pressed(ButtonControl[] buttons)
        {
            uint pressed = 0;
            for (var i = 0; i < buttons.Length; i++)
            {
                if (buttons[i].wasPressedThisFrame) pressed |= 1u << i;
            }
            return pressed;
        }

        static uint Held(ButtonControl[] buttons)
        {
            uint held = 0;
            for (var i = 0; i < buttons.Length; i++)
            {
                if (buttons[i].isPressed) held |= 1u << i;
            }
            return held;
        }

        // Asking a button once has the Input System note each press of it from then on, one let go within an update too
        // (its versions from 1.8), which Gather reads
        static void Follow(Keyboard keyboard, UnityEngine.InputSystem.Mouse mouse, Gamepad pad)
        {
            if (keyboard != keysOf)
            {
                keysOf = keyboard;
                keyButtons = keyboard == null ? null : System.Array.ConvertAll(inputSystemKeys, key => (ButtonControl)keyboard[key]);
                if (keyboard != null) Pressed(keyButtons);
            }
            if (mouse != mouseOf)
            {
                mouseOf = mouse;
                mouseButtons = mouse == null ? null : ButtonsOf(mouse);
                if (mouse != null) Pressed(mouseButtons);
            }
            if (pad != padOf)
            {
                padOf = pad;
                padButtons = pad == null ? null : ButtonsOf(pad);
                if (pad != null) Pressed(padButtons);
            }
            if (gathers) return;
            gathers = true;
            InputSystem.onAfterUpdate -= Gather; // An editor that doesn't load its code again at Play had it
            InputSystem.onAfterUpdate += Gather;
        }

        static unsafe bool ReadInputSystem(ref PurrEmbedInput input, float scale, int height, bool first)
        {
            var keyboard = Keyboard.current;
            var mouse = UnityEngine.InputSystem.Mouse.current;
            var pad = Gamepad.current;
            var screen = Touchscreen.current;
            if (keyboard == null && mouse == null && pad == null && screen == null) return false;
            Follow(keyboard, mouse, pad);
            var frame = Time.frameCount;
            first &= unchecked((uint)(frame - pressedFrame)) <= 1 && (pressedRead < 0 || pressedRead == frame);
            if (first) pressedRead = frame;
            if (keyboard != null)
            {
                for (var i = 0; i < keyButtons.Length; i++)
                {
                    if (keyButtons[i].isPressed) input.keys[i >> 3] |= (byte)(1 << (i & 7));
                }
                for (var i = 0; first && i < pressedKeys.Length; i++) input.keys[i] |= input.keysPressed[i] = pressedKeys[i];
            }
            if (typed.Length > 0)
            {
                Type(ref input, typed.ToString());
                typed.Clear();
            }
            ListenForText(keyboard);
            if (mouse != null)
            {
                var delta = mouse.delta.ReadValue();
                // A wheel's notch is 120 on some platforms: Purr's scroll is notches, as the Input Manager's
                var scroll = mouse.scroll.ReadValue();
                if (Mathf.Abs(scroll.y) >= 60f || Mathf.Abs(scroll.x) >= 60f) scroll /= 120f;
                Mouse(ref input, mouse.position.ReadValue(), scroll, delta, scale, height);
                input.mousePressed = first ? pressedMouse : 0;
                input.mouseButtons = Held(mouseButtons) | input.mousePressed;
            }
            if (pad != null)
            {
                input.gamepad = 1;
                var left = pad.leftStick.ReadValue();
                var right = pad.rightStick.ReadValue();
                input.leftX = left.x;
                input.leftY = -left.y;
                input.rightX = right.x;
                input.rightY = -right.y;
                input.leftTrigger = pad.leftTrigger.ReadValue();
                input.rightTrigger = pad.rightTrigger.ReadValue();
                input.gamepadPressed = first ? pressedPad : 0;
                input.gamepadButtons = Held(padButtons) | input.gamepadPressed;
            }
            if (screen != null)
            {
                input.touchscreen = 1;
                foreach (var touch in screen.touches)
                {
                    var phase = touch.phase.ReadValue();
                    uint purr;
                    switch (phase)
                    {
                        case UnityEngine.InputSystem.TouchPhase.Began: purr = 0; break;
                        case UnityEngine.InputSystem.TouchPhase.Moved: purr = 1; break;
                        case UnityEngine.InputSystem.TouchPhase.Ended: purr = 2; break;
                        case UnityEngine.InputSystem.TouchPhase.Canceled: purr = 3; break;
                        default: continue;
                    }
                    Touch(ref input, purr, touch.touchId.ReadValue(), touch.position.ReadValue(), scale, height);
                }
            }
            return true;
        }

        // Characters the keyboard typed since the last frame: the Input System hands them over as events.
        static readonly System.Text.StringBuilder typed = new System.Text.StringBuilder();
        static Keyboard listening;

        static void ListenForText(Keyboard keyboard)
        {
            if (keyboard == listening) return;
            if (listening != null) listening.onTextInput -= OnText;
            listening = keyboard;
            if (keyboard != null) keyboard.onTextInput += OnText;
        }

        static void OnText(char c)
        {
            typed.Append(c);
        }
#endif
    }
}
