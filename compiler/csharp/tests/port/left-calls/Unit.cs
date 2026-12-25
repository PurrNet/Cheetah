using UnityEngine;

// A unit that is selected and attacks: its own Update calls both.
public class Unit : MonoBehaviour
{
    public bool selected;
    public int wounds;
    public Unit target;

    void Update()
    {
        if (wounds > 3)
            SetSelected(false);
        if (target == null && wounds > 0)
            Attack(this);
    }

    public void SetSelected(bool on)
    {
        selected = on;
    }

    public void Attack(Unit other)
    {
        target = other;
    }
}
