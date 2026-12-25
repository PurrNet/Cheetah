// A change through a reference inside a larger expression: `cards.Add(deck.Draw())`,
// `total += shop.Buy(3)`, `deck.Peel() ?? -1`, a `while`'s test, and the rest of the Hand's and the Drawer's lines, each a
// method of another object that changes it, called where the line has it. compiler/tests/e2e/identity_reach_inline_test.c
// runs it, tick by tick, beside a model of what C# does: a side worked out early, twice or not at all would give other
// numbers.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A change through a reference inside an expression", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var spare = Spawn(new Card { worth = 7 }).GetComponent<Card>();
        var fallback = Spawn(new Card { worth = 1 }).GetComponent<Card>();
        var deck = Spawn(new Deck { spare = spare }).GetComponent<Deck>();
        var pile = Spawn(new Deck { left = 3 }).GetComponent<Deck>();
        var stack = Spawn(new Deck { left = 1000 }).GetComponent<Deck>();
        var shop = Spawn(new Shop()).GetComponent<Shop>();
        var bank = Spawn(new Bank()).GetComponent<Bank>();
        Spawn(new Hand { deck = deck, pile = pile, stack = stack, shop = shop, bank = bank, fallback = fallback });
        var under = Spawn(new Pile { left = 40 }).GetComponent<Pile>();
        var cards = Spawn(new Pile { under = under }).GetComponent<Pile>();
        Spawn(new Drawer { pile = cards });
    }
}
