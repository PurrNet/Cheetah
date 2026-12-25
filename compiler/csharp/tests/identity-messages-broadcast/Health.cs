using PurrNet.Cheetah;

// On the root, its child A and its child B
public class Health : SimulatedIdentity
{
    public int id, hp;

    // Private: a message from another class calls it all the same
    void Heal(int amount) => hp += amount;

    public void Mark() => Hub.marks = Hub.marks * 10 + id;
}
