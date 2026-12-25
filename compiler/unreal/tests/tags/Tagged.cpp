#include "Tagged.h"

#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

void AFoe::Made()
{
	if (ActorHasTag(TEXT("Summoned"))) UE_LOG(LogTemp, Display, TEXT("%lld: %d is summoned, a boss %d"), Match::Tick(), Number, IsBoss());
}

void AFoe::Burn()
{
	if (!Tags.Contains(TEXT("on FIRE"))) return;
	Burned++;
	if (Burned < 3) return;
	Tags.Remove(ATorch::Burning);
	UE_LOG(LogTemp, Display, TEXT("%lld: %d is out, on fire %d"), Match::Tick(), Number, ActorHasTag(ATorch::Burning));
}

void AFoe::Join(FPlayerID Sender, FName Side)
{
	Clans.Add(Clan);
	Likes.FindOrAdd(Side)++;
	Joined(Side, Clan);
	Clan = Side;
	if (Side == TEXT("DEN")) Tags.Add(TEXT("Boss"));
}

void ATorch::Count(const TCHAR* When)
{
	TArray<AActor*> Foes, Bosses, Burnt, Big;
	UGameplayStatics::GetAllActorsOfClass(this, AFoe::StaticClass(), Foes);
	UGameplayStatics::GetAllActorsWithTag(GetWorld(), TEXT("Boss"), Bosses);
	UGameplayStatics::GetAllActorsWithTag(this, Burning, Burnt);
	UGameplayStatics::GetAllActorsOfClassWithTag(this, AFoeBig::StaticClass(), TEXT("boss"), Big);
	UE_LOG(LogTemp, Display, TEXT("%lld: %s: %d foes, %d bosses, %d burn, %d big ones"), Match::Tick(), When, Foes.Num(), Bosses.Num(), Burnt.Num(), Big.Num());
}

void ATorch::Work()
{
	const int64 Now = Match::Tick();
	if (Now == 2)
	{
		Count(TEXT("first"));
		AActor* Any = UGameplayStatics::GetActorOfClass(this, AFoeBig::StaticClass());
		Watched = Cast<AFoe>(Any);
		if (Watched && Watched->ActorHasTag(TEXT("Boss")))
		{
			Watched->Tags.AddUnique(Burning);
			UE_LOG(LogTemp, Display, TEXT("%d burns %d"), Watched->Number, Watched->ActorHasTag(Burning));
		}
		TArray<AActor*> Bosses;
		UGameplayStatics::GetAllActorsWithTag(this, TEXT("Boss"), Bosses);
		Kept = Bosses.Num();
		Tags.Add(TEXT("Boss"));
	}
	if (Now == 3)
	{
		Count(TEXT("one burns"));
		UE_LOG(LogTemp, Display, TEXT("kept %d, and is one itself %d"), Kept, ActorHasTag(TEXT("Boss")));
		AFoe* Made = Match::Spawn<AFoe>(FVector(0, 0, 100));
		Made->Number = 9;
		Made->Tags.Add(TEXT("Summoned"));
		Made->Tags.Add(TEXT("Boss"));
	}
	if (Now == 5) Count(TEXT("one more"));
	if (Now == 6)
	{
		int32 Sum = 0;
		for (TActorIterator<AFoe> It(GetWorld()); It; ++It)
		{
			if (It->IsBoss()) continue;
			Sum += It->Number;
			AFoe* Foe = *It;
			Foe->Tags.Add(TEXT("Boss"));
		}
		for (AFoeBig* Foe : TActorRange<AFoeBig>(GetWorld())) Sum += Foe->Number * 100;
		for (TActorIterator<AActor> It(GetWorld(), AFoeBig::StaticClass()); It; ++It) Sum += It->ActorHasTag(TEXT("Boss")) * 10000;
		UE_LOG(LogTemp, Display, TEXT("summed %d, none %d"), Sum, ActorHasTag(NAME_None));
	}
	if (Now == 7) Count(TEXT("all bosses"));
}
