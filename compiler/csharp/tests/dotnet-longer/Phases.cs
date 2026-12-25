using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

// `goto case` and `goto default`: at a case's end, under an `if`, one after another, in a switch of texts and one
// with patterns
public class Phases : SimulatedIdentity
{
    public int ticks, chased, cast, idle, dead, texts, sized, mixed, returned;
    public Phase phase;

    [Simulate]
    void Step()
    {
        ticks++;
        phase = (Phase)(ticks % 4);
        switch (phase)
        {
            case Phase.Idle:
                idle++;
                goto case Phase.Chase;
            case Phase.Chase:
                chased += 2;
                if (chased % 5 == 0) goto default;
                break;
            case Phase.Cast:
                cast++;
                if (cast % 3 == 0) goto case Phase.Idle;
                goto default;
            default:
                dead++;
                break;
        }
        Text(ticks % 3 == 0 ? "sword" : ticks % 3 == 1 ? "axe" : "bow");
        Size(ticks % 13);
        returned += Kind(ticks % 5);
    }

    void Text(string id)
    {
        switch (id)
        {
            case "sword":
                texts += 10;
                goto case "axe";
            case "axe":
                texts++;
                break;
            default:
                texts += 100;
                break;
        }
    }

    void Size(int n)
    {
        switch (n)
        {
            case > 8:
                sized += 3;
                goto case 0;
            case 0:
                sized++;
                break;
            case < 4:
                mixed++;
                goto default;
            default:
                mixed += 7;
                break;
        }
    }

    int Kind(int n)
    {
        switch (n)
        {
            case 0: goto case 3;
            case 1: return 5;
            case 3: { int twice = n * 2; return twice + 1; }
            default: return 9;
        }
    }
}
