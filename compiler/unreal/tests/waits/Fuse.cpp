#include "Fuse.h"

void ATarget::Hurt(int32 By)
{
	Hp -= By;
	Flash(2); // This Actor's, whoever called
}

FMatchTask ATarget::Flash(int32 Times)
{
	for (int32 I = 0; I < Times; I++)
	{
		Flashes++;
		UE_LOG(LogTemp, Display, TEXT("flash %d at %d"), Flashes, Match::Tick());
		co_await Match::NextTick();
	}
}

void AFuse::Start()
{
	Target = Match::Spawn<ATarget>(GetActorLocation());
	Send(FLit{.Rounds = 3});
	Sound();
}

void AFuse::Step()
{
	Age++;
	if (Age == 1)
	{
		Counting = CountUp();
		Twice();
		UE_LOG(LogTemp, Display, TEXT("count is %d already, running %d"), Count, Counting.IsRunning() ? 1 : 0);
	}
	if (Age == 2 && Target)
	{
		Target->Hurt(3);
		Target->Flash(1);
		Drain(Target);
	}
	if (Age == 5)
	{
		Counting.Cancel();
		UE_LOG(LogTemp, Display, TEXT("stopped at %d, running %d"), Count, Counting.IsRunning() ? 1 : 0);
	}
	if (Age == 6) bReady = true;
}

FMatchTask AFuse::CountUp()
{
	while (true)
	{
		Count++;
		co_await Match::NextTick();
	}
}

FMatchTask AFuse::Burn(const FLit& Lit)
{
	UE_LOG(LogTemp, Display, TEXT("lit at %d"), Match::Tick());
	co_await Match::Wait(Pause);
	co_await Match::WaitUntil([this] { return bReady; });
	UE_LOG(LogTemp, Display, TEXT("ready at %d with %d"), Match::Tick(), Lit.Rounds);
}

FMatchTask AFuse::Reload(int32 Rounds)
{
	if (Rounds <= 0) co_return;
	Rounds += 1;
	co_await Match::Wait(0.05f);
	co_await Match::Wait(0);
	co_await Match::Wait(Pause * 0.5f);
	UE_LOG(LogTemp, Display, TEXT("reloaded %d at %d"), Rounds, Match::Tick());
}

FMatchTask AFuse::Twice()
{
	co_await Reload(0);
	co_await Reload(4);
	FMatchTask Again = Reload(5);
	co_await Match::WaitWhile([&]
	{
		if (Asked++ > 100) return false;
		return Again.IsRunning();
	});
	co_await Match::WaitUntil([this] { return Asked > 0; }); // Which is so already, and takes a tick all the same
	UE_LOG(LogTemp, Display, TEXT("twice at %d"), Match::Tick());
}

FMatchTask AFuse::Drain(ATarget* From)
{
	co_await Match::NextTick();
	From->Hp -= 1;
	UE_LOG(LogTemp, Display, TEXT("drained to %d"), From->Hp);
}

FMatchTask AFuse::Sound()
{
	co_await Match::NextTick();
	UE_LOG(LogTemp, Display, TEXT("quiet"));
}

FMatchTask ALoudFuse::Sound()
{
	co_await Match::NextTick();
	UE_LOG(LogTemp, Display, TEXT("loud"));
}
