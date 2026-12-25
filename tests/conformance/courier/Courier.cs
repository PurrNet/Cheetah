using PurrNet.Cheetah;

[assembly: Settings(title = "courier", tickRate = 60)]
public struct Main : IScene { }

public partial class Courier : SimulatedIdentity
{
    public int age;
    public int distance;
    public int speed;
    public int cargo;
    public int score;
    public int lap;
    public int boost;
    public int spent;
    public int digest;

    [Simulate]
    void Tick()
    {
        if (age >= 1200) return;
        age += 1;
        int goal = 80 + (lap % 3) * 20;
        if (cargo == 0) speed += 1;
        else speed -= 1;
        if (speed > 4) speed = 4;
        if (speed < -4) speed = -4;
        if (age >= 240 && boost == 1 && cargo == 0 && spent == 0)
        {
            speed = 12;
            spent = 1;
        }
        distance += speed;
        if (distance >= goal)
        {
            distance = goal;
            speed = 0;
            cargo = 1 + lap % 3;
        }
        if (distance <= 0 && cargo > 0)
        {
            distance = 0;
            speed = 0;
            score += cargo;
            cargo = 0;
            lap += 1;
        }
        digest = digest * 31 + distance + cargo * 128 + score * 512;
    }
}
