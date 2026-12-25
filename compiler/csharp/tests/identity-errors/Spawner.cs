using PurrNet.Cheetah;
using UnityEngine;

// An entity is made at the end of the tick: past the lines that set what it is made with, there is none yet, and the
// same where it is reached through another name it was given before: a field (`kept = made; kept.Blew += ...`), or a
// local of one of its components (`var viewer = made.GetComponent<PurrChunkViewer>(); viewer.radius = ...`)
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
        kept.left = 2; // expect: PCS0524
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
        made.GetComponent<PurrChunkViewer>().radius = new Vector3Int(1, 0, 1); // expect: PCS0524
    }

    [Simulate]
    void ThroughComponentLocal()
    {
        var made = Instantiate(fusePrefab);
        made.left = 1;
        var viewer = made.GetComponent<PurrChunkViewer>();
        viewer.radius = new Vector3Int(1, 0, 1); // expect: PCS0524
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
