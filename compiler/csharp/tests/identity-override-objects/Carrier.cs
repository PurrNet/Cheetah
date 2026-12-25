using UnityEngine;

public class Carrier : Walker
{
    public Transform home;
    public Transform resting;
    public int trips;

    protected override void Start()
    {
        if (home == null)
        {
            var depot = FindObjectOfType<Depot>();
            if (depot != null)
                home = depot.transform;
        }
    }

    protected override void Update()
    {
        if (home != null && MoveTowards(home.position, 0.5f)) // expect: PCS0902
            Arrived();
    }

    // ...and in an override of a virtual helper the simulation calls
    protected override void Arrived()
    {
        trips++;
        resting = home;
    }
}
