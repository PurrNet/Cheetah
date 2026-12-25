#include "Rows.h"

AMember::AMember()
{
	Shield = CreateDefaultSubobject<UShield>(TEXT("Shield"));
}

// Heard by each of them, which the handler goes through
void AMember::Answer(const FCall& Call)
{
	Log(Call);
}

void AMember::Log(const FCall& Call) const
{
	UE_LOG(LogTemp, Display, TEXT("%s of %d hears %d at %.2f"), *Name, Kind, Call.Number, GetActorLocation().X);
}

// One of those it goes through is itself, whose change isn't in the match before it ends
void AMember::Total()
{
	if (Match::Tick() != 2 || Kind != 2) return;
	Hp += 100;
	int32 All = 0, Again = 0;
	for (const AMember* One : Match::FindAll<AMember>())
	{
		const AMember* Found = One;
		All += One->Hp;
		Again += Found->Hp;
	}
	UE_LOG(LogTemp, Display, TEXT("%s counts %d, %d"), *Name, All, Again);
	Hp -= 100;
}

void AMember::Meet(FPlayerID Player)
{
	Marks.Add(Kind);
}

AMember* AWatch::Nearest(const FVector& To, int32 Kind) const
{
	AMember* Found = nullptr;
	float Least = 1000000;
	for (AMember* One : Match::FindAll<AMember>())
	{
		if (!One->IsKind(Kind) || One->Hp <= 0) continue;
		const float Far = FVector::DistSquared(One->GetActorLocation(), To);
		if (Far < Least)
		{
			Least = Far;
			Found = One;
		}
	}
	return Found;
}

int32 AWatch::Sum() const
{
	int32 All = 0;
	for (const AMember* One : Match::FindAll<AMember>())
	{
		for (const int32 Mark : One->Marks) All += Mark;
		for (const AMember* Other : Match::FindAll<AMember>()) // A loop in another, through the same
		{
			if (Other != One && Other->Kind == One->Kind) All += Other->Hp * One->Hp;
		}
		All += One->Shield->Left;
	}
	return All;
}

void AWatch::Look()
{
	if (Match::Tick() > 3) return;
	Best = Nearest(FVector(10, 1, 0), 1);
	if (Best) UE_LOG(LogTemp, Display, TEXT("nearest %s, %d, sum %d"), *Best->Name, Best->Hp, Sum());
	if (Best) Better();
	Change();
	Compare();
	if (Match::Tick() == 3) Match::Send(FCall{ .Number = 7 });
}

// Another Actor in no loop: what its change reads of it is what the change has
void AWatch::Better()
{
	Best->Hp = Best->Hp * 2 - Best->Kind;
	Best->bWell = Best->IsWell(Best->Kind);
	if (Best->Hurt(Best->Hp / 2) > 0) Best->SetActorLocation(Best->GetActorLocation() * Best->GetActorScale3D().X);
	UE_LOG(LogTemp, Display, TEXT("best has %d, %d"), Best->Hp, Best->bWell);
}

// What a round writes, it reads after
void AWatch::Change()
{
	for (AMember* One : Match::FindAll<AMember>())
	{
		One->Hp = One->Hp - One->Kind;
		if (One->Hurt(One->Kind) % 2 == 0) One->Name += TEXT("'");
		One->Marks.Add(One->Hp);
		One->Shield->Left -= One->Marks.Num();
		if (One->Next) One->Next->Hp += One->Kind; // One the loop has been at, or comes to
		One->SetActorLocation(One->GetActorLocation() + FVector(One->Kind, 0, 0));
	}
	for (APost* One : Match::FindAll<APost>())
	{
		One->SetActorLocation(One->GetActorLocation() * 2);
	}
}

// What the loop is at is another from there on, which has no row
void AWatch::Ends()
{
	if (Match::Tick() > 1) return;
	int32 All = 0;
	for (AMember* One : Match::FindAll<AMember>())
	{
		while (One->Next) One = One->Next;
		All = All * 10 + One->Kind;
	}
	UE_LOG(LogTemp, Display, TEXT("ends %d"), All);
}

// The same Actor by another name, which has no row
void AWatch::Compare()
{
	int32 Same = 0, All = 0;
	for (AMember* One : Match::FindAll<AMember>())
	{
		AMember* Found = One;
		All++;
		if (One->GetActorLocation() == Found->GetActorLocation() && One->GetActorScale3D() == Found->GetActorScale3D() && One->Hp == Found->Hp
			&& One->Kind == Found->Kind && One->Name == Found->Name && One->IsNear(Found->GetActorLocation(), 0.001f)) Same++;
		UE_LOG(LogTemp, Display, TEXT("%s %d shield %d marks %d at %.3f %.3f"), *One->Name, One->Hp, One->Shield->Left, One->Marks.Num(), One->GetActorLocation().X, One->GetActorLocation().Y);
	}
	for (APost* One : Match::FindAll<APost>()) UE_LOG(LogTemp, Display, TEXT("post at %.1f"), One->GetActorLocation().X);
	UE_LOG(LogTemp, Display, TEXT("%d of %d read the same"), Same, All);
}

// Only how many there are. Another system of the same tick may log beside it, so in a tick in which none does
void AWatch::Count()
{
	int32 All = 0;
	for (AMember* One : Match::FindAll<AMember>()) All++;
	if (Match::Tick() == 6) UE_LOG(LogTemp, Display, TEXT("%d of them"), All);
}

void AWatch::Ring(const FCall& Call)
{
	for (AMember* One : Match::FindAll<AMember>())
	{
		if (One->IsKind(2)) One->Hurt(Call.Number);
		UE_LOG(LogTemp, Display, TEXT("rung %d, %s has %d"), Call.Number, *One->Name, One->Hp);
	}
}
