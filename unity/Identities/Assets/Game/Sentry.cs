using PurrNet.Cheetah;

namespace Identities
{
    // A state machine (the Sentries scene, made by Assets/Editor/SentriesSetup.cs; SentriesTests.cs plays it): Idle until
    // its 30th tick and again from its 120th, then Alert (raised as it enters, lowered as it leaves) for 30 ticks, then
    // Fire for 30 shots, then Idle. `mode` is an ordinary field: the [View] reads it as any other, every frame. What
    // PurrDiction's ViewEnter does is a Local handler of the field's change, or a [ViewCall] from a state's enter.
    public partial class Sentry : SimulatedIdentity
    {
        public enum Mode { Idle, Alert, Fire }

        public Mode mode;
        public int ticks, raised, lowered, shots;
        [Local] public Mode shown;
        [Local] public int changesShown; // This machine's: how often its [View] saw the mode change
        [Local] public int alertsHeard, sirens;
        [Local] public Mode alertFrom;

        static readonly StateMachine<Sentry, Mode> Machine = StateMachine<Sentry, Mode>.Of(s => s.mode)
            .State(Mode.Idle, simulate: s => s.Watch())
            .State(Mode.Alert, enter: s => s.Raise(), simulate: s => s.Aim(), exit: s => s.Lower())
            .State(Mode.Fire, simulate: s => s.Shoot());

        [Simulate]
        void Think()
        {
            ticks += 1;
            Machine.Run(this);
        }

        void Watch()
        {
            if (ticks == 30 || ticks == 120) mode = Mode.Alert;
        }

        void Raise()
        {
            raised += 1;
            Siren();
        }

        [ViewCall]
        void Siren() => sirens += 1;

        [OnChanged(nameof(mode)), Local]
        void Heard(Mode was, Mode now)
        {
            if (now != Mode.Alert) return;
            alertsHeard += 1;
            alertFrom = was;
        }

        void Aim()
        {
            if (Machine.TicksIn(this) >= 30) mode = Mode.Fire;
        }

        void Lower() => lowered += 1;

        void Shoot()
        {
            shots += 1;
            if (shots % 30 == 0) mode = Mode.Idle;
        }

        [View]
        void Show()
        {
            if (shown == mode) return;
            shown = mode;
            changesShown += 1;
        }
    }
}
