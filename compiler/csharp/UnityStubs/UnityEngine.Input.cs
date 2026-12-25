// What a Unity script reads a player's devices through, as far as the lowering's tests name it: the Input Manager's
// `Input` and `KeyCode` (with Unity's own numbers, which `KeyCode.Alpha1 + i` counts on), and the Input System's
// `Keyboard.current`, `Mouse.current` and `Gamepad.current` with their controls. Nothing here reads a device: the
// lowering writes each read as a read of the simulation's `Devices` (Lowering/Lowerer.Identity.Input.cs).

namespace UnityEngine
{
    public enum KeyCode
    {
        None = 0, Backspace = 8, Tab = 9, Return = 13, Escape = 27, Space = 32, Quote = 39, Comma = 44, Minus = 45, Period = 46, Slash = 47,
        Alpha0 = 48, Alpha1, Alpha2, Alpha3, Alpha4, Alpha5, Alpha6, Alpha7, Alpha8, Alpha9,
        Semicolon = 59, Equals = 61, LeftBracket = 91, Backslash = 92, RightBracket = 93, BackQuote = 96,
        A = 97, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        Delete = 127,
        Keypad0 = 256, Keypad1, Keypad2, Keypad3, Keypad4, Keypad5, Keypad6, Keypad7, Keypad8, Keypad9,
        KeypadPeriod = 266, KeypadDivide = 267, KeypadMultiply = 268, KeypadMinus = 269, KeypadPlus = 270, KeypadEnter = 271, KeypadEquals = 272,
        UpArrow = 273, DownArrow = 274, RightArrow = 275, LeftArrow = 276, Insert = 277, Home = 278, End = 279, PageUp = 280, PageDown = 281,
        F1 = 282, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12, F13, F14, F15,
        Numlock = 300, CapsLock = 301, ScrollLock = 302, RightShift = 303, LeftShift = 304, RightControl = 305, LeftControl = 306,
        RightAlt = 307, LeftAlt = 308, RightCommand = 309, LeftCommand = 310, LeftWindows = 311, RightWindows = 312,
        Mouse0 = 323, Mouse1, Mouse2, Mouse3, Mouse4, Mouse5, Mouse6,
        JoystickButton0 = 330, JoystickButton1, JoystickButton2, JoystickButton3, JoystickButton4, JoystickButton5, JoystickButton6,
        JoystickButton7, JoystickButton8, JoystickButton9, JoystickButton10,
    }

    public static class Input
    {
        public static bool GetKey(KeyCode key) => false;
        public static bool GetKey(string name) => false;
        public static bool GetKeyDown(KeyCode key) => false;
        public static bool GetKeyDown(string name) => false;
        public static bool GetKeyUp(KeyCode key) => false;
        public static bool GetKeyUp(string name) => false;
        public static bool GetMouseButton(int button) => false;
        public static bool GetMouseButtonDown(int button) => false;
        public static bool GetMouseButtonUp(int button) => false;
        public static bool GetButton(string buttonName) => false;
        public static bool GetButtonDown(string buttonName) => false;
        public static bool GetButtonUp(string buttonName) => false;
        public static float GetAxis(string axisName) => 0;
        public static float GetAxisRaw(string axisName) => 0;
        public static Vector3 mousePosition => default;
        public static Vector2 mouseScrollDelta => default;
        public static bool anyKey => false;
        public static bool anyKeyDown => false;
        public static string inputString => "";
        public static int touchCount => 0;
        public static Touch GetTouch(int index) => default;
        public static Touch[] touches => new Touch[0];
        public static bool touchSupported => false;
        public static bool multiTouchEnabled { get; set; }
        public static Vector3 acceleration => default;
    }
}

namespace UnityEngine.InputSystem
{
    // As Unity has them: a control's value is read through `InputControl<TValue>`, which is no part of `Controls`
    public abstract class InputControl
    {
        public InputControl parent => null;
    }

    public abstract class InputControl<TValue> : InputControl where TValue : struct
    {
        public TValue ReadValue() => default;
    }

    namespace Controls
    {
        public class AxisControl : InputControl<float> { }

        public class ButtonControl : AxisControl
        {
            public bool isPressed => false;
            public bool wasPressedThisFrame => false;
            public bool wasReleasedThisFrame => false;
        }

        public class KeyControl : ButtonControl { }

        public class Vector2Control : InputControl<Vector2>
        {
            public AxisControl x => null;
            public AxisControl y => null;
        }

