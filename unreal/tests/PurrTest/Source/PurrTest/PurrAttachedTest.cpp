// What the match attaches is attached in Unreal, and is where the match has it; and a Blueprint's nodes that attach

#include "PurrAttachedTest.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetMathLibrary.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

AFreight::AFreight()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	SetRootComponent(Box);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void AFreight::BeginPlay()
{
	BeganOn = GetAttachParentActor();
	Super::BeginPlay();
}

AFerry::AFerry()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Deck")));
}

namespace
{
	bool Near(const AFreight* One)
	{
		return One && One->GetActorLocation().Equals(One->Where, 0.1);
	}

	template <class T> TArray<T*> All(UWorld* World)
	{
		TArray<T*> Found;
		for (TActorIterator<T> It(World); It; ++It) Found.Add(*It);
		return Found;
	}

	template <class T> void Clear(UWorld* World)
	{
		for (T* One : All<T>(World)) One->Destroy();
	}

	FPurrEntity Shown(const UPurrMatch* Match, const ASimulatedActor* Actor)
	{
		for (const ANSICHAR* Of : { "AFerry", "AFreight" })
		{
			for (const FPurrEntity& One : Match->FindAll(Of))
			{
				if (Match->GetActor(One) == Actor) return One;
			}
		}
		return {};
	}

