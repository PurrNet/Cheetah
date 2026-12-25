// A game's own input manager, as games write one around the class Unity generates of their actions: plain C#, one a
// machine, made in Awake. Simulated code reads the actions it holds.

using UnityEngine;
using UnityEngine.InputSystem;

public class InputManager : MonoBehaviour
{
    static InputManager _instance;
    public static InputManager Instance
    {
        get
        {
            if (!_instance) _instance = FindFirstObjectByType<InputManager>();
            return _instance;
        }
    }

    PlayerControls _controls;

    public PlayerControls.GameActions Game => _controls.Game;
    public PlayerControls.DrivingActions Driving => _controls.Driving;

    // Whichever map is on
    public InputAction Interact => IsDriving ? Driving.Interact : Game.Interact;
    public bool IsDriving { get; private set; }

    void Awake()
    {
        _controls = new PlayerControls();
        _controls.Enable();
    }
}

// The class Unity generates of an .inputactions asset (Generate C# Class), cut to what a game uses
public class PlayerControls : IInputActionCollection2, System.IDisposable
{
    public struct GameActions
    {
        public InputAction Move => null;
        public InputAction Look => null;
        public InputAction Jump => null;
        public InputAction Interact => null;
        public void Enable() { }
    }

    public struct DrivingActions
    {
        public InputAction Throttle => null;
        public InputAction Interact => null;
    }

    public GameActions Game => default;
    public DrivingActions Driving => default;

    public InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false) => null;
    public void Enable() { }
    public void Disable() { }
    public void Dispose() { }
    public System.Collections.Generic.IEnumerator<InputAction> GetEnumerator() { yield break; }
    System.Collections.IEnumerator System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
}
