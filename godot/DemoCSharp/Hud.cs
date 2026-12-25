using Godot;

// The panel: shows the controls, and its button sends the Arena.Restart() command.
public partial class Hud : CanvasLayer
{
    [Export] public Arena Arena;

    public void OnRestartPressed()
    {
        if (Arena != null) Arena.Restart();
    }
}
