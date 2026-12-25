// Its own body, looked up in the middle of the method: turned a tenth of a turn about y on its fifth tick, and sent
// back to where it began on its fiftieth.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 5 && TryGetComponent(out PurrRigidbody turned)) // expect: PCS0901
            turned.MoveRotation(Quaternion.Euler(0, 36, 0));
        if (ticks < 50)
            return;
        if (ticks == 50)
        {
            if (TryGetComponent(out PurrRigidbody rb)) // expect: PCS0901
            {
                rb.MovePosition(new Vector3(4, 0.25f, 0));
                rb.constraints = RigidbodyConstraints.FreezePositionY;
            }
        }
    }
}
