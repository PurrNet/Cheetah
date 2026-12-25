using System.Globalization;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;

// Text the simulation keeps, in forms it has not got, each with what to write (tests/identity-lists has what it
// runs): its text is the same characters on every machine, so a format that is a country's is refused.
public class Worded : SimulatedIdentity
{
    public string line = "";
    public string pattern = "{0}";
    public int count;
    public float ratio;
    public bool ready;

    int Next()
    {
        count += 1;
        return count;
    }

    StringBuilder Fresh() => new StringBuilder();

    [Simulate]
    void Formats()
    {
        // Forms the simulation's text has not got, each by its name (identity-number-formats has
        // what it writes): a country's money, an exponent, a number's first digits, a pattern with text, a percent or
        // a section for negatives in it, more decimals than a float has, and a whole number's format of a float
        line = ratio.ToString("C"); // expect: PCS0552
        line = ratio.ToString("E2"); // expect: PCS0552
        line = ratio.ToString("G3"); // expect: PCS0552
        line = ratio.ToString("0.0 m"); // expect: PCS0552
        line = ratio.ToString("0%"); // expect: PCS0552
        line = ratio.ToString("#;(#)"); // expect: PCS0552
        line = $"{ratio:F12}"; // expect: PCS0552
        line = ratio.ToString("D2"); // expect: PCS0552
        // A format of what is no number
        line = string.Format("{0:F1}", ready); // expect: PCS0552
        // A country's way of writing a number
        line = ratio.ToString(CultureInfo.CurrentCulture); // expect: PCS0552
        line = count.ToString("N0", new CultureInfo("de-DE")); // expect: PCS0552
        // A format is a constant, written where it is used
        line = ratio.ToString(pattern); // expect: PCS0552
        line = string.Format(pattern, count); // expect: PCS0552
        // Its values, one by one, each named by the format
        line = string.Format("{0} {1}", new object[] { count, ratio }); // expect: PCS0552
        line = string.Format("{0} {2}", count, ratio); // expect: PCS0552
        line = string.Format("{0,8}", count); // expect: PCS0147
        line = string.Format("{0} {0}", Next()); // expect: PCS0552
        line = string.Format("{0:D2}", ready ? "12".Length : 0); // expect: PCS0552
    }

    [Simulate]
    void Builders()
    {
        var sb = new StringBuilder();
        // What a StringBuilder has, each a statement of its own, on one kept in a local or a field
        sb.Insert(0, "x"); // expect: PCS0552
        line = sb.Append(count).ToString(); // expect: PCS0552
        count = sb.Replace("a", "b").Length; // expect: PCS0552
        Fresh().Append(count); // expect: PCS0552
        sb.AppendFormat("{0:D2}", ready ? "12".Length : 0); // expect: PCS0552
        line = sb.ToString();
    }
}
