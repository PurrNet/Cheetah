#include "Parts.h"

AKnight::AKnight()
{
	Armor = CreateDefaultSubobject<UArmor>(TEXT("Armor"));
	Pack = CreateDefaultSubobject<UPack>(TEXT("Pack"));
}

void UHealth::Wake()
{
	Woken = 1;
	UE_LOG(LogTemp, Display, TEXT("woke with %d at %.0f"), Hp, GetOwner()->GetActorLocation().X);
}

void UHealth::Regenerate()
{
	if (Match::Tick() % 4 == 0 && !IsFull()) Heal(1);
}

void UHealth::Heal(int32 By)
{
	Hp += By;
	Healed++;
}

void UHealth::Hurt(const FHarm& Harm)
{
	Hp -= Harm.Amount;
	AKnight* Knight = GetOwner<AKnight>();
	UE_LOG(LogTemp, Display, TEXT("hurt to %d, of a knight %d at %d"), Hp, Knight != nullptr, Knight->Ticks);
	if (Hp <= 0) GetOwner()->Destroy();
}

void UHealth::Cheat(FPlayerID Sender, int32 By)
{
	Hp = By;
}

void UHealth::Flash(const FHarm& Harm)
{
	Flashes += Harm.Amount;
}

void UArmor::Dent(const FHarm& Harm)
{
	if (Plates > 0) Plates--;
	if (UPack* Beside = GetOwner()->FindComponentByClass<UPack>()) Beside->Keep(100 + Plates, GetOwner());
}

void UPack::Keep(int32 Thing, ASimulatedActor* From)
{
	Things.Add(Thing);
	Last = From;
}

void UPack::Carry()
{
	GetOwner()->AddActorWorldOffset(FVector(Things.Num(), 0, 0));
}

void AKnight::March()
{
	Ticks++;
	if (Ticks == 2 && Foe)
	{
		Armor->Plates = 5;
		Armor->Heal(3);
		Pack->Keep(7, Foe);
		Foe->Armor->Hp = 6;
		Foe->Armor->Heal(1);
		Foe->Pack->Keep(8, this);
		Foe->Send(FHarm{.Amount = 2});
		AKnight* Squire = Match::Spawn<AKnight>(FVector(50, 0, 0));
		Squire->Armor->Hp = 4;
		Squire->Armor->Plates = 1;
		Squire->Ticks = 7;
	}
	if (Ticks == 9)
	{
		int32 All = 0;
		for (UHealth* Health : Match::FindAll<UHealth>()) All += Health->Hp;
		UE_LOG(LogTemp, Display, TEXT("%d plates, %d hp healed %d, %d things at %.0f, %d in all"), Armor->Plates, Armor->Hp, Armor->Healed, Pack->Things.Num(), GetActorLocation().X, All);
		if (Foe) Foe->Send(FHarm{.Amount = 20});
	}
}
