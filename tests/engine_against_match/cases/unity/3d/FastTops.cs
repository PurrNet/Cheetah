// Bodies that spin in a project whose Default Max Angular Speed is 70 radians a second, 80 degrees a step
using EngineAgainstMatch;
using UnityEngine;

public class FastTops3D : Cases3D
{
    protected override float TopSpin => 70;
    const float Given = 0.04f; // Whether one script reads the spin another sets in the same step is Unity's order of the two

    protected override void Make()
    {
        Scenario("fast_tops/given", 1, "A box is given a spin of 90 radians a second, where the project's Default Max Angular Speed is 70.");
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(0, 90, 0), "when", 2), "spin");
        Scenario("fast_tops/slower", 1, "A box spins at 60 radians a second, which is below the project's 70.");
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(0, 60, 0), "when", 2), "spin");
        Scenario("fast_tops/thrown", 1.5f, "A ball of 10 cm that spins at 65 radians a second lands and is off along the floor.", Place(0.3f, 3), Number(6, 3));
        After(Given);
        Ground();
        var grip = Made("Grip", 0.8f);
        Watch(Script(Script(Of(Body(Ball("Ball", V(0, 0.5f), 0.1f)), grip), "BodyReader"), "Spinner", "spin", V(0, 0, -65), "when", 2), "place spin");
    }
}
