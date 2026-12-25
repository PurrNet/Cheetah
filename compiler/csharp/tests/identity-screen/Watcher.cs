using PurrNet.Cheetah;
using UnityEngine;

// A camera field the Inspector shows, given `Camera.main` as a statement of `Start` of its own: whatever camera the
// Inspector gave it is replaced before the object's first frame, so it too is a name for `Camera.main`, given it again
// or not elsewhere. The simulation's `Start` writes nothing of the simulation's into it: the line is shown, run on each
// machine as plain C#
public partial class Watcher : SimulatedIdentity
{
    public Camera view;
    public int above;

    [On<Events.Spawned>]
    void Start()
    {
        View(() => view = Camera.main);
    }

    void OnEnable()
    {
        if (view == null) view = Camera.main;
    }

    [Simulate, With<Owner>]
    void Update()
    {
        if (view.ScreenToWorldPoint(new Vector3(Input.mousePosition.x, Input.mousePosition.y, 10f)).y > 0f) above++; // The Turret's test
    }
}
