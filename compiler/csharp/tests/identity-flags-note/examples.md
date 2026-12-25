# Flags

The enums' Purr is `flags enum Locks : byte { None = 0, Bolt = 1, Chain = 2, Bar = 4, All = 7 }` and
`flags enum Keys { Brass = 1, Iron = 2 }`; the comment above the method is the Purr it runs as:

```csharp
using System;

public class Door : SimulatedIdentity
{
    [Flags]
    public enum Locks : byte { None = 0, Bolt = 1, Chain = 2, Bar = 4, All = Bolt | Chain | Bar }

    // No [Flags], and `|=` below joins it: flags all the same, with a hint that says to mark it
    public enum Keys { Brass = 1, Iron = 2 } // expect: PCS0913

    public Locks locks = Locks.Bolt | Locks.Chain;
    public Keys tried;
    public int forced;
    public int number;

    // system (mut Door door): across threads
    [Simulate]
    void Force()
    {
        if (locks.HasFlag(Locks.Bar)) return;               // door.locks.Has(Locks.Bar)
        if ((locks & Locks.All) != 0) locks &= ~Locks.Bolt; // (door.locks & Locks.All) != default
        else locks |= Locks.Chain | Locks.Bar;
        if (locks == 0) forced++;                           // door.locks == default
        tried |= Keys.Iron;
        number = (int)locks + (int)(Locks)6;                // int(door.locks) + int(Locks(6))
    }
}
```
