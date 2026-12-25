#include "Armory.h"

int32 UArmoryItem::Upgrades() const
{
	int32 Count = 0;
	for (const UArmoryItem* At = Upgrade; At; At = At->Upgrade)
	{
		Count++;
	}
	return Count;
}

void UArmoryItem::Tally(int32& Sum, int32 More) const
{
	Sum += More;
}

float UArmoryGun::Damage(int32 Held) const
{
	float Most = 0;
	for (const FCharge& Charge : Charges)
	{
		if (Charge.Ticks > Held)
		{
			break;
		}
		Most = Charge.Damage;
	}
	return Most;
}

void ABuyer::Think()
{
	if (Match::Tick() != 2)
	{
		return;
	}
	Work();
	Fire();
	for (const FString& Line : Said)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
	}
}

void ABuyer::Work()
{
	Reads();
	Guns();
	Shops();
}

void ABuyer::Reads()
{
	if (!Item)
	{
		Say(FString::Printf(TEXT("%s has no item"), *GetNameSafe(Gun)));
		return;
	}
	Say(FString::Printf(TEXT("%s: %s costs %d and weighs %.1f"), *Item->GetName(), *Item->Title, Item->Price, Item->Weight));
	Say(FString::Printf(TEXT("%s, two for %d, upgrades %d, affordable %d"), *Item->Kind(), Item->Cost(2), Item->Upgrades(), Item->Affordable(Gold)));
	const UArmoryItem* Next = Item->Upgrade ? Item->Upgrade.Get() : Item.Get();
	Say(FString::Printf(TEXT("next %s, the same %d, a badge %d, alike %d"), *Next->GetName(), Next == Item, IsValid(Badge), Badge == Other));
	int32 Sum = 0;
	Item->Tally(Sum, 3);
	Next->Tally(Sum, 10);
	Say(FString::Printf(TEXT("tallied %d, parts %d"), Sum, Item->Parts.Num()));
	for (const FPart& Part : Item->Parts)
	{
		Say(FString::Printf(TEXT("a part %s of %d"), *Part.Title, Part.Count));
	}
}

void ABuyer::Guns()
{
	const UArmoryGun* AsGun = Cast<UArmoryGun>(Item);
	Say(FString::Printf(TEXT("a gun %d, a bow %d, a potion %d"), AsGun != nullptr, Item->IsA<UArmoryBow>(), Item->IsA(UArmoryPotion::StaticClass())));
	if (const UArmoryPotion* Potion = Cast<UArmoryPotion>(Item))
	{
		Say(FString::Printf(TEXT("sips %d"), Potion->Uses));
	}
	if (!AsGun)
	{
		return;
	}
	Say(FString::Printf(TEXT("shots %d, two hands %d, damage %.1f, first %.1f, muzzle %.0f"), AsGun->Uses, AsGun->Grip == EGrip::TwoHands, AsGun->Damage(20),
		AsGun->Charges[0].Damage, AsGun->Muzzle.X));
	TArray<FCharge> Mine = AsGun->Charges;
	Mine[0].Damage = 1;
	Say(FString::Printf(TEXT("a copy %.1f, the asset's %.1f, past the end %.1f"), Mine[0].Damage, AsGun->Charges[0].Damage, AsGun->Charges.IsValidIndex(9) ? AsGun->Charges[9].Damage : -1.0f));
}

void ABuyer::Shops()
{
	int32 Total = 0;
	for (const UArmoryItem* One : Shop)
	{
		Total += One->Cost(1);
	}

	int32 Most = 0;
	for (int32 At = 0; At < Shop.Num(); At++)
	{
		if (Shop[At]->Price > Shop[Most]->Price)
		{
			Most = At;
		}
	}
	Shop.Sort([](const UArmoryItem& A, const UArmoryItem& B) { return A.Price < B.Price; });
	Say(FString::Printf(TEXT("a shop of %d, all for %d, the dearest was %d, now %s first"), Shop.Num(), Total, Most, *Shop[0]->Title));
	Buy(Shop[0], 2);
	Buy(Shop.Last(), 1);
}

void ABuyer::Buy(UArmoryItem* What, int32 Count)
{
	const int32 Cost = What ? What->Cost(Count) : 0;
	if (!What || Cost > Gold)
	{
		Say(TEXT("no sale"));
		return;
	}
	Gold -= Cost;
	Bag.FindOrAdd(What) += Count;
	Gun = Cast<UArmoryGun>(What);
	Say(FString::Printf(TEXT("bought %d of %s, %d left, a gun %d"), Bag[What], *What->Title, Gold, Gun != nullptr));
}

void ABuyer::Fire()
{
	Gun = Gun ? Gun : Cast<UArmoryGun>(Item);
	if (Gun && Gun->Bolt)
	{
		ABolt* Shot = Match::Spawn(Gun->Bolt, GetActorLocation() + Gun->Muzzle);
		Shot->From = Gun;
		Shot->Hurts = Gun->Damage(5);
	}
}

void ABolt::Loosed()
{
	UE_LOG(LogTemp, Display, TEXT("a bolt of %s's, %.1f, at %.0f"), *From->Title, Hurts, GetActorLocation().X);
}
