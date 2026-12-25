using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

// A race's clock and a score kept as text in the match: C#'s number formats, written as Unity
// writes them with the invariant culture. Each tick the clock is 0.125 s further on, an exact half for the formats to
// round: `F2` and the pattern `0.00` both take it away from zero (0.13), as Unity does (.NET 8's `F2` writes 0.12).
public partial class Clock : SimulatedIdentity
{
    public int ticks;
    public float seconds;
    public string lap = "";      // A lap's time as a HUD writes it: "01:32.250"
    public string score = "";    // A score with a ',' between thousands: "1,234,567"
    public string share = "";    // A share as a percent: "1.6 %"
    public string standard = ""; // F2
    public string pattern = "";  // 0.00
    public string mixed = "";    // The rest, in one interpolation
    public Text label;

    [Simulate]
    void Update()
    {
        ticks++;
        seconds = ticks * 0.125f;
        lap = FormatTime(seconds * 61.5f);
        score = (ticks * 1234567L).ToString("N0");
        share = (seconds / 8).ToString("P1");
        standard = seconds.ToString("F2");
        pattern = string.Format("{0:0.00}", seconds);
        double far = ticks * 1e15 + 0.5;
        mixed = $"{ticks:D3}|{ticks:X4}|{ticks * -1000:#,##0}|{-seconds * 0.001f:F2}|{seconds:0.#}|{far:#,##0.00}|{ticks:00}|{seconds:N}|{(byte)ticks:x2}|{ticks * 1500000:#,##0,}|{seconds:#.##}";
        // Text only shown is plain C#: any format of .NET's, on each machine
        View(() => label.text = seconds.ToString("E2") + " " + seconds.ToString("C"));
    }

    // Racing/LapTracker.cs's: minutes and seconds, each with its zeros
    public static string FormatTime(float seconds)
    {
        int minutes = (int)(seconds / 60f);
        float rest = seconds - minutes * 60;
        return minutes.ToString("00") + ":" + rest.ToString("00.000");
    }
}
