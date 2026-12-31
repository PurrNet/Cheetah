using PurrNet.Cheetah;
using UnityEngine;

public class Dealer : SimulatedIdentity
{
    public Card card;
    public Suit suit;
    public Pile pile;
    public Trick trick;
    public Season season;
    public Prize prize;
    public Badge badge;
    public Chip chip;
    public Hand hand;
    public Deal deal;
    public Shift shift;
    public Seat seat;
    public Sight sight;
    public Note note;
    public Place place;
    public Swing swing;
    public Booth booth;
    public ILabelled labelled;
    public Room room;
    public Attic attic;
    public Slip slip;
    public Bow bow;
    public Hook hook;
    public Peg spare = new Peg("spare", default);
    public string costs = "Costs " + new Cost(10);   // expect: PCS0946
    static readonly Offer Best = new Offer("Crown", new Cost(9));
    public int dealt;
    [Local] public float glow;

    string Since => Table.Since(shift);
    string Sighted => $"{sight}";
    string Charged => booth.Words();

    [Simulate]
    void Run()
    {
        dealt++;
        shift.seconds += Match.deltaTime;
        if (Match.tick == 2)
            Debug.Log($"{card} {suit} {pile} {trick} {season} {prize} {badge} {chip} {hand.Now} {deal} {Since} {seat} {Sighted} {place}");
        if (Match.tick == 2 && booth != null)
            Debug.Log(Charged + booth.Sign);
        if (Match.tick == 2 && labelled != null)
            Debug.Log(labelled.Label);
        if (Match.tick == 2)
            Debug.Log($"{room} {costs}, {Best.label} at {Best.cost}, {Offers.All[0].label} at {Offers.All[0].cost}, {Offers.Signs[0]}, {Offers.Sign}, {new Offer("Cap", Offers.Low).label}, {Best.sign}");
        if (Match.tick == 2)
            Debug.Log($"{attic} {slip} {bow} {hook} {new Hook { at = 1 }} {spare.text} {spare.across}");
        if (Match.tick == 3)
            Match.Send(new Dealt { note = note });
    }

    [On<Dealt>]
    void Heard(Dealt dealt) => Debug.Log(Swung(dealt));

    string Swung(Dealt dealt) => $"{dealt.swing} {dealt.place}";
}
