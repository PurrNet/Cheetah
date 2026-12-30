#include "Wrong.h"

void AShouter::Shout()
{
	FPing Ping;
	Ping.Number = Said;
	GetGameInstance()->GetSubsystem<UPurrMatch>()->SendPacket(Ping);
}

void AShouter::Whisper()
{
	FPing Ping;
	Match->SendPacket(Ping, OwnerId);
}

void AShouter::Says()
{
	FPing Ping;
	Match::Send(Ping);
}
