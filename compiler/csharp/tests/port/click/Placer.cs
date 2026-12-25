using UnityEngine;

// One placer for the whole match: a key picks the kind of block, and a click places one where the mouse points, paid
// from the purse
public class Placer : MonoBehaviour
{
    public static Placer Current;
    public Camera view;
    public int cost = 3;
    public int kind = 1;
    public int placed;

    void Awake()
    {
        Current = this;
    }

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.Alpha2))
            Choose(2);
        if (Input.GetMouseButtonDown(0))
        {
            Ray ray = view.ScreenPointToRay(Input.mousePosition);
            if (Physics.Raycast(ray, out RaycastHit hit))
                PlaceAt(hit.point);
        }
    }

    void Choose(int chosen)
    {
        kind = chosen;
    }

    public bool PlaceAt(Vector3 at)
    {
        if (Purse.Coins < cost)
            return false;
        Purse.Coins -= cost;
        placed += kind;
        return true;
    }
}
