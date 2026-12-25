using UnityEngine;

// Plain classes with members of their own that are spelled as a simulated class's state is: theirs, and no word is said
// of them. What is the simulated object's, beside them, still is
public class Panel : MonoBehaviour
{
    public Tower tower;
    int health = 3;
    static int floors;

    int Floors { get => floors; set => floors = value; }

    void Update()
    {
        health = tower.health;
        this.health++;
        floors += health;
        Floors = 2;
        tower.health = health; // expect: PCS0506
        tower.floors += floors; // expect: PCS0506
    }

    // A `ref` local spelled as the class's own field is the simulated object's
    void LateUpdate()
    {
        ref int health = ref tower.health; // expect: PCS0506
        health = 4;
    }

    void Start()
    {
        int floors = tower.floors;
        floors++;
        this.tower.floors = floors; // expect: PCS0506
        new Row { health = 1, tower = tower }.Show();
    }

    // A class in it has its own first, then the simulated object's
    class Row
    {
        public int health;
        public Tower tower;

        public void Show()
        {
            health--;
            tower.health = health; // expect: PCS0506
        }
    }
}

// A class whose base is plain, and which has none of its own: its base's
public class Wide : Counted
{
    void Update() { floors++; health = floors; }
}

public class Counted : MonoBehaviour
{
    protected int floors, health;
}
