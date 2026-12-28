using PurrNet.Cheetah;

public class Champion : Racer
{
    // With no mark, marked again as the racer's, and with an order of its own
    protected override void Turn() { turns += 2; }
    [Simulate] protected override void Shoot() { steps = turns * 2; }
    [Simulate, Before("Turn")] protected override void Aim() { steps += 2; }
    protected override void Bonus() { turns += 4; }
    protected override void Hurt(Hit e) { turns -= e.amount * 2; }

    // The racer's own, by its name alone
    [Simulate, After("Count")] void Cheer() { steps += 3; }
}
