#include "Shows.h"

void AShows::Work()
{
	Lose(1);
	Send(FRing{});
}

void AShows::Heal(int32 By) { Hp += By; }
void AShows::Lose(int32 By) { Hp -= By; }

// Each line of these that says so is undone
void AShows::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Hp -= 1;
	this->Hp++;
	--Hp;
	Bag.Gold = 3;
	Bag.Items[0] = 2;
	Bag.Items.Add(1);
	List.Empty();
	Foe->Foe->Hp = 1;
	Foe = nullptr;
	AShows* Near = Foe;
	Near->Hp = 2;
	Near->Lose(1);
	Lose(1);
	Heal(1);
	Work();
	Blink(2);
	SetActorLocation(FVector(1, 2, 3));
	Near->AddActorWorldOffset(FVector(1, 2, 3));
	Bags.FindOrAdd(TEXT("a"));
	Bags[TEXT("a")].Gold = 1;
	Bags[TEXT("a")].Items.Add(1);
	Seen.Remove(3);
}

void AShows::Blink(int32 Times)
{
	Hp = Times;
}

void AShows::BeginPlay()
{
	Super::BeginPlay();
	Hp = 5;
	UGameplayStatics::OpenLevel(this, TEXT("Level2"));
	UGameplayStatics::LoadStreamLevel(this, TEXT("Rooms"), true, false, FLatentActionInfo());
}

// None of these is
void AShows::Rang()
{
	Flash = 1;
	if (Hp == 3 && Left() > List.Num()) Flash += Hp;
	Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetRelativeLocation(FVector(1, 2, 3));
	const int32 Gold = Bag.Gold;
	SendCommand<&AShows::Heal>(1);
	for (int32 Hp = 0; Hp < 3; Hp++) Flash += Gold;
	auto Later = [this, List = Bag.Items](int32 Given) mutable { List.Add(Given); };
	Later(1);
	FBag Mine = Bag;
	Mine.Gold = 2;
	if (Seen.Contains(3) && Bags.Find(TEXT("a"))) Flash += Bags[TEXT("a")].Gold;
}
