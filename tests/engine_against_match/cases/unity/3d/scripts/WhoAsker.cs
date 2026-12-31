using PurrNet.Cheetah;
using UnityEngine;

// Whom its ray hit
public class WhoAsker : SimulatedIdentity
{
    public bool tagged, scripted;
    public int layer;
    public Vector3 at;

    [Simulate]
    void FixedUpdate()
    {
        if (!Physics.Raycast(transform.position, Vector3.right, out RaycastHit hit, 100f)) return;
        tagged = hit.transform.CompareTag("Coin");
        layer = hit.transform.gameObject.layer;
        scripted = hit.transform.GetComponent<Listener>() != null;
        at = hit.transform.position;
    }
}
