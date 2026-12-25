using PurrNet.Cheetah;

// On A and on its child A1
public class Shield : SimulatedIdentity
{
    public int id, points;

    public void Heal(int amount)
    {
        points += amount;
    }

    public void Mark() => Hub.marks = Hub.marks * 10 + id;
}
