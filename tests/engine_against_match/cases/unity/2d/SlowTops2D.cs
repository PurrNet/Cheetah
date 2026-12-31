// Bodies that spin in a project whose Max Rotation Speed is 10 degrees a step, 500 a second
using EngineAgainstMatch;
using UnityEngine;

public class SlowTops2D : Cases2D
{
    protected override float TopTurn => 10;
    const float Given = 0.04f; // Whether one script reads the spin another sets in the same step is Unity's order of the two

    protected override void Make()
    {
        Scenario("slow_tops/given", 1, "A box is given a spin of 2000 degrees a second, where the project's Max Rotation Speed is 10 degrees a step.", Number(0.5f));
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "BodyReader2D"), "Spinner2D", "spin", 2000f, "when", 2), "turn spin");
        Scenario("slow_tops/slower", 1, "A box spins at 400 degrees a second, which is below the project's 500.");
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "BodyReader2D"), "Spinner2D", "spin", 400f, "when", 2), "turn spin");
        Scenario("slow_tops/pushed", 2, "A torque turns a box faster and faster, up to the project's 500 degrees a second.", Number(1));
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector2.one), 1, 0), "BodyReader2D"), "Pusher2D", "torque", 3f, "how", 0, "until", 100000), "turn spin");
        Scenario("slow_tops/rolls", 3, "A ball of 20 cm rolls down a slope: once it turns as fast as the project lets it, it slides.", Place(0.3f, 3), Number(20, 3));
        Ramp(20);
        Watch(Script(Body(Ball("Ball", V(18, 6.8f), 0.2f)), "BodyReader2D"), "place spin");
        Scenario("slow_tops/kinematic", 1, "A kinematic box is given 2000 degrees a second.", Turn(4));
        Watch(Script(Kinematic(Box("Box", V(0, 0), Vector2.one)), "Spinner2D", "spin", 2000f), "turn");
    }
}
