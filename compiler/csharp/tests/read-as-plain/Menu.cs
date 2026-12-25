using System.Collections.Generic;
using System.Linq;
using UnityEngine;

// Plain C# the simulation never runs, which the lowering reads as it is written: the same forms, under names the
// simulation's code has too.
public class Menu : MonoBehaviour
{
    readonly List<string> entries = new List<string>();
    int chosen;

    void Update()
    {
        Step();
        chosen = Heavy(entries) + Of(chosen);
    }

    void Step() => entries.RemoveAll(IsShort);

    int Heavy(List<string> names) => names.Count(IsLong);

    bool IsLong(string name) => name.Length > 4;

    bool IsShort(string name) => !IsLong(name);

    int Of(int phase)
    {
        int With(int more) => chosen + more;
        switch (phase)
        {
            case 0:
                return With(1);
            case 1:
                goto case 0;
            default:
                goto case 1;
        }
    }
}