	// What this machine's code destroys and the match still has is made again, where it was
	void Repaired(UPurrMatch* Match, UWorld* World, TArray<TWeakObjectPtr<ASimulatedActor>> Were)
	{
		TArray<TArray<int32>> Which = { { 3 }, { 2 }, { 1 }, { 0 }, { 0, 1, 2, 3 } }; // One at a time, from the top; then all
		bool bAll = true;
		for (const TArray<int32>& These : Which)
		{
			TArray<FPurrEntity> Shows;
			for (const TWeakObjectPtr<ASimulatedActor>& Was : Were) Shows.Add(Shown(Match, Was.Get()));
			for (const int32 One : These) Were[One]->Destroy();
			for (int32 Frame = 0; Frame < 10; Frame++) Match->Advance(1 / 60.0f);
			const TArray<AFerry*> Ferries = All<AFerry>(World);
			const TArray<AFreight*> Freights = All<AFreight>(World);
			AFerry* Ferry = Ferries.Num() ? Ferries[0] : nullptr;
			bool bRight = Ferries.Num() == 1 && Freights.Num() == 3 && Ferry->First && Ferry->Made && Ferry->OnMade && Ferry->Ticks > 75;
			for (const AFreight* One : Freights) bRight &= Near(One);
			bRight = bRight && Ferry->Made->GetAttachParentActor() == Ferry && Ferry->OnMade->GetAttachParentActor() == Ferry->Made
				&& Ferry->First->GetAttachParentActor() == Ferry->OnMade;
			if (!bRight)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      after %d were destroyed, the first %d: %d ferries and %d freights"), These.Num(), These[0], Ferries.Num(), Freights.Num());
				bAll = false;
				break;
			}
			Were = { Ferry, Ferry->First.Get(), Ferry->Made.Get(), Ferry->OnMade.Get() };
			for (int32 One = 0; One < 4; One++)
			{
				const FPurrEntity Now = Shown(Match, Were[One].Get());
				if (!(Shows[One] == FPurrEntity{}) && Now == Shows[One]) continue;
				bAll = false;
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      after %d were destroyed, the first %d: %d showed %llu %llu, and shows %llu %llu"), These.Num(), These[0], One, Shows[One].Birth, Shows[One].Lineage, Now.Birth, Now.Lineage);
			}
		}
		Check(bAll, TEXT("what this machine's code destroys of the match's is made again, the level's own too, each on what it was on"));
	}

	void Carried(UPurrMatch* Match, UWorld* World)
	{
		AFerry* Ferry = World->SpawnActor<AFerry>(FVector(0, 0, 100), FRotator::ZeroRotator);
		AFreight* First = World->SpawnActor<AFreight>(FVector(200, 0, 150), FRotator(0, 30, 0));
		First->AttachToActor(Ferry, FAttachmentTransformRules::KeepWorldTransform);
		Ferry->First = First;
		World->SetBegunPlay(true); // So that what the match spawns begins to play
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with an Actor attached to another builds"));
		bool bOn = true, bOff = true;
		int32 Carries = 0, Left = 0;
		auto Until = [&](int32 Ticks, float Seconds)
		{
			for (int32 Frame = 0; Frame < 600 && Ferry->Ticks < Ticks; Frame++)
			{
				Match->Advance(Seconds);
				if (Ferry->Ticks > 0 && Ferry->Ticks < 20)
				{
					Carries++;
					bOn &= First->GetAttachParentActor() == Ferry && First->GetRootComponent()->GetRelativeLocation().Equals(FVector(200, 0, 50), 0.1);
				}
				if (Ferry->Ticks > 22 && Ferry->Ticks < 50)
				{
					Left++;
					bOff &= !First->GetAttachParentActor() && Near(First);
				}
			}
		};
		Until(28, 1 / 60.0f);
		Until(36, 5 / 60.0f); // The two it spawns come in one frame
		AFreight *const Made = Ferry->Made, *const OnMade = Ferry->OnMade;
		Check(bOn && Carries > 10, TEXT("what the level has on an Actor goes with it, attached to it"));
		Check(Made && OnMade && Made->GetAttachParentActor() == Ferry && OnMade->GetAttachParentActor() == Made, TEXT("what the match spawns and attaches is attached in Unreal"));
		Check(Made && OnMade && Made->BeganOn == Ferry && OnMade->BeganOn == Made, TEXT("...before it begins to play, and after what it's on does"));
		Until(48, 1 / 60.0f);
		Check(bOff && Left > 10, TEXT("what's let go of stays where the match has it, as the other goes on"));
		Until(75, 1 / 60.0f);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      first %s (%s), made %s (%s), on it %s (%s)"), *First->GetActorLocation().ToString(), *First->Where.ToString(), Made ? *Made->GetActorLocation().ToString() : TEXT("none"),
			Made ? *Made->Where.ToString() : TEXT("none"), OnMade ? *OnMade->GetActorLocation().ToString() : TEXT("none"), OnMade ? *OnMade->Where.ToString() : TEXT("none"));
		Check(First->GetAttachParentActor() == OnMade && Near(First) && Near(Made) && Near(OnMade), TEXT("each is where the match has it, one attached to one that is attached too"));
		Repaired(Match, World, { Ferry, First, Made, OnMade });
		Match->Stop();
		World->SetBegunPlay(false);
		Clear<AFreight>(World);
		Clear<AFerry>(World);
	}

	void Drawn(UPurrMatch* Match, UWorld* World)
	{
		FFlowDrawing On(TEXT("BP_Rider"), AFreight::StaticClass());
		On.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		On.Variable(TEXT("Rides"), FDrawing::Type(S::PC_Boolean));
		On.Variable(TEXT("Solid"), FDrawing::Type(S::PC_Boolean));
		On.Variable(TEXT("Before"), FDrawing::Type(S::PC_Boolean));
		On.Compile();
		auto Actors = [&On](const TCHAR* Name) { return On.Call(AActor::StaticClass(), Name); };
		On.From(On.Event(TEXT("SimulatedTick")));
		On.Grow(TEXT("Ticks"));
		UEdGraphNode* If = On.When(TEXT("Ticks"), 5);
		On.Keep(TEXT("Before"), Actors(TEXT("GetActorEnableCollision")));
		UEdGraphNode* Attach = On.Do(Actors(TEXT("K2_AttachToActor")));
		On.Wire(On.Get(TEXT("Boat")), TEXT("Boat"), Attach, TEXT("ParentActor"));
		for (const TCHAR* Rule : { TEXT("LocationRule"), TEXT("RotationRule"), TEXT("ScaleRule") }) On.Say(Attach, Rule, TEXT("SnapToTarget"));
		On.From(If, TEXT("else"));
		If = On.When(TEXT("Ticks"), 10);
		On.Say(On.Do(Actors(TEXT("K2_SetActorRelativeLocation"))), TEXT("NewRelativeLocation"), TEXT("0, 0, 90"));
		On.Say(On.Do(Actors(TEXT("SetActorEnableCollision"))), TEXT("bNewActorEnableCollision"), TEXT("false"));
		UEdGraphNode* Rides = On.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
		On.Wire(Actors(TEXT("GetAttachParentActor")), TEXT("ReturnValue"), Rides, TEXT("A"));
		On.Wire(On.Get(TEXT("Boat")), TEXT("Boat"), Rides, TEXT("B"));
		On.Keep(TEXT("Rides"), Rides);
		On.From(If, TEXT("else"));
		If = On.When(TEXT("Ticks"), 30);
		On.Keep(TEXT("Solid"), Actors(TEXT("GetActorEnableCollision")));
		UEdGraphNode* Off = On.Do(Actors(TEXT("K2_DetachFromActor")));
		for (const TCHAR* Rule : { TEXT("LocationRule"), TEXT("RotationRule"), TEXT("ScaleRule") }) On.Say(Off, Rule, TEXT("KeepWorld"));
		On.From(If, TEXT("else"));
		On.When(TEXT("Ticks"), 40);
		On.Say(On.Do(Actors(TEXT("K2_TeleportTo"))), TEXT("DestLocation"), TEXT("500, 600, 700"));

		AFerry* Ferry = World->SpawnActor<AFerry>(FVector(0, 0, 100), FRotator::ZeroRotator);
		AFreight* First = World->SpawnActor<AFreight>(FVector(200, 0, 150), FRotator::ZeroRotator);
		Ferry->First = First;
		AFreight* Rider = World->SpawnActor<AFreight>(On.Compile(), FVector(0, 900, 0), FRotator::ZeroRotator);
		Rider->Boat = Ferry;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that attaches its Actor, lets it go and teleports it builds"));
		bool bUp = false, bLeft = false;
		for (int32 Frame = 0; Frame < 300 && Read<int32>(Rider, TEXT("Ticks")) < 45; Frame++)
		{
			Match->Advance(1 / 60.0f);
			const int32 Tick = Read<int32>(Rider, TEXT("Ticks"));
			if (Tick == 20) bUp = Rider->GetAttachParentActor() == Ferry && Rider->GetRootComponent()->GetRelativeLocation().Equals(FVector(0, 0, 90), 0.1);
			if (Tick == 35) bLeft = !Rider->GetAttachParentActor();
		}
		Check(bUp && Read<bool>(Rider, TEXT("Rides")) && bLeft, TEXT("a graph's Actor is attached, moved on what it's on, and let go"));
		Check(Read<bool>(Rider, TEXT("Before")) && !Read<bool>(Rider, TEXT("Solid")), TEXT("its collision is turned off, which it hears"));
		Check(Rider->GetActorLocation().Equals(FVector(500, 600, 700), 0.1), TEXT("and it's teleported"));
		Match->Stop();
		Rider->Destroy();
		First->Destroy();
		Ferry->Destroy();
	}
}

void CheckAttached(UPurrMatch* Match, UWorld* World)
{
	Carried(Match, World);
	Drawn(Match, World);
}
