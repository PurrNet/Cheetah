// interfaces/Damageable.cpp in a level: what a pointer to an interface is in the match and shown in Unreal, held to Unreal's
// own run of the same C++, and an Actor that answers to one twice

#include "Engine/World.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "interfaces/Damageable.h"

namespace
{
	struct FRange
	{
		AStrongbox* Crate;
		ASergeant* Sergeant;
		ACaptain* Marshal;
		ABrawler* Fighter;
		AWatchman* Guard;
		AGunner* Gunner;

		explicit FRange(UWorld* World)
			: Crate(World->SpawnActor<AStrongbox>()), Sergeant(World->SpawnActor<ASergeant>()), Marshal(World->SpawnActor<ACaptain>())
			, Fighter(World->SpawnActor<ABrawler>()), Guard(World->SpawnActor<AWatchman>()), Gunner(World->SpawnActor<AGunner>())
		{
			Marshal->Hits = 40;
			Gunner->Target = Sergeant;
			Gunner->All = { Crate, Sergeant, Marshal, Guard->Shield.Get() };
			Gunner->Everyone = { Crate, Sergeant, Marshal, Fighter, Guard };
		}
		TArray<int32> Its() const { return { Crate->Hp, Crate->Dents, Crate->Flashes, FMath::RoundToInt(Crate->Raised), Sergeant->Hits, Sergeant->Mended, Marshal->Hits, Marshal->Mended, Fighter->Hits, Fighter->Mended, Guard->Shield->Left, Gunner->Shots }; }
		void Leave()
		{
			for (AActor* One : TArray<AActor*>{ Crate, Sergeant, Marshal, Fighter, Guard, Gunner }) One->Destroy();
		}
	};

	FString Row(const TArray<int32>& Of) { return FString::JoinBy(Of, TEXT(" "), [](int32 One) { return FString::FromInt(One); }); }
}

void CheckInterfaces(UPurrMatch* Match, UWorld* World)
{
	FRange Range(World);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Actors answer to interfaces builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 6; Frame++) Match->Advance(1 / 60.0f);
	const TArray<int32> Said = Range.Gunner->Said, Its = Range.Its();
	const AGunner* Gunner = Range.Gunner;
	auto Is = [](const TScriptInterface<IDamageable>& One, UObject* Object, IDamageable* Its) { return One.GetObject() == Object && One.GetInterface() == Its; };
	Check(Is(Gunner->All[0], Range.Crate, Range.Crate) && Is(Gunner->All[2], Range.Marshal, Range.Marshal) && Is(Gunner->All[3], Range.Guard->Shield, Range.Guard->Shield) && Is(Range.Guard->Own, Range.Guard->Shield, Range.Guard->Shield)
		&& Is(Gunner->Target, Range.Crate, Range.Crate), TEXT("a TScriptInterface shows the Actor the match has in it, or its component that answers"));
	const TScriptInterface<IDamageable>* Known = Gunner->Known.Find(4);
	Check(Known && Known->GetObject() == Range.Guard->Shield, TEXT("and in a map"));

	// A command that takes one, and a view call that's handed one: a component's, and then nothing
	Range.Gunner->SendCommand<&AGunner::Order>(TScriptInterface<IDamageable>(Range.Guard->Shield.Get()), 2);
	for (int32 Frame = 0; Frame < 30; Frame++) Match->Advance(1 / 60.0f);
	const int32 Left = Its[10] - 2;
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s, struck %d, %d left"), *Gunner->Answered, Gunner->Struck, Range.Guard->Shield->Left);
	Check(Range.Guard->Shield->Left == Left && Gunner->Ordered.GetObject() == Range.Guard->Shield && Gunner->Struck == 2 && Gunner->Answered == FString::Printf(TEXT("%s has %d"), *Range.Guard->Shield->GetName(), Left),
		TEXT("a command takes one, and a view call is handed it"));
	Range.Gunner->SendCommand<&AGunner::Order>(TScriptInterface<IDamageable>(), 2);
	for (int32 Frame = 0; Frame < 30; Frame++) Match->Advance(1 / 60.0f);
	Check(!Gunner->Ordered.GetObject() && Range.Guard->Shield->Left == Left, TEXT("or nothing"));
	Match->Stop();
	Range.Leave();

	// The same C++, run by Unreal
	FRange Own(World);
	Own.Guard->Take();
	Own.Gunner->Work();
	Own.Gunner->Parts();
	if (Said != Own.Gunner->Said || Its != Own.Its())
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the match said %s\nPURR_TEST      and Unreal    %s\nPURR_TEST      they have %s\nPURR_TEST      and      %s"), *Row(Said), *Row(Own.Gunner->Said), *Row(Its), *Row(Own.Its()));
	}
	Check(Said.Num() > 40 && Said == Own.Gunner->Said && Its == Own.Its(), TEXT("interfaces do in the match what they do in Unreal"));
	Own.Leave();

	// Two of one Actor that answer to the same one
	AStrongbox* Both = World->SpawnActor<AStrongbox>();
	UBuckler* Added = NewObject<UBuckler>(Both, TEXT("Plate"));
	Added->CreationMethod = EComponentCreationMethod::Instance;
	Both->AddInstanceComponent(Added);
	Added->RegisterComponent();
	{
		const FListens Log;
		const bool bBuilt = FPurrBuild::Build(World);
		if (bBuilt || !Log.Said.Contains(TEXT("both implement IDamageable"))) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
		Check(!bBuilt && Log.Said.Contains(TEXT("the component Plate")) && Log.Said.Contains(TEXT("both implement IDamageable")), TEXT("an Actor and a component of its that both answer to one are said"));
	}
	Both->Destroy();
}
