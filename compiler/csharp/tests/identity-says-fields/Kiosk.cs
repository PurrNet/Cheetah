using PurrNet.Cheetah;

public interface ILabelled
{
    string Label { get; }
}

public class Kiosk : Booth, ILabelled
{
    public Ticket ticket;
    public override string Words() => $"{fee}";
    public override string Sign => $"{toll}";
    public string Label => $"{ticket}";
}
