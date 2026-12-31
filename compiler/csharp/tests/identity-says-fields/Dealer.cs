using PurrNet.Cheetah;
using UnityEngine;

public class Dealer : SimulatedIdentity
{
    public Card card;
    public Suit suit;
    public Pile pile;
    public Trick trick;
    public Season season;
    public Chip chip;
    public Hand hand;
    public Deal deal;
    public Shift shift;
    public Seat seat;
    public Sight sight;
    public Note note;
    public Booth booth;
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
            Debug.Log($"{card} {suit} {pile} {trick} {season} {chip} {hand.Now} {deal} {Since} {seat} {Sighted}");
        if (Match.tick == 2 && booth != null)
            Debug.Log(Charged);
        if (Match.tick == 3)
            Match.Send(new Dealt { note = note });
    }
}
