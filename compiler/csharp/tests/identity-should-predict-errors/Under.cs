using PurrNet;
using PurrNet.Cheetah;

public class Under : Base
{
    [ShouldPredict] protected override bool Unmarked(PlayerID player) => true; // expect: PCS0501
    [Simulate] protected override bool Marked(PlayerID player) => true; // expect: PCS0501
}
