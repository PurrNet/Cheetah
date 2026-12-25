namespace Yard
{
    // How the Wheels scene's cars are driven, by the step: the match's (Driver) and its twin on Unity's own physics
    // (UnityDriver) the same, so what each comes to is comparable. At rest at first, then gas, then gas in a turn, then
    // the brakes until it stands.
    public static class Course
    {
        public const int Rests = 80, Turns = 180, Brakes = 280;

        public static float Motor(int step) => step > Rests && step <= Brakes ? 600 : 0;
        public static float Steer(int step) => step > Turns && step <= Brakes ? 8 : 0;
        public static float Brake(int step) => step > Brakes ? 1500 : 0;
    }
}
