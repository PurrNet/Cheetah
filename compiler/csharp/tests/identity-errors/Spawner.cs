using PurrNet.Cheetah;
using UnityEngine;

// An entity is made at the end of the tick, and its own scripts can't be read or called before then: the same where it is
// reached through another name it was given (`kept = made; kept.Blew += ...`). A field of theirs can be set, and what the
// packages keep of it is there at once (`var viewer = made.GetComponent<PurrChunkViewer>(); viewer.radius = ...`)
public class Spawner : SimulatedIdentity
{
    public Fuse fusePrefab;
    public Fuse kept;
    public int blown;

    [Simulate]
    void ThroughField()
    {
        var made = Instantiate(fusePrefab);
        made.left = 5;
        kept = made;
        kept.left = 2; // expect: PCS0906
        blown = kept.left; // expect: PCS0524
    }

    [Simulate]
    void ThroughFieldEvent()
    {
        var made = Instantiate(fusePrefab);
        kept = made;
        kept.Blew += OnBlew; // expect: PCS0524
    }

    void OnBlew() => blown += 1;

    [Simulate]
    void ThroughComponent()
    {
        var made = Instantiate(fusePrefab);
        made.left = 1;
        made.GetComponent<PurrChunkViewer>().radius = new Vector3Int(1, 0, 1);
    }

    [Simulate]
    void ThroughComponentLocal()
    {
        var made = Instantiate(fusePrefab);
        made.left = 1;
        var viewer = made.GetComponent<PurrChunkViewer>();
        viewer.radius = new Vector3Int(1, 0, 1);
    }

    // ...and once the field is given something else, it names that
    [Simulate]
    void SetAgain()
    {
        var made = Instantiate(fusePrefab);
        kept = made;
        kept = FindAnyObjectByType<Fuse>();
        if (kept != null)
            kept.left = 2;
    }
}