        public class StickControl : Vector2Control
        {
            public ButtonControl up => null;
            public ButtonControl down => null;
            public ButtonControl left => null;
            public ButtonControl right => null;
        }

        public class DpadControl : Vector2Control
        {
            public ButtonControl up => null;
            public ButtonControl down => null;
            public ButtonControl left => null;
            public ButtonControl right => null;
        }

        // A mouse's movement, and its scroll
        public class DeltaControl : Vector2Control { }

        public class IntegerControl : InputControl<int> { }

        public class DoubleControl : InputControl<double> { }

        public class TouchPhaseControl : InputControl<TouchPhase> { }

        public class TouchPressControl : ButtonControl { }

        // A finger of a touch screen (Unity's is an InputControl<TouchState>, whose value nothing here reads whole)
        public class TouchControl : InputControl
        {
            public TouchPressControl press => null;
            public IntegerControl touchId => null;
            public Vector2Control position => null;
            public Vector2Control delta => null;
            public Vector2Control startPosition => null;
            public TouchPhaseControl phase => null;
            public IntegerControl tapCount => null;
            public DoubleControl startTime => null;
            public AxisControl pressure => null;
            public bool isInProgress => false;
        }
    }

    // A touch's phase as the Input System numbers it, which is not as UnityEngine.TouchPhase does
    public enum TouchPhase { None, Began, Moved, Ended, Canceled, Stationary }

    namespace Utilities
    {
        public struct ReadOnlyArray<TValue> : System.Collections.Generic.IEnumerable<TValue>
        {
            public int Count => 0;
            public TValue this[int index] => default;
            public System.Collections.Generic.IEnumerator<TValue> GetEnumerator() { yield break; }
            System.Collections.IEnumerator System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
        }
    }

    public enum Key { None, Space, Enter, Tab, A, D, S, W, Digit1, Digit2, LeftShift, Escape, ContextMenu }

    public class InputDevice : InputControl { }

    namespace LowLevel
    {
        [System.Flags] public enum InputUpdateType { None = 0, Dynamic = 1, Fixed = 2, BeforeRender = 4, Editor = 8, Manual = 16 }

        public static class InputState
        {
            public static InputUpdateType currentUpdateType => InputUpdateType.Dynamic;
        }
    }

    public enum InputActionPhase { Disabled, Waiting, Started, Performed, Canceled }

    // What a project's actions are made of, cut to the members a game reads in the
    // manual's and the samples' forms, by their names, and those the package's sampler takes
    public class InputAction
    {
        public string name => "";
        public bool enabled => false;
        public bool inProgress => false;
        public InputActionPhase phase => InputActionPhase.Waiting;
        public InputControl activeControl => null;
        public InputActionMap actionMap => null;
        public bool WasCompletedThisFrame() => false;
        public bool IsInProgress() => false;
        public void Disable() { }
        public bool triggered => false;
        public bool IsPressed() => false;
        public bool WasPressedThisFrame() => false;
        public bool WasReleasedThisFrame() => false;
        public bool WasPerformedThisFrame() => false;
        public TValue ReadValue<TValue>() where TValue : struct => default;
        public void Enable() { }
        public event System.Action<CallbackContext> started { add { } remove { } }
        public event System.Action<CallbackContext> performed { add { } remove { } }
        public event System.Action<CallbackContext> canceled { add { } remove { } }

        public struct CallbackContext
        {
            public InputAction action => null;
            public InputControl control => null;
            public InputActionPhase phase => InputActionPhase.Waiting;
            public bool started => false;
            public bool performed => false;
            public bool canceled => false;
            public double time => 0;
            public double duration => 0;
            public TValue ReadValue<TValue>() where TValue : struct => default;
            public bool ReadValueAsButton() => false;
        }
    }

    public interface IInputActionCollection : System.Collections.Generic.IEnumerable<InputAction>
    {
        void Enable();
        void Disable();
    }

