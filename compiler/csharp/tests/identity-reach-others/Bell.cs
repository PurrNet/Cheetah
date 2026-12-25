using PurrNet.Cheetah;
using UnityEngine;

// Bell and Echo call each other through references, each moving its own transform: a call nested in a call
public class Bell : SimulatedIdentity
{
    public Echo echo;
    public int rung;

    public void Ring(int left)
    {
        rung += 1;
        transform.localPosition += new Vector3(1, 0, 0);
        if (left > 0 && echo != null)
            echo.Answer(left - 1); // expect: PCS0903 PCS0904
    }
}
