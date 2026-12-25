using PurrNet.Cheetah;

// `Events.Enabled` and `Events.Disabled`: each `[On<Events.Enabled>]` / `[On<Events.Disabled>]` is written as `OnEnable` and
// `OnDisable` are, with a copy for each turn on and off. On the Lamp's object, which the Switcher turns off and on
public class Glimmer : SimulatedIdentity
{
    public int lit;

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e) => lit += 1;

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e) => lit -= 1;
}
