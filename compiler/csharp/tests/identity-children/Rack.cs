using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Rack : SimulatedIdentity
{
    public Rack other;
    public Transform shelf;
    public int count, filled, siblings, deep;
    public Vector3 first, sum;
    public bool holds, same;

    // How many, which, and what each child is: its place, its object, its components
    [Simulate]
    void Counts()
    {
        count = transform.childCount;
        if (transform.childCount > 0)
        {
            first = transform.GetChild(0).position;
            holds = transform.GetChild(0).gameObject == transform.GetChild(transform.childCount - 1).gameObject;
            if (transform.GetChild(0).TryGetComponent(out Slot slot)) filled = slot.items;
            same = transform.GetChild(0).parent == transform;
        }
        deep = transform.GetChild(0).GetChild(0) == null ? 0 : 1;
        siblings = transform.parent == null ? 0 : transform.parent.childCount;
    }

    // Every child in the hierarchy's order
    [Simulate]
    void Walks()
    {
        sum = Vector3.zero;
        foreach (Transform child in transform)
        {
            sum += child.localPosition;
            if (child.childCount > 0) continue;
            filled += 1;
        }
        for (int i = 0; i < transform.childCount; i++)
            sum += transform.GetChild(i).position;
    }

    // Another entity's, through a reference, and a Transform the code keeps
    [Simulate]
    void Others()
    {
        count = other.transform.childCount + shelf.childCount; // expect: PCS0938
        first = other.transform.GetChild(1).localPosition; // expect: PCS0938
        foreach (Transform kept in shelf) sum += kept.position;
    }

    // Loops that ask for each child by its number: the children followed, `i` counted where it is read
    [Simulate]
    void Counted()
    {
        for (int i = 0; i < transform.childCount; i++)
        {
            Transform slot = transform.GetChild(i);
            if (slot.childCount > 0) continue;
            sum += slot.localPosition * i;
        }
        for (int i = 0; i < shelf.childCount; ++i) sum += shelf.GetChild(i).position; // expect: PCS0938
        for (int row = 0; row < transform.childCount; row++)
            for (int i = 0; i < transform.GetChild(row).childCount; i++)
                sum += transform.GetChild(row).GetChild(i).localPosition * row;
        // Below another number, where each turn asks
        for (int i = 0; i < filled; i++)
        {
            Transform slot = transform.GetChild(i);
            if (slot == null) break;
            sum += slot.localPosition;
        }
    }

    // ...and those left as they are written
    [Simulate]
    void Left()
    {
        // The number changed, the Transform changed, by the loop or by what it may call
        for (int i = 0; i < transform.childCount; i++)
            if (transform.GetChild(i).childCount > 0) i++;
        for (int i = 0; i < shelf.childCount; i++) // expect: PCS0938
        {
            sum += shelf.GetChild(i).position; // expect: PCS0938
            if (i == 2) shelf = null;
        }
        for (int i = 0; i < shelf.childCount; i++)
        {
            sum += shelf.GetChild(i).position;
            Swap(i);
        }
        // Another Transform's count, a turn that may not ask, a start that isn't the first
        for (int i = 0; i < other.transform.childCount; i++) // expect: PCS0938
            if (i > 1) sum += transform.GetChild(i).position;
        for (int i = 1; i < transform.childCount; i++) sum += transform.GetChild(i).position;
    }

    void Swap(int i)
    {
        if (i == 3) shelf = null;
    }

    // Changed: each child given no parent, and each destroyed, when the tick ends
    [Simulate]
    void Clears()
    {
        if (count == 3) transform.DetachChildren();
        if (count == 4)
            foreach (Transform child in transform)
                Destroy(child.gameObject);
        if (count == 5) shelf.DetachChildren(); // expect: PCS0938
    }

    // A method that changes its own transform and asks what is under it
    [Simulate]
    void Moves()
    {
        if (transform.childCount == 0) transform.localPosition += Vector3.up;
    }

    // A loop that waits goes over the children there were as it started
    IEnumerator Visit()
    {
        foreach (Transform child in transform)
        {
            sum += child.localPosition; // expect: PCS0938
            yield return null;
        }
    }

    [Simulate]
    void Starts()
    {
        if (count == 6) StartCoroutine(Visit()); // expect: PCS0915
    }

    // In methods the tick's method calls
    [Simulate]
    void Calls()
    {
        count = Children() + Under(shelf);
    }

    int Children() => transform.childCount;

    static int Under(Transform t)
    {
        int n = 0;
        foreach (Transform c in t) n += c.childCount; // expect: PCS0938
        return n;
    }
}
