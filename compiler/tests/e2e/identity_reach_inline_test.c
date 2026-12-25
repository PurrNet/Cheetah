// A change through a reference inside a larger expression, for a game written in C# (compiler/csharp/tests/
// identity-reach-inline, whose lowered Purr this is): each line of the Hand's Play calls a method of a Deck, a Shop or a
// Bank that changes it, inside an argument, a `+=`, a `??`, a test, `&&`, `?:`, an `else if` or a `while`. The model
// below is C#'s order written out, one step at a time: a call made before what C# works out ahead of it, made twice, or
// made where its test doesn't hold would leave other numbers, in the Hand or in what it changes. The Drawer's lines are
// where no line before could make the call: a `for` loop's test and step, `??`, `?.`, a `switch`'s arms, and itself.

#include <stdio.h>


#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct Seen {
    Hand hand;
    Deck deck, pile, stack;
    Shop shop;
    Bank bank;
    Drawer drawer;
    Pile cards, under;
    bool all;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Hand(&world, e)) {
            s.hand = purr_get_Hand(&world, e);
            found++;
        }
        if (purr_has_Drawer(&world, e)) s.drawer = purr_get_Drawer(&world, e);
    }
    for (uint32_t i = 0; i < world.entities.next_unused && found > 0; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Deck(&world, e)) {
            // Which of the Hand's three it is
            if (purr_entity_equal(e, s.hand.pile))
                s.pile = purr_get_Deck(&world, e);
            else if (purr_entity_equal(e, s.hand.stack))
                s.stack = purr_get_Deck(&world, e);
            else
                s.deck = purr_get_Deck(&world, e);
            found++;
        }
        if (purr_has_Shop(&world, e)) {
            s.shop = purr_get_Shop(&world, e);
            found++;
        }
        if (purr_has_Bank(&world, e)) {
            s.bank = purr_get_Bank(&world, e);
            found++;
        }
        if (purr_has_Pile(&world, e)) {
            if (purr_entity_equal(e, s.drawer.pile))
                s.cards = purr_get_Pile(&world, e);
            else
                s.under = purr_get_Pile(&world, e);
            found++;
        }
    }
    s.all = found == 8;
    return s;
}

// What C# does, one step at a time
typedef struct Model {
    int left, pile, stack, stock, coins;
    int slots[2];
    bool topSet;
    int ticks, count, first, both, seen, reserved, peeled, picked, total, odd, late, taken, paid;
    bool ready;
} Model;

static int draw(Model *m)
{
    m->left -= 1;
    return m->left;
}

static bool reserve(int *left)
{
    if (*left <= 0) return false;
    *left -= 1;
    return true;
}

static int buy(Model *m, const int item)
{
    m->stock -= 1;
    return item * 2;
}

static void play(Model *m)
{
    m->ticks++;
    m->ready = !m->ready;
    // cards.Add(deck.Draw()); first = cards[cards.Count - 1];
    m->first = draw(m);
    m->count++;
    // both = deck.Draw() * 100 + deck.Draw();
    const int a = draw(m);
    const int b = draw(m);
    m->both = a * 100 + b;
    // seen = deck.left * 100 + deck.Draw();
    const int before = m->left * 100;
    m->seen = before + draw(m);
    // if (ready && deck.Reserve()) reserved++;
    if (m->ready && reserve(&m->left)) m->reserved++;
    // var p = deck.Peel() ?? -1;
    m->left -= 1;
    m->peeled = m->left % 2 == 0 ? -1 : m->left;
    // var card = deck.Pick() ?? fallback; picked = card.worth;
    m->picked = m->topSet ? 7 : 1;
    m->topSet = true;
    // total += shop.Buy(3);
    m->total += buy(m, 3);
    // slots[stack.left % 2] += stack.Draw();
    const int slot = m->stack % 2;
    m->stack -= 1;
    m->slots[slot] += m->stack;
    // odd = ticks % 2 == 1 ? shop.Buy(1) : 0;
    m->odd = m->ticks % 2 == 1 ? buy(m, 1) : 0;
    // if (ticks == 2) late = 1; else if (shop.Buy(0) == 0) late = 2;
    if (m->ticks == 2)
        m->late = 1;
    else if (buy(m, 0) == 0)
        m->late = 2;
    // while (pile.Reserve()) taken++;
    while (reserve(&m->pile)) m->taken++;
    // if (Pay()) paid++;   Pay: return bank.Take(5) > 0;
    int took = 0;
    if (m->coins >= 5) {
        m->coins -= 5;
        took = 5;
    }
    if (took > 0) m->paid++;
    // Each TryBuy charges stock once, even on failure. Only a successful call adds its out value.
    const int gained = --m->stock;
    if (gained % 3 == 0) return;
    m->total += gained;
    if (m->ready) {
        const int extra = --m->stock;
        if (extra % 3 != 0) m->total += extra;
    }
}

// ...and for the Drawer, whose `other` is itself
typedef struct Drawn {
    int left, under, count;
    int looped, stepped, either, asked, missing, arm, listed, seen, handed, last, kept, found;
} Drawn;

