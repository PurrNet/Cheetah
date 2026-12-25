using System;
using UnityEngine;

// A gate a lever opens: the method it subscribes to the lever's event is the simulation's, which the lever's raise calls,
// and the port makes nothing of it. `Shut` is handed on to plain C# as an `Action`, which a command no longer fits.
public class Gate : MonoBehaviour
{
    public Lever lever;
    public bool open;

    void Start()
    {
        lever.Pulled += Open;
    }

    void Open(Lever pulled)
    {
        open = true;
    }

    // What a plain script keeps to shut the gate later
    public Action Shutter()
    {
        return Shut;
    }

    void Shut()
    {
        open = false;
    }
}
