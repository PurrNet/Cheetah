#include "Counter.h"

void ABase::Beat() { Beats++; }

void ABase::Ask(FPlayerID Sender, const TArray<int32>& All, EStep To)
{
	Asked = All[0] * 100 + static_cast<int32>(To);
	Asker = Sender;
}

void AMark::Take(const FPoke& P)
{
	Poked -= P.By;
	Heard += P.Why;
}

void AMark::Ring(const FBell& B) { Heard = FString::Printf(TEXT("%s bell %d"), *Heard, B.Rung); }

void AMark::Nudge(const FVector& By)
{
	SetActorLocation(GetActorLocation() + By);
	Poked++;
}

void ACounter::Start()
{
	Mark = Match::Spawn<AMark>(FVector::ZeroVector, FRotator(0, 90, 0));
	Mark->Poked = 15;
	Mark->SetActorLocation(FVector(1, 2, 3));
	Numbers = {4, 5, 6};
}

int32 ACounter::Sum(int32 From, int32 To) const
{
	int32 All = 0;
	while (From <= To)
	{
		All += From;
		From++;
	}
	return All;
}

void ACounter::Say(const FString& What, const FVector& V)
{
	UE_LOG(LogTemp, Display, TEXT("%s %.2f %.2f %.2f"), *What, V.X, V.Y, V.Z);
}

void ACounter::Tell(FPlayerID Sender, const TArray<int32>& All, EStep To, ASimulatedActor* Of, const FVector& At, bool bYes, float Share, const FString& Why)
{
	By = Sender;
	Numbers = All;
	Whom = Of;
	Told = FString::Printf(TEXT("%d %d %.2f %d %.1f '%s'"), To == EStep::Second, IsValid(Of), At.Y, bYes, Share, *Why);
}

void ACounter::Aim(FPlayerID Sender, const FAim& Where, int32 After)
{
	Aimed = Where.Power * 10000 + int32(Where.At.Z) * 100 + (Where.bHard ? 10 : 0) + (Where.Step == EStep::Last ? 1 : 0) + After * 100000;
}

void ACounter::AimAll(FPlayerID Sender, const TArray<FAim>& All)
{
	Aimed = All.Num() * 1000;
	for (const FAim& One : All) Aimed += One.Power * 10 + (One.bHard ? 1 : 0) + (One.Step == EStep::Last ? 100 : 0);
}

void ACounter::Choose()
{
	if (Match::Tick() == 3)
	{
		// Of none, nothing is made
		Made = Match::Spawn(Thing, FVector(1, 1, 1));
		Made->Beats = 50;
		UE_LOG(LogTemp, Display, TEXT("of none %d %d"), Made != nullptr, Thing == nullptr);
		Things.Add(AMark::StaticClass());
		TSubclassOf<AMark> Only = AMark::StaticClass();
		Thing = Things[0];
		AMark* Own = Match::Spawn(Only, FVector(7, 7, 7));
		Own->Heard = TEXT("chosen");
	}
	if (Match::Tick() == 4)
	{
		Made = Match::Spawn<ABase>(Thing, FTransform(FVector(4, 5, 6)));
		Made->Beats = 70;
		if (Thing && Made) UE_LOG(LogTemp, Display, TEXT("one is on its way"));
	}
	if (Match::Tick() == 6)
	{
		const AMark* Is = Cast<AMark>(Made);
		UE_LOG(LogTemp, Display, TEXT("made %d %d by %d"), IsValid(Is), Made->Beats, Thing == AMark::StaticClass());
		Say(TEXT("at"), Made->GetActorLocation());
		for (const AMark* One : Match::FindAll<AMark>())
		{
			if (One != Made && One != Mark) Say(One->Heard, One->GetActorLocation());
		}
		// Set by any of its names
		ABase* Kept = Match::Spawn<ABase>(FVector(9, 0, 0));
		Named = Kept;
		Named->Beats = 500;
		ABase* Third = Named;
		Third->SetActorLocation(FVector(9, 9, 9));
	}
	if (Match::Tick() == 7)
	{
		UE_LOG(LogTemp, Display, TEXT("by another name %d"), Named->Beats >= 500);
		Say(TEXT("at"), Named->GetActorLocation());
	}
}

