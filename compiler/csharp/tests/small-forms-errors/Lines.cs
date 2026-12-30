using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public interface IDamageable { void Hurt(int by); }

// Lines whose message has to give one that works: Unity's own calls, a query kept or dropped, an interface nobody has
public partial class Lines : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public PurrHingeJoint hinge; // expect: PCS0533
    int n;

    [Simulate]
    void Calls()
    {
        if (n > 100) Application.Quit(); // expect: PCS0548
        if (n > 100) Application.OpenURL("https://purrnet.dev"); // expect: PCS0548
        Debug.DrawLine(transform.position, Vector3.zero); // expect: PCS0548
        Debug.DrawRay(transform.position, Vector3.up); // expect: PCS0548
        if (Application.isPlaying) n++; // expect: PCS0542
        if (n > 100) View(() => Application.Quit());
        View(() => Debug.DrawLine(transform.position, Vector3.zero));
    }

    [Simulate]
    void Queries()
    {
        var high = scores.Where(s => s > 1); // expect: PCS0550
        foreach (int score in high) n += score;
        var sorted = from s in scores orderby s select s; // expect: PCS0102
        scores.Where(s => s > 2); // expect: PCS0550
        var kept = scores.Where(s => s > 1).ToList(); // expect: PCS0916
        foreach (int score in kept) n += score;
    }

    [Simulate]
    void Hits()
    {
        if (TryGetComponent(out IDamageable hurt)) hurt.Hurt(1); // expect: PCS0504
        GetComponent<IDamageable>()?.Hurt(1); // expect: PCS0504
        var hit = Physics2D.OverlapPoint(transform.position);
        if (hit?.isTrigger == true) n++; // expect: PCS0132
    }
}

// The match's clock where plain C# calls for it
public struct Fuse
{
    float left;
    public void Burn() => left -= Match.deltaTime; // expect: PCS0588
}

public class Spark : MonoBehaviour
{
    Fuse fuse;
    void Update() => fuse.Burn();
}
