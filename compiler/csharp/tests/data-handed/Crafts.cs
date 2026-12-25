using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

[Serializable]
public class Part
{
    public int size;
    public int wear;
}

[Serializable]
public class Tool
{
    public Part head;
    public int made;

    public Tool(Part head, int made)
    {
        this.head = head;
        this.made = made;
    }
}

public class Crafts : SimulatedIdentity
{
    List<Part> parts = new List<Part>();
    List<Tool> tools = new List<Tool>();
    Dictionary<int, Part> bySize = new Dictionary<int, Part>();
    public int ticks;
    public int built;
    public int sum;

    static void Shelve(List<Part> shelf, Part part) => shelf.Add(part);

    // Handed on by a constructor
    void Build(Part head)
    {
        if (head.size > 2) tools.Add(new Tool(head, ticks));
        else bySize[head.size] = head;
        built++;
    }

    [Simulate]
    void Tick()
    {
        ticks++;
        Shelve(parts, new Part { size = ticks * 5 % 7 });
        Build(new Part { size = ticks * 3 % 8, wear = 1 });
        if (parts.Count > 3)
        {
            Build(parts[1]);
            parts.RemoveAt(1);
        }
        foreach (var tool in tools) tool.head.wear += tool.made % 2;
        if (tools.Count > 5) tools.RemoveAt(0);
        sum = 0;
        foreach (var tool in tools) sum = (sum * 7 + tool.head.size * 3 + tool.head.wear + tool.made) % 100003;
        foreach (var part in parts) sum = (sum * 7 + part.size) % 100003;
        foreach (var pair in bySize) sum = (sum * 7 + pair.Key + pair.Value.wear) % 100003;
    }
}
