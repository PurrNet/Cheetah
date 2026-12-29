using PurrNet.Cheetah;
using UnityEngine;

// An object this code has just spawned, reached through another name it was given (`kept = made; kept.left = 2;`): the
// thread it costs is said the same, and not where the line is one of those right after the Spawn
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
        blown = kept.left; // expect: PCS0902
    }

    [Simulate]
    void ThroughFieldEvent()
    {
        var made = Instantiate(fusePrefab);
        kept = made;
        kept.Blew += OnBlew; // expect: PCS0906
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
