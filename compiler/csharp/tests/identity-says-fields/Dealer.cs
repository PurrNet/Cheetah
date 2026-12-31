using PurrNet.Cheetah;
using UnityEngine;

public class Dealer : SimulatedIdentity
{
    public Card card;
    public Chip chip;
    public Hand hand;
    public Deal deal;
    public Shift shift;
    public Seat seat;
    public Sight sight;
    public Note note;
    public int dealt;
    [Local] public float glow;

    string Since => Table.Since(shift);
    string Sighted => $"{sight}";

    [Simulate]
    void Run()
    {
        dealt++;
        shift.seconds += Match.deltaTime;
        if (Match.tick == 2)
            Debug.Log($"{card} {chip} {hand.Now} {deal} {Since} {seat} {Sighted}");
        if (Match.tick == 3)
            Match.Send(new Dealt { note = note });
    }
}
