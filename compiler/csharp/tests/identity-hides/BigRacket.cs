using PurrNet.Cheetah;

public partial class BigRacket : Racket
{
    [View]
    void ShowGuard() => handleGuard.SetActive(!raised);
}
