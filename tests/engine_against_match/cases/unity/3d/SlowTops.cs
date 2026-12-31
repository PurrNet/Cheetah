// Bodies that spin in a project whose Default Max Angular Speed is 7 radians a second, as many an older project has
using EngineAgainstMatch;
using UnityEngine;

public class SlowTops3D : Cases3D
{
    protected override float TopSpin => 7;
    const float Given = 0.04f; // Whether one script reads the spin another sets in the same step is Unity's order of the two

    protected override void Make()
    {
        Scenario("slow_tops/given", 1, "A box is given a spin of 20 radians a second, where the project's Default Max Angular Speed is 7.");
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(0, 20, 0), "when", 2), "turn spin");
        Scenario("slow_tops/slower", 1, "A box spins at 6 radians a second, which is below the project's 7.");
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(0, 6, 0), "when", 2), "turn spin");
        Scenario("slow_tops/about_two_axes", 1, "A box is given a spin about a slanted axis: it keeps the axis, and is as fast as the project says.");
        After(Given);
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Spinner", "spin", V(12, 16, 0), "when", 2), "turn spin");
        Scenario("slow_tops/pushed", 2, "A torque turns a box faster and faster, up to the project's 7 radians a second.");
        Watch(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "Pusher", "torque", V(0, 2, 0), "how", 0, "until", 100000), "turn spin");
        Scenario("slow_tops/rolls", 3, "A ball of 20 cm rolls down a slope: once it turns as fast as the project lets it, it slides.", Place(0.3f, 3), Number(0.3f, 2));
        Ramp(20);
        Watch(Script(Body(Ball("Ball", V(18, 6.8f), 0.2f)), "BodyReader"), "place spin");
        Scenario("slow_tops/own", 1.5f, "A box spins as fast as its own maxAngularVelocity of 25 lets it, set as it plays, and then of 3.");
        After(Given);
        Watch(Script(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "TopSpin", "own", 25f, "when", 20, "next", 3f, "later", 40), "Spinner", "spin", V(0, 40, 0), "always", true), "spin may project");
        Scenario("slow_tops/own_from_the_start", 1, "A box's script gives it a maxAngularVelocity of 20 as it starts.");
        After(Given);
        Watch(Script(Script(Script(Body(Box("Box", V(0, 0), Vector3.one), 1, false), "BodyReader"), "TopSetter", "top", 20f), "Spinner", "spin", V(0, 18, 0), "when", 2), "spin");
        Scenario("slow_tops/copied", 1, "Two boxes of a prefab spin. The first is given a maxAngularVelocity of its own before the second is made, which has the project's.");
        Watch(Maker(), "placedMay firstMay secondMay placedSpin firstSpin secondSpin");
        Scenario("slow_tops/kinematic", 1, "A kinematic platform turns by MoveRotation at 12 radians a second: the limit is no kinematic body's.");
        Watch(Script(Body(Box("Platform", V(0, 0), V(3, 0.5f, 3)), 1, false, true), "Carrier", "way", V(0, 0), "turn", V(0, 687.5f, 0)), "turn");
    }

    /// <summary>What makes two boxes that spin fast, and one that's in the scene from the start.</summary>
    public static GameObject Maker()
    {
        var top = Prefab(Script(Body(Box("Top", V(0, 0), Vector3.one), 1, false), "Spinner", "spin", V(0, 80, 0), "always", true));
        var placed = Script(Body(Box("Placed", V(0, 0), Vector3.one), 1, false), "Spinner", "spin", V(0, 80, 0), "always", true);
        return Script(Thing("Maker"), "TopMaker", "prefab", top, "placed", placed);
    }
}
