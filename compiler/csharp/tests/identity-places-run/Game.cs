// The places of ../identity-places with numbers. This game is run: purrc_e2e_identity_places_run compiles what it
// lowers to and compares what each method leaves with what Unity gives for the same scene, worked out by hand
// (compiler/tests/e2e/identity_places_run_test.c). The scene: an anchor a quarter turn about y at (10, 0, 0), twice
// the size, and what is under it (each goes there itself, Under.cs): a place (1, 0, 0) under the anchor is (10, 0, -2) in
// the world, and what looks along its own z there looks along the world's x.
// The reference that gives the parent says its class (`public Anchor anchor;`), so purrc reads that what is under
// the anchor is under an Anchor and nothing else: none of a method's own entities is above another, the methods that
// set a place or a rotation in the world run across threads, and neither PCS0908 nor PCS0900, which ask the
// schedule, is said (threads.expected; identity-places-asked has both said, of a link under a link).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "PlacesRun", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    const float Quarter = 1.5707964f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var anchor = Spawn(new Anchor(), new Transform { localPosition = new float3(10, 0, 0), localRotation = quaternion.AxisAngle(new float3(0, 1, 0), Quarter), localScale = new float3(2, 2, 2) }).GetComponent<Anchor>();

        // Probes: one under the anchor; one with no parent, a quarter turn about x and three times the size along y
        var under = Spawn(new Probe(), new Under { anchor = anchor }).GetComponent<Probe>();
        under.transform.localPosition = new float3(1, 0, 0);
        var alone = Spawn(new Probe()).GetComponent<Probe>();
        alone.transform.localPosition = new float3(0, 0, 5);
        alone.transform.localRotation = quaternion.AxisAngle(new float3(1, 0, 0), Quarter);
        alone.transform.localScale = new float3(1, 3, 1);

        // What reads the one under the anchor through a reference
        Spawn(new Watcher { target = under });

        // Each of these changes its own Transform under the anchor, and has a Probe that says where that left it
        var facer = Spawn(new Probe(), new Facer(), new Under { anchor = anchor }).GetComponent<Probe>();
        facer.transform.localPosition = new float3(0, 1, 0);
        Spawn(new Probe(), new Looker { at = new float3(10, 0, -10) }, new Under { anchor = anchor });
        var placer = Spawn(new Probe(), new Placer(), new Under { anchor = anchor }).GetComponent<Probe>();
        placer.transform.localPosition = new float3(5, 5, 5);
        var orbiter = Spawn(new Probe(), new Orbiter(), new Under { anchor = anchor }).GetComponent<Probe>();
        orbiter.transform.localPosition = new float3(0, 0, 1);
        Spawn(new Probe(), new Stepper(), new Under { anchor = anchor });
        var spinner = Spawn(new Probe(), new Spinner(), new Under { anchor = anchor }).GetComponent<Probe>();
        spinner.transform.localPosition = new float3(0, 2, 0);

        // And one that another changes: its rotation set in the world, then a step along its forward
        var turned = Spawn(new Probe(), new Turned(), new Under { anchor = anchor }).GetComponent<Probe>();
        turned.transform.localPosition = new float3(0, 0, -1);
        Spawn(new Turner { target = turned });

        // What is above an entity: one that goes under the probe that is under the anchor, and one that leaves the
        // anchor, each keeping its place in the world
        Spawn(new Leaf { above = under, top = anchor });
        var leaver = Spawn(new Leaver(), new Under { anchor = anchor }).GetComponent<Leaver>();
        leaver.transform.localPosition = new float3(0, 0, 2);

        // One object under two names, changed through the one and read through the other
        var paired = Spawn(new Paired(), new Transform { localScale = new float3(1, 1, 1) }).GetComponent<Paired>();
        Spawn(new Pairer { one = paired, other = paired });
    }
}
