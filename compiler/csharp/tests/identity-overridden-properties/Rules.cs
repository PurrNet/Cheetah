// Properties that classes under theirs override, read through a reference, a `?.`, a loop's row and an interface: each is
// the entity's own class's, whether its code reads that class's fields alone or what a method reaches (a field of the
// class above, `base`, the Transform, a method). compiler/tests/e2e/identity_overridden_properties_test.c runs it.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Overridden properties", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var crate = Spawn(new Crate()).GetComponent<Crate>();
        Spawn(new Scale { pal = Spawn(new Blob(), new Collar()).GetComponent<Blob>(), crate = crate, passing = Spawn(new Blob()).GetComponent<Blob>() });
        Spawn(new Scale { pal = Spawn(new Cat(), new Collar()).GetComponent<Cat>(), crate = crate });
        Spawn(new Scale { pal = Spawn(new Zoo.Cat()).GetComponent<Zoo.Cat>(), crate = crate });
        var pup = Spawn(new Pup()).GetComponent<Pup>();
        Spawn(new Scale { pal = pup, pup = pup, crate = crate });
        var big = Spawn(new BigPup(), new Collar()).GetComponent<BigPup>();
        Spawn(new Scale { pal = big, pup = big, crate = crate });
        Spawn(new Collar());
        Spawn(new Egg(), new Nest());
        Spawn(new Worm());
        Spawn(new Eel());
        Spawn(new Leaf());
        Spawn(new Feather());
        Spawn(new Snail(), new Shell());
        Spawn(new Snail());
        Spawn(new Shell());
        Spawn(new Ant());
        Spawn(new RedAnt(), new Crumb());
        Spawn(new QueenAnt(), new Crumb());
        Spawn(new Crab(), new Claw(), new Arm());
        Spawn(new Crab());
        Spawn(new Claw());
        Spawn(new Hermit());
        Spawn(new Hermit(), new Claw());
        Spawn(new Hermit(), new Claw(), new Arm());
    }
}
