// Rigid bodies: how they fall, bounce, slide, turn and are pushed
using EngineAgainstMatch;
using UnityEngine;

public class Bodies3D : Cases3D
{
    protected override void Make()
    {
        Scenario("ball_falls", 2, "A ball of 1 kg falls 3 m onto a floor.", Soft);
        Ground();
        Watch(Body(Ball("Body", V(0, 3))), "place turn");
        Scenario("bounces_8", 3, "A ball with a Bounciness of 0.8 falls 2 m onto a floor with no material.", Place(0.12f, 3));
        Ground();
        Watch(Of(Body(Ball("Ball", V(0, 2.5f))), Made("Bouncy", 0.6f, 0.8f)), "place");
        Scenario("messages_of_a_landing", 2, "A box lands on a floor and hears it.");
        Ground();
        Watch(Script(Body(Box("Box", V(0, 2), Vector3.one)), "Listener"), "enters stays exits said place");
        Scenario("walks", 2, "A character walks on a flat floor, and stops after a second.");
        Ground();
        var hero = Thing("Hero", V(0, 1.05f));
        hero.AddComponent<CharacterController>();
        Watch(Script(hero, "Walker", "run", V(3, 0, 1), "until", 50), "place grounded sides above");
    }
}
