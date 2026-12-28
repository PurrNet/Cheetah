// A command's parameter of a component's type is the entity's own, so a second one can't be a value the player sends

using PurrNet;
using PurrNet.Cheetah;

public struct Main : IScene { }

public struct Hero : IComponent { public int Health; }

public struct Score : ISingleton { public int Best; }

public struct HeroChange { public int Health; }

public static class Heroes
{
    [Command]
    static void Change(Hero to, ref Hero hero, [Sender] PlayerID sender) => hero = to; // expect: PCS0040

    [Command]
    static void Copy(ref Hero hero, Hero from, [Sender] PlayerID sender) => hero.Health = from.Health; // expect: PCS0040

    [Command]
    static void Best(Score to, ref Score score, [Sender] PlayerID sender) => score = to; // expect: PCS0040

    [Command]
    static void Heal(HeroChange to, ref Hero hero, [Sender] PlayerID sender) => hero.Health = to.Health;
}