    // What the class Unity generates of an .inputactions asset implements (Generate C# Class)
    public interface IInputActionCollection2 : IInputActionCollection
    {
        InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false);
    }

    public sealed class InputActionMap
    {
        public InputAction this[string actionNameOrId] => null;
        public InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false) => null;
        public bool enabled => false;
        public void Enable() { }
        public void Disable() { }
    }

    public class InputActionAsset : ScriptableObject
    {
        public InputAction this[string actionNameOrId] => null;
        public InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false) => null;
        public InputActionMap FindActionMap(string nameOrId, bool throwIfNotFound = false) => null;
        public void Enable() { }
        public void Disable() { }
    }

    // The project-wide actions (Project Settings > Input System Package)
    public static class InputSystem
    {
        public static InputActionAsset actions { get; set; }
        public static event System.Action onAfterUpdate { add { } remove { } }
    }

    // ...or an action of its own
    [System.Serializable]
    public struct InputActionProperty
    {
        public InputAction action => null;
        public InputActionReference reference => null;
    }

    // An action set in the Inspector
    public class InputActionReference : ScriptableObject
    {
        public InputAction action => null;
    }

    // What a PlayerInput sends its object's methods (`void OnMove(InputValue value)`, Send Messages)
    public class InputValue
    {
        public TValue Get<TValue>() where TValue : struct => default;
        public bool isPressed => false;
    }

    public class PlayerInput : MonoBehaviour
    {
        public InputActionAsset actions { get; set; }
    }

    public class Keyboard : InputDevice
    {
        public static Keyboard current => null;
        public Controls.KeyControl this[Key key] => null;
        public Controls.ButtonControl anyKey => null;
        public Controls.ButtonControl shiftKey => null;
        public Controls.KeyControl aKey => null;
        public Controls.KeyControl dKey => null;
        public Controls.KeyControl eKey => null;
        public Controls.KeyControl sKey => null;
        public Controls.KeyControl wKey => null;
        public Controls.KeyControl digit1Key => null;
        public Controls.KeyControl digit2Key => null;
        public Controls.KeyControl spaceKey => null;
        public Controls.KeyControl enterKey => null;
        public Controls.KeyControl escapeKey => null;
        public Controls.KeyControl tabKey => null;
        public Controls.KeyControl leftShiftKey => null;
        public Controls.KeyControl leftCtrlKey => null;
        public Controls.KeyControl leftAltKey => null;
        public Controls.KeyControl upArrowKey => null;
        public Controls.KeyControl downArrowKey => null;
        public Controls.KeyControl leftArrowKey => null;
        public Controls.KeyControl rightArrowKey => null;
        public Controls.KeyControl f1Key => null;
        public Controls.KeyControl numpad0Key => null;
        public Controls.KeyControl numpadEnterKey => null;
        // One the simulation's keyboard has no key for
        public Controls.KeyControl contextMenuKey => null;
    }

    public class Pointer : InputDevice
    {
        public static Pointer current => null;
        public Controls.Vector2Control position => null;
        public Controls.Vector2Control delta => null;
        public Controls.ButtonControl press => null;
    }

    // A touch screen: its primary touch (the finger that touched while no other was the primary one) and its ten
    // fingers by slot. Its name is the API's own touch screen's too (PurrNet.Cheetah.Builtins.Touchscreen)
    public class Touchscreen : Pointer
    {
        public static new Touchscreen current => null;
        public Controls.TouchControl primaryTouch => null;
        public Utilities.ReadOnlyArray<Controls.TouchControl> touches => default;
    }

    public class Mouse : Pointer
    {
        public static new Mouse current => null;
        public Controls.ButtonControl leftButton => null;
        public Controls.ButtonControl rightButton => null;
        public Controls.ButtonControl middleButton => null;
        public Controls.ButtonControl backButton => null;
        public Controls.ButtonControl forwardButton => null;
        public Controls.Vector2Control scroll => null;
    }

    public class Gamepad : InputDevice
    {
        public static Gamepad current => null;
        public Controls.StickControl leftStick => null;
        public Controls.StickControl rightStick => null;
        public Controls.ButtonControl leftTrigger => null;
        public Controls.ButtonControl rightTrigger => null;
        public Controls.ButtonControl buttonSouth => null;
        public Controls.ButtonControl buttonEast => null;
        public Controls.ButtonControl buttonWest => null;
        public Controls.ButtonControl buttonNorth => null;
        public Controls.ButtonControl aButton => null;
        public Controls.ButtonControl bButton => null;
        public Controls.ButtonControl xButton => null;
        public Controls.ButtonControl yButton => null;
        public Controls.ButtonControl crossButton => null;
        public Controls.ButtonControl circleButton => null;
        public Controls.ButtonControl squareButton => null;
        public Controls.ButtonControl triangleButton => null;
        public Controls.ButtonControl leftShoulder => null;
        public Controls.ButtonControl rightShoulder => null;
        public Controls.ButtonControl leftStickButton => null;
        public Controls.ButtonControl rightStickButton => null;
        public Controls.ButtonControl startButton => null;
        public Controls.ButtonControl selectButton => null;
        public Controls.DpadControl dpad => null;
    }
}
