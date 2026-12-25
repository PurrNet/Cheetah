#include "Damageable.h"

#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

bool IDamageable::IsDown() const
{
	return Health() <= Armor();
}

void AStrongbox::TakeHit(int32 Amount, AGunner* From)
{
	Hp -= Amount;
	Dents += From && From->Force > 2 ? 2 : 1;
}

void AStrongbox::Flash(int32 Times)
{
	Flashes += Times;
}

bool AStrongbox::Lift(float By, float& Left)
{
	Raised += By;
	Left = Weight() - Raised;
	return Left <= 0;
}

void AGunner::Shows(const TScriptInterface<IDamageable>& What, int32 By)
{
	Struck += By;
	Answered = What ? FString::Printf(TEXT("%s has %d"), *GetNameSafe(What.GetObject()), What->Health()) : TEXT("nothing");
}

void AGunner::Fire()
{
	if (Match::Tick() != 3)
	{
		return;
	}
	Work();
	Parts();
	for (const int32 One : Said)
	{
		UE_LOG(LogTemp, Display, TEXT("%d"), One);
	}
}

void AWatchman::Hold()
{
	if (Match::Tick() == 2)
	{
		Take();
	}
}

void AWatchman::Take()
{
	Own = Shield; // A component of its own
	Own->TakeHit(1, nullptr);
	if (ICarried* Found = FindComponentByInterface<ICarried>())
	{
		Found->TakeHit(1, nullptr);
	}
	UE_LOG(LogTemp, Display, TEXT("holds %d of %d, %d"), Own->Health(), Shield->Left, Own->IsDown() ? 1 : 0);
}

// A component's: a Cast of its Actor isn't one, and its Actor finds it
void AGunner::Parts()
{
	for (ASimulatedActor* Any : Everyone)
	{
		AWatchman* Guard = Cast<AWatchman>(Any);
		if (!Guard)
		{
			continue;
		}
		Say(Cast<IDamageable>(Guard->Shield) ? 1 : 0);
		if (IDamageable* It = Guard->FindComponentByInterface<IDamageable>())
		{
			It->TakeHit(3, this);
			IDamageable::Execute_Mend(Guard->Shield, 2);
			Say(It->Health());
			Say(Cast<AWatchman>(It) ? 1 : 0); // It's the shield, and no guard
			if (UBuckler* Shield = Cast<UBuckler>(It))
			{
				float Rest = 0;
				Say(Shield->Lift(1, Rest) ? 1 : 0);
				Say(FMath::RoundToInt(Rest * 10));
				Say(Shield->Implements<UCarried>() ? 1 : 0);
			}
		}
		Say(Guard->Implements<UDamageable>() ? 1 : 0);
		Say(UKismetSystemLibrary::DoesImplementInterface(Guard->Shield, UDamageable::StaticClass()) ? 1 : 0);
	}
}

TScriptInterface<IDamageable> AGunner::Weakest() const
{
	TScriptInterface<IDamageable> Best;
	for (const TScriptInterface<IDamageable>& One : All)
	{
		if (One && (!Best || One->Health() < Best->Health()))
		{
			Best = One;
		}
	}
	return Best;
}

// Everything code does with one, in the match and in Unreal
void AGunner::Work()
{
	// By a field, and by each of a list
	if (Target)
	{
		Shots++;
		Target->TakeHit(5, this);
		Say(Target->Health());
	}
	for (const TScriptInterface<IDamageable>& One : All)
	{
		One->TakeHit(4, this);
		One->Flash(Shots++);
		Say(One->Health() * 100 + One->Armor());
		Say(One->IsDown() ? 1 : 0);
	}
	Say(Weigh(First(), 3));
	Say(Weigh(nullptr, 3));

	// Out of any Actor: a Cast, a question, and Unreal's own ways to ask
	for (ASimulatedActor* Any : Everyone)
	{
		if (IDamageable* It = Cast<IDamageable>(Any))
		{
			It->TakeHit(2, nullptr);
			Shots += It->Health() > 10 ? 1 : 0;
			Strike(*It);
			if (const AStrongbox* Crate = Cast<AStrongbox>(It))
			{
				Say(Crate->Dents);
			}
		}
		Say(Any->Implements<UDamageable>() ? 7 : 8);
		Say(UKismetSystemLibrary::DoesImplementInterface(Any, UCarried::StaticClass()) ? 1 : 0);
		if (Any->GetClass()->ImplementsInterface(UDamageable::StaticClass()))
		{
			IDamageable::Execute_Mend(Any, 3); // Nothing, for one that says nothing of it
			Say(IDamageable::Execute_Worth(Any, true) + IDamageable::Execute_Worth(Any, false));
		}
		if (ICarried* Load = Cast<ICarried>(Any))
		{
			float Left = 0;
			const bool bUp = Load->Lift(3, Left);
			Say(bUp ? 1 : 0);
			Say(FMath::RoundToInt(Left * 10 + Load->Weight()));
			Say(Load->IsDown() ? 1 : 0); // The other's, by it
		}
	}
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsWithInterface(this, UDamageable::StaticClass(), Found);
	Say(Found.Num());

	// Kept, compared, cleared and given
	const TScriptInterface<IDamageable> Weak = Weakest();
	Say(Weak ? Weak->Health() : -1);
	Say(Weak == Target ? 1 : 0);
	Say(Weak.GetObject() == Target.GetObject() ? 1 : 0);
	Known.Add(4, Weak);
	if (const TScriptInterface<IDamageable>* Held = Known.Find(4))
	{
		(*Held)->TakeHit(1, this);
		Say((*Held)->Health());
	}
	if (ABrawler* Fighter = Cast<ABrawler>(Weak.GetObject()))
	{
		Say(Fighter->Hits);
	}
	Target = nullptr;
	Say(Target ? 1 : 0);
	Target = this; // It answers to nothing
	Say(Target.GetInterface() ? 1 : 0);
	if (All.Num() > 1)
	{
		Target = All[1];
		Say(Target->Health());
		Target.SetObject(All[0].GetObject());
		Target.SetInterface(All[0].GetInterface());
		Say(Target->Health());
	}
	Say(IDamageable::Least(4, 9));
}