void ACounter::Run()
{
	if (Match::Tick() == 2)
	{
		// C++'s: to zero, and by the wider type
		int32 A = -7;
		float F = A / 2;
		UE_LOG(LogTemp, Display, TEXT("divided %.2f %.2f %d %d"), F, A / 2.0f, A % 3, static_cast<int32>(-2.9f));
		int32 Scaled = 5;
		Scaled *= 1.5f;
		uint8 Small = 250;
		Small += 10;
		UE_LOG(LogTemp, Display, TEXT("kept %d %d %d %d"), Scaled, Small, 1 << 4 | 3, (6 & 3) == 2 ? 1 : 0);
		UE_LOG(LogTemp, Display, TEXT("enum %d %d"), static_cast<int32>(Step), Step == EStep::Last);
		double Wide = 0.1;
		Wide += Half;
		UE_LOG(LogTemp, Display, TEXT("wide %.3f"), Wide);
		const int32 Low = 2, High = Low + 3, Unset{};
		UE_LOG(LogTemp, Display, TEXT("on one line %d %d %d"), Low, High, Unset);
		int32 Walked = 1;
		for (; Walked < 4; Walked++) { }
		int32 Rounds = 0;
		for (;;)
		{
			Rounds++;
			if (Rounds == 3) break;
		}
		UE_LOG(LogTemp, Display, TEXT("a for's parts left out %d %d"), Walked, Rounds);
		// A call that changes another Actor and returns a value, in a line, alone, and twice in one sum
		const int32 Left = Mark->Spend(3);
		Mark->Spend(1);
		const int32 Both = Mark->Spend(1) + Mark->Spend(1);
		UE_LOG(LogTemp, Display, TEXT("spent %d %d %d"), Left, Both, Mark->Poked);

		// FRotator: pitch, yaw, roll, as FRotationMatrix has them
		Say(TEXT("yaw"), FRotator(0, 90, 0).Vector());
		Say(TEXT("pitch"), FRotator(90, 0, 0).Vector());
		Say(TEXT("roll"), FRotator(0, 0, 90).Quaternion().GetUpVector());
		Say(TEXT("all"), FRotator(30, 45, 60).Quaternion().GetRightVector());
		Say(TEXT("cross"), FVector(1, 0, 0) ^ FVector(0, 1, 0));
		Say(TEXT("normal"), FVector(0, 3, 4).GetSafeNormal());
		Say(TEXT("mark"), Mark->GetActorLocation());
		Say(TEXT("mark's right"), Mark->GetActorRightVector());

		int32 Total = 0;
		for (int32 N : Numbers) Total = Total * 10 + N;
		for (int32 I = Numbers.Num() - 1; I >= 0; --I) Total += Numbers[I];
		UE_LOG(LogTemp, Display, TEXT("list %d last %d sum %d"), Total, Numbers.Last(), Sum(1, 4));

		Mark->Nudge(FVector(0, 0, 7));
		Mark->Skip(100);
		Mark->Send(FPoke{.By = 3, .Why = TEXT("ow")});
		Match::Send(FBell{.Rung = 9});
		SetActorLocation(FVector(10, 0, 0));
		SetActorRotation(FRotator(0, 90, 0));
		AddActorLocalOffset(FVector(5, 0, 0));
	}
	else if (Match::Tick() == 4)
	{
		Say(TEXT("moved"), GetActorLocation());
		Say(TEXT("nudged"), Mark->GetActorLocation());
		UE_LOG(LogTemp, Display, TEXT("mark %d '%s' old %d"), Mark->Poked, *Mark->Heard, Mark->Beats > 100);
		Mark->Destroy();
	}
	else if (Match::Tick() == 6)
	{
		int32 Found = 0;
		for (auto* M : Match::FindAll<AMark>()) Found += M->Poked;
		UE_LOG(LogTemp, Display, TEXT("gone %d %d %d"), Mark == nullptr, IsValid(Mark) ? 1 : 0, Found);
		UE_LOG(LogTemp, Display, TEXT("beats %d of %d"), Beats, Match::Tick());
	}
}
