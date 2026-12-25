using UnityEngine;

// One pointer for the whole match: a right click marks the point it lands on, for a coin
public class Pointer : MonoBehaviour
{
    public static Pointer Current;
    public Camera view;
    public Vector3 marked;

    void Awake()
    {
        Current = this;
    }

    void Update()
    {
        if (Input.GetMouseButtonDown(1) && Physics.Raycast(view.ScreenPointToRay(Input.mousePosition), out RaycastHit hit))
            Mark(hit);
    }

    void Mark(RaycastHit under)
    {
        Purse.Coins -= 1;
        marked = under.point;
    }
}
