namespace Stores
{
    public static class Sizes
    {
        public const int Room = 12;
        public static readonly Crate Full = new Crate(30);
    }

    public enum Kind { None, Wood, Iron }

    public struct Crate
    {
        const int Least = 2;

        public int room = Sizes.Room + Least;
        public Kind kind = Kind.Iron;
        public int held;

        public Crate() { }
        public Crate(int held) => this.held = held;

        public int Sum() => room * 100 + (int)kind * 10 + held + (held < 30 ? 0 : 1);
    }

    public struct Box<T>
    {
        public int count = 2;
        public T value;

        public Box() { }

        public int Sum(int more) => count + more;
    }
}
