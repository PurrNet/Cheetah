// Values plain C# isn't shown (a `Lot<int>`), read in methods the match calls without naming their class: through an
// interface, an abstract method, a property of either and a state class's method. Nothing is said of those; what
// plain C# calls the same way is said, and so is a method nothing here calls, which a button of the Inspector may.

using PurrNet.Cheetah;

namespace Reach
{
    // One class for each kind of value, which the match has none of
    public class Lot<T>
    {
        readonly T[] all;
        public Lot(params T[] all) => this.all = all;
        public ref T this[int at] => ref all[at];
        public int Length => all.Length;
    }

    public interface IHurt
    {
        int Left { get; }
        void Damage(int amount);
    }

    public interface IOpened<T>
    {
        void Open(T by);
    }

    public abstract class Gun : SimulatedIdentity
    {
        public int shots;

        [Simulate]
        void Fire()
        {
            shots += Shots() + Extra(shots);
            foreach (var hurt in FindObjectsByType<Door>(UnityEngine.FindObjectsSortMode.None)) Hit(hurt);
        }

        static void Hit(IHurt hurt)
        {
            if (hurt.Left > 0) hurt.Damage(1);
        }

        protected abstract int Shots();
        protected virtual int Extra(int fired) => 0;
        public abstract int Loaded();
    }

    public class Burst : Gun
    {
        public Lot<int> pattern = new Lot<int>(3, 1);
        public Lot<int> extra = new Lot<int>(1);
        public Lot<int> loaded = new Lot<int>(1);

        protected override int Shots() => pattern[0];
        protected override int Extra(int fired) => extra[0] + fired;
        public override int Loaded() => loaded[0]; // The panel below calls it, through the Gun
    }

    public class Door : SimulatedIdentity, IHurt, IOpened<int>
    {
        public Lot<int> boards = new Lot<int>(5, 5);
        public Lot<int> hinges = new Lot<int>(2);
        public Lot<int> keys = new Lot<int>(1);
        public Lot<int> bells = new Lot<int>(1);
        public Lot<int> lamps = new Lot<int>(1);
        public Lot<int> knocks = new Lot<int>(1);
        public Lot<int> planks = new Lot<int>(1);
        public DoorState state = new Shut();
        [Local] public int heard;

        int IHurt.Left => boards[0];
        public void Damage(int amount) => boards[1] -= amount;
        public void Open(int by) => knocks[0] += by;

        [Simulate]
        void Tick()
        {
            state.Tick(this);
            Knock(this);
            View(() => heard = Rings());
        }
        void Purr__Once0() => heard = Rings(); // ...as the package's generator writes that line back

        static void Knock<T>(T on) where T : IOpened<int> => on.Open(1);

        void OnValidate() => Plane();
        void Plane() => planks[0] = 1;                      // The editor's message's alone
        public void Creak() => hinges[0]++;                 // A state's alone
        public int Rings() => bells[0];                     // A View's line, which is plain C#
        public void Unlock() => keys[0]++;                  // Nothing of this assembly's
        public int Lit() => lamps[0];                       // A state's, and a plain script's
    }

    public abstract class DoorState
    {
        public abstract void Tick(Door door);
    }

    public class Shut : DoorState
    {
        public override void Tick(Door door)
        {
            door.Creak();
            if (door.hinges[0] > 9 && door.Lit() > 0) door.state = new Ajar();
        }
    }

    public class Ajar : DoorState
    {
        public override void Tick(Door door) => Step(door.hinges, door);

        static void Step(Lot<int> hinges, Door door)
        {
            if (door.hinges[0] > hinges.Length) door.Creak();
        }
    }

    public class DoorPanel : UnityEngine.MonoBehaviour
    {
        public Door door;
        public Gun gun;
        int read;

        void Update() => read = door.Lit() + gun.Loaded();
    }
}
