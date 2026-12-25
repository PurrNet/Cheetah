using PurrNet.Cheetah;

public class Picker : SimulatedIdentity
{
    public int? pick, none, down, stepped;
    public float? speed;
    public int age;

    [Simulate]
    void Tick()
    {
        age += 1;
        none++;
        if (age == 1) down = 5;
        else down--;
        ++stepped;
        if (age == 2) stepped = 7;
        if (age > 1) speed--;
        else speed = 1.5f;
        // What a refused `?:` or `+=` says to write instead
        pick = pick.HasValue ? pick.Value + 1 : 0;
        speed = speed * 2;
        int? local = pick;
        local++;
        if (local > 3) pick = null;
    }
}
