// Arrays, which plain C# isn't shown, read in methods the match calls without naming their class: through an interface,
// an abstract method, a property of either and a state class's method. Nothing is said of those; what plain C# calls the
// same way is said, and so is a method nothing here calls, which a button of the Inspector may.

using PurrNet.Cheetah;

namespace Reach
{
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
        public int[] pattern = { 3, 1 };
        public int[] extra = { 1 };
        public int[] loaded = { 1 };

        protected override int Shots() => pattern[0];
        protected override int Extra(int fired) => extra[0] + fired;
        public override int Loaded() => loaded[0]; // The panel below calls it, through the Gun
    }

    public class Door : SimulatedIdentity, IHurt, IOpened<int>
    {
        public int[] boards = { 5, 5 };
        public int[] hinges = { 2 };
        public int[] keys = { 1 };
        public int[] bells = { 1 };
        public int[] lamps = { 1 };
        public int[] knocks = { 1 };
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

        static void Step(int[] hinges, Door door)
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
