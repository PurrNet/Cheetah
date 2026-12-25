using Godot;

// Keep the documented C# status read and transient GodotObjects in the same collection.
public partial class StatusExit : Node
{
    int frames;

    public override void _Process(double delta)
    {
        var runner = GetNode<Node>("/root/Purr");
        var status = runner.Get("status").AsGodotDictionary();
        if (!status.ContainsKey("verified_tick"))
        {
            GetTree().Quit(1);
            return;
        }
        if (++frames != 600) return;

        QueueWrappers(runner);
        // Put the collection immediately before teardown independent of the machine's GC budget.
        System.GC.Collect();
        GetTree().Quit();
    }

    static void QueueWrappers(Node runner)
    {
        for (int i = 0; i < 30000; i++)
        {
            _ = runner.Get("status").AsGodotDictionary();
            if (i % 100 == 0) _ = new InputEventKey();
        }
    }
}
