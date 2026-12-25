using System.Threading.Tasks;
using PurrNet.Cheetah;

[assembly: Settings(authenticator = typeof(NoDoor))] // expect: PCS0596

public class NoDoor
{
}
