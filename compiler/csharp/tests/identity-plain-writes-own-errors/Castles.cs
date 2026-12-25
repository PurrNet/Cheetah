using UnityEngine;

// A class in two parts, only one of which says it is a simulated one's: the state is its base's in both
public partial class Castle : Tower
{
    void Update() { health = 5; } // expect: PCS0506
}

public partial class Castle
{
    void LateUpdate() { this.floors = 2; } // expect: PCS0506

    // ...and a plain class inside it has its own, and the castle's by name
    class Gate
    {
        int health;
        public Castle of;

        void Open() { health = 0; this.health = 1; of.health = 2; } // expect: PCS0506
    }
}
