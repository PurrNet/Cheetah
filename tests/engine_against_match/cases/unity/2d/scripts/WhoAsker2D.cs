using PurrNet.Cheetah;
using UnityEngine;

// Whom its ray hit, and the collider it hit
public class WhoAsker2D : SimulatedIdentity
{
    public bool tagged, scripted, hasBody;
    public int layer, colliderLayer;
    public Vector3 at, colliderAt;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit2D hit = Physics2D.Raycast(transform.position, Vector2.right, 100);
        if (!hit) return;
        tagged = hit.transform.CompareTag("Coin");
        layer = hit.transform.gameObject.layer;
        scripted = hit.transform.GetComponent<Listener2D>() != null;
        hasBody = hit.transform.GetComponent<PurrRigidbody2D>() != null;
        at = hit.transform.position;
        colliderLayer = hit.collider.gameObject.layer;
        colliderAt = hit.collider.transform.position;
    }
}
