using PurrNet.Cheetah;

// The shapes compiler/tests/e2e/identity_statics_run_test.c times: a read of the manager through `Instance` by each
// of many entities, as written here and behind the usual test (ViaGuard.cs), beside the same read of a singleton
// written by hand (`ByHand`, Game.cs) and a method that reads nothing (`ByNothing`).
public class ViaInstance : SimulatedIdentity
{
    public int seen;

    [Simulate]
    void Read() => seen += Manager.Instance.score; // expect: PCS0938
}
