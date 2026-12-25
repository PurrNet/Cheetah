using PurrNet.Cheetah;
using UnityEngine;

// The Input Manager: keys, the mouse's buttons, and Unity's default axes and buttons by their names.
public class Player : SimulatedIdentity
{
    public Vector2 move;
    public float eased;
    public float fire;
    public int jumps;
    public int shots;
    public bool running;
    public bool aiming;
    public int clicks;
    public int held;
    public int taps;
    public Vector2 look;
    public float zoom;
    public int slot = -1;
    public int function;
    public int letters;
    public int keypad = -1;
    public int hosted;
    public int hits;
    [Local] public Vector3 cursor;
    [Local] public bool listed;

    // system Player_Update(mut Player player, Devices devices, with Owner): the devices of the player who owns the
    // object, for the objects a player owns
    [Simulate, With<Owner>]
    void Update()
    {
        // Unity's axes: -1, 0 or 1 by the keys (A and D, the arrows), or the left stick's own number
        move = new Vector2(Input.GetAxisRaw("Horizontal"), Input.GetAxisRaw("Vertical"));
        eased = Input.GetAxis("Horizontal");                    // read as GetAxisRaw, and said // expect: PCS0934
        fire = Input.GetAxis("Fire3");                          // a button read as an axis is 0 or 1
        // Unity's buttons: any of the keys and buttons Unity's defaults give each
        if (Input.GetButtonDown("Jump")) jumps++;
        if (Input.GetButton("Fire1")) shots++;
        if (Input.GetButtonUp("Fire2")) shots += 100;
        // A key by its KeyCode, and by Unity's name for it
        running = Input.GetKey(KeyCode.LeftShift);
        if (Input.GetKeyDown("space")) jumps += 100;
        if (Input.GetKeyUp(KeyCode.Space)) jumps += 10000;
        if (Input.GetKeyDown(KeyCode.Return)) entity.Send(new Hit { amount = 2 });
        // The mouse's buttons, by their numbers and as KeyCodes; a gamepad's as KeyCodes
        aiming = Input.GetMouseButton(1);
        if (Input.GetMouseButtonDown(0)) clicks++;
        if (Input.GetMouseButtonUp(2)) clicks += 100;
        if (Input.GetKey(KeyCode.Mouse3)) clicks += 10000;
        if (Input.GetKeyDown(KeyCode.JoystickButton0)) jumps += 1000000;
        held = 0;
        for (int button = 0; button < 3; button++)              // a button by a number worked out
        {
            if (Input.GetMouseButton(button)) held++;
            if (Input.GetMouseButtonDown(button)) taps++;
            if (Input.GetMouseButtonUp(button)) taps += 100;
        }
        // What the mouse moved and its wheel turned, with Unity's default sensitivity (0.1)
        look = new Vector2(Input.GetAxis("Mouse X"), Input.GetAxis("Mouse Y"));
        zoom += Input.GetAxis("Mouse ScrollWheel");
        zoom += Input.mouseScrollDelta.y * 100;
        Pick();
    }

    // A method the simulation's code calls is handed the devices by its caller. A run of keys counted through
    // (`KeyCode.Alpha1 + i`) is read by a function handed the keyboard, which reads that run's keys alone
    void Pick()
    {
        for (int i = 0; i < 9; i++)
            if (Input.GetKeyDown(KeyCode.Alpha1 + i)) slot = i;
        for (int i = 0; i < 12; i++)
            if (Input.GetKey(KeyCode.F1 + i)) function = i + 1;
        for (int i = 0; i < 26; i++)
            if (Input.GetKeyUp((KeyCode)((int)KeyCode.A + i))) letters++;
        for (int i = 0; i < 10; i++)
            if (Input.GetKey(KeyCode.Keypad0 + i)) keypad = i;
    }

    // Nothing says these objects are a player's, which is said: an object nobody owns reads the host's devices
    [Simulate]
    void FixedUpdate()                                          // expect: PCS0935
    {
        if (Input.GetKey(KeyCode.H)) hosted++;
    }

    // A method that handles an event of the object's is handed them too
    [On<Hit>, With<Owner>]
    void OnHit(Hit hit)
    {
        if (Input.GetKey(KeyCode.B)) hits += hit.amount;
    }

    // This machine's own devices, this frame's: where the mouse is on its screen too. A static view, the simulation's
    // local code, which is handed them: a class's own [View] is plain C# on its object, which reads Unity's own `Input`
    [View, Native]
    static void Show(Player player)
    {
        player.cursor = Input.mousePosition;
        player.listed = Input.GetKey(KeyCode.Tab);
    }
}