static int card(Drawn *m)
{
    m->left -= 1;
    m->count++;
    return m->left;
}

static int step(Drawn *m)
{
    m->seen += 1;
    return m->seen;
}

static void draws(Drawn *m, const int ticks)
{
    // for (int i = 0; pile.Reserve(); i++) if (i == 2) break; else looped++;
    for (int i = 0; reserve(&m->left) && i != 2; i++) m->looped++;
    // for (int left = 9; left > 4; left -= pile.Step(2)) stepped++;
    for (int left = 9; left > 4; left -= 2) {
        m->stepped++;
        m->left -= 2;
    }
    // either = pile.Peel() ?? pile.Draw();
    m->left -= 1;
    m->either = m->left % 2 == 0 ? card(m) : m->left;
    // asked = pile?.Draw() ?? 0; missing = none?.Draw() ?? -5;
    m->asked = card(m);
    m->missing = -5;
    // arm = ticks switch { 1 => pile.Draw(), 2 => pile.Draw() * 10, _ => -1 };
    m->arm = ticks == 1 ? card(m) : ticks == 2 ? card(m) * 10 : -1;
    // listed = pile.Cards(1).Count;
    m->listed = ++m->count;
    // seen += other.Step(); seen = seen % 7 * 10 + other.Step();
    const int before = m->seen;
    m->seen = before + step(m);
    const int seen = m->seen % 7 * 10;
    m->seen = seen + step(m);
    // handed = pile.cards[pile.Put(ticks * 5)];
    m->count++;
    m->handed = ticks * 5;
    // kept = pile.Top()?.left ?? -1;
    m->left -= 1;
    m->kept = m->under;
    // found = (none ?? pile.Top()).Draw(); last = pile.left;
    m->left -= 1;
    m->found = m->under -= 1;
    m->last = m->left;
}

PURR_TEST(identity_reach_inline_each_call_is_made_in_csharps_order)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Hand has played once count for nothing
    for (int i = 0; i < 4 && !(s.all && s.hand.ticks == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_REQUIRE(s.all && s.hand.ticks == 1);
    Model m = {.left = 100, .pile = 3, .stack = 1000, .stock = 50, .coins = 12};
    Drawn d = {.left = 90, .under = 40};
    for (int t = 1; t <= 8; t++) {
        if (t > 1) {
            purr_world_tick(&world);
            s = look();
        }
        play(&m);
        draws(&d, t);
        PURR_REQUIRE(s.all && s.hand.ticks == t);
        printf("    tick %d: first %d, both %d, seen %d, reserved %d, peeled %d, picked %d, total %d, odd %d, late %d, taken %d, paid %d\n", t,
            s.hand.first, s.hand.both, s.hand.seen, s.hand.reserved, s.hand.peeled, s.hand.picked, s.hand.total, s.hand.odd, s.hand.late, s.hand.taken, s.hand.paid);
        PURR_CHECK(s.hand.ready == m.ready);
        PURR_CHECK((int)purr_list_count(s.hand.cards) == m.count);
        PURR_CHECK(s.hand.first == m.first);
        PURR_CHECK(s.hand.both == m.both);
        PURR_CHECK(s.hand.seen == m.seen);
        PURR_CHECK(s.hand.reserved == m.reserved);
        PURR_CHECK(s.hand.peeled == m.peeled);
        PURR_CHECK(s.hand.picked == m.picked);
        PURR_CHECK(s.hand.total == m.total);
        PURR_CHECK(s.hand.odd == m.odd);
        PURR_CHECK(s.hand.late == m.late);
        PURR_CHECK(s.hand.taken == m.taken);
        PURR_CHECK(s.hand.paid == m.paid);
        PURR_CHECK(s.hand.slot0 == m.slots[0] && s.hand.slot1 == m.slots[1]);
        // ...and what the calls changed
        PURR_CHECK(s.deck.left == m.left);
        // The art the Deck showed each tick, counted there, and none here: the fixture's build has no assets
        PURR_CHECK(s.deck.shown == t && s.hand.bare == t);
        PURR_CHECK(s.pile.left == m.pile);
        PURR_CHECK(s.stack.left == m.stack);
        PURR_CHECK(s.shop.stock == m.stock);
        PURR_CHECK(s.bank.coins == m.coins);
        PURR_CHECK(s.drawer.ticks == t);
        PURR_CHECK(s.drawer.looped == d.looped && s.drawer.stepped == d.stepped);
        PURR_CHECK(s.drawer.either == d.either);
        PURR_CHECK(s.drawer.asked == d.asked && s.drawer.missing == d.missing);
        PURR_CHECK(s.drawer.arm == d.arm);
        PURR_CHECK(s.drawer.listed == d.listed);
        PURR_CHECK(s.drawer.seen == d.seen);
        PURR_CHECK(s.drawer.handed == d.handed);
        PURR_CHECK(s.drawer.kept == d.kept && s.drawer.found == d.found);
        PURR_CHECK(s.drawer.last == d.last && s.cards.left == d.left && s.under.left == d.under);
        PURR_CHECK((int)purr_list_count(s.cards.cards) == d.count);
    }
    purr_world_free(&world);
}
