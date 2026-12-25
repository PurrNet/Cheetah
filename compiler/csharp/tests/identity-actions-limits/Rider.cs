// How far an action's value can go: each value read names a constant of the
// actions it can be, which a Unity project's build writes from their bindings. Here is every way an action is followed.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.Serialization;

// What Unity generates of an .inputactions asset, cut
public class RiderControls : IInputActionCollection2
{
    public struct FootActions
    {
        public InputAction Move => null;
        public InputAction @Look => null;
    }

    public struct CarActions
    {
        public InputAction Steer => null;
    }

    public FootActions Foot => default;
    public CarActions Car => default;
    public InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false) => null;
    public void Enable() { }
    public void Disable() { }
    public System.Collections.Generic.IEnumerator<InputAction> GetEnumerator() { yield break; }
    System.Collections.IEnumerator System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
}

public class Rider : SimulatedIdentity
{
    static RiderControls controls = new RiderControls();
    static bool driving;

    InputAction move, late, climb;
    public InputActionReference lean;
    [FormerlySerializedAs("oldZoom")] public InputActionProperty zoom;
    [field: SerializeField] public InputActionReference Tilt { get; private set; }
    [SerializeField] InputActionReference turn;
    InputAction Turn => turn != null ? turn.action : InputSystem.actions.FindAction("Turn");

    public Vector2 dir, look, wheel;
    public float sum;
    public int gear;

    // Whichever is on
    static InputAction Steering => driving ? controls.Car.Steer : controls.Foot.Move;

    void Awake()
    {
        move = InputSystem.actions.FindAction("Move");
        late = InputSystem.actions.FindActionMap("Foot").FindAction("Late");
        climb = Found();
    }

    static InputAction Found()
    {
        if (driving) return null;
        return InputSystem.actions["Foot/Climb"];
    }

    [On<Events.Spawned>]
    void Listen() => move.canceled += ctx => dir = ctx.ReadValue<Vector2>();

    [Simulate, With<Owner>]
    void Tick()
    {
        dir = move.ReadValue<Vector2>();
        look += controls.Foot.Look.ReadValue<Vector2>();
        wheel = Steering.ReadValue<Vector2>();
        sum += late.ReadValue<float>() + climb.ReadValue<float>();
        sum += lean.action.ReadValue<float>() + zoom.action.ReadValue<float>() + Tilt.action.ReadValue<float>();
        sum += Turn.ReadValue<float>();
        gear = move.ReadValue<int>();
    }
}
