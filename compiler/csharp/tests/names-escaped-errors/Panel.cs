using UnityEngine;

// Plain C# that names another file's state with escapes: it is refused as the name it is (../names-escaped)
public class Panel : MonoBehaviour
{
    public Beacon beacon;

    void Update()
    {
        beacon.l\u0069t = 0; // expect: PCS0506
    }
}
