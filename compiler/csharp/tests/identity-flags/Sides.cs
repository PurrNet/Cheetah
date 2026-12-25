// The enums of the flags fixture: each is kept as flags, with the number C# gives each member.

using System;

// Stored as a byte. A member worked out from others (`Walls`, `All`) is its number
[Flags]
public enum Sides : byte
{
    None = 0,
    Left = 1,
    Right = 2,
    Top = 4,
    Bottom = 8,
    Walls = Left | Right,
    All = Left | Right | Top | Bottom,
}

// Stored as an int: its flags are bits 0 to 30. Shifts are what is written in Unity
[Flags]
public enum Traits
{
    Fast = 1 << 0,
    Strong = 1 << 1,
    Flying = 1 << 2,
    Boss = 1 << 30,
}

// Members with no value are C#'s 0, 1, 2, 3 whatever the attribute says: Calm is no bit, and Both is Hot and Cold
[Flags]
public enum Mood : ushort { Calm, Hot, Cold, Both } // expect: PCS0914

// No [Flags], and Walls.cs joins it with `|`: flags all the same, and told to say so
public enum Team { Red = 1, Blue = 2, Green = 4 } // expect: PCS0913

// A plain enum beside them is one member at a time, as it was: a member worked out from another by a sum is its
// number (3), and nothing here makes it flags
public enum Mode { Idle, Open, Shut, Past = Shut + 1 }
