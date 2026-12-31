// Navigation links in the match: every setting of them held to the ways Unreal's own navigation finds over the same, on scenery
// and on simulated Actors; who goes over them by itself, leaps, climbs or finds one shut on its way there; code and nodes that
// change them, and this machine's Nav Link Proxies as they do; and what does nothing, said by its name

#include "PurrLinksTest.h"

#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Character.h"
#include "K2Node_MatchEvent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/EngineVersionComparison.h"
#include "NavAreas/NavArea_Null.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "NavLinkComponent.h"
#include "NavLinkCustomComponent.h"
#include "Navigation/NavLinkProxy.h"
#include "PurrBuild.h"
#include "PurrCharacterMovement.h"
#include "PurrDrawing.h"
#include "PurrHalls.h"
#include "PurrNodes.h"
#include "PurrPathFollowing.h"
#include "PurrTestCheck.h"
#include "nav-links-code/Harbour.h"
#include "nav-links/Climber.h"

namespace
{
	const FName Agents[] = { TEXT("Walker"), TEXT("Large") }; // Config/DefaultEngine.ini

	struct FKind
	{
		const TCHAR* What;
		FString Ways; // Whether a Walker gets there, and back, and a Large one
		TArray<FNavigationLink> Links;
		FTransform At = FTransform(FVector(500, 200, 0)); // The middle of the gap
		TSubclassOf<UNavArea> Shut;                       // A smart one that starts off, with the area it's then of
	};

	// Over a gap of 2 m, from ground that both agents have to ground that both have
	FNavigationLink Link(TFunctionRef<void(FNavigationLink&)> Details)
	{
		FNavigationLink Is(FVector(-230, 0, 0), FVector(230, 0, 0));
		Details(Is);
		return Is;
	}

	TArray<FKind> SmartKinds()
	{
		const TSubclassOf<UNavArea> Hole = UNavArea_Null::StaticClass(), Dear = UNavArea_Obstacle::StaticClass();
		return {
			{ TEXT("as it comes"), TEXT("1111"), { Link([](FNavigationLink&) {}) } },
			{ TEXT("left to right"), TEXT("1010"), { Link([](FNavigationLink& Is) { Is.Direction = ENavLinkDirection::LeftToRight; }) } },
			{ TEXT("right to left"), TEXT("0101"), { Link([](FNavigationLink& Is) { Is.Direction = ENavLinkDirection::RightToLeft; }) } },
			{ TEXT("for Large ones"), TEXT("0011"), { Link([](FNavigationLink& Is) { Is.SupportedAgents.Empty(); Is.SupportedAgents.Set(1); }) } },
			{ TEXT("for Walkers"), TEXT("1100"), { Link([](FNavigationLink& Is) { Is.SupportedAgents.Empty(); Is.SupportedAgents.Set(0); }) } },
			{ TEXT("of an area that nobody walks"), TEXT("0000"), { Link([Hole](FNavigationLink& Is) { Is.SetAreaClass(Hole); }) } },
			{ TEXT("of a dear area"), TEXT("1111"), { Link([Dear](FNavigationLink& Is) { Is.SetAreaClass(Dear); }) } },
			{ TEXT("on an Actor that's turned and scaled"), TEXT("1111"), { FNavigationLink(FVector(0, 115, 0), FVector(0, -115, 0)) }, FTransform(FRotator(0, 90, 0), FVector(500, 200, 0), FVector(2)) },
			{ TEXT("off"), TEXT("0000"), { Link([](FNavigationLink&) {}) }, FTransform(FVector(500, 200, 0)), Hole },
			{ TEXT("off, and dear then"), TEXT("1111"), { Link([](FNavigationLink&) {}) }, FTransform(FVector(500, 200, 0)), Dear },
		};
	}

	TArray<FKind> SimpleKinds()
	{
		TArray<FKind> All = SmartKinds();
		All.SetNum(8); // Those that are off are smart
		All.Append({
			{ TEXT("whose end is beside the ground"), TEXT("0000"), { Link([](FNavigationLink& Is) { Is.Right.X = 60; }) } },
			{ TEXT("...with a Snap Radius that reaches it for one of them"), TEXT("1100"), { Link([](FNavigationLink& Is) { Is.Right.X = 60; Is.SnapRadius = 120; }) } },
			{ TEXT("whose start is over the ground"), TEXT("0000"), { Link([](FNavigationLink& Is) { Is.Left.Z = 70; }) } },
			{ TEXT("...with a Snap Height that reaches it"), TEXT("1111"), { Link([](FNavigationLink& Is) { Is.Left.Z = 70; Is.bUseSnapHeight = true; Is.SnapHeight = 100; }) } },
			{ TEXT("...with a Left Project Height"), TEXT("1111"), { Link([](FNavigationLink& Is) { Is.Left.Z = 400; Is.LeftProjectHeight = 500; }) } },
			{ TEXT("whose end falls to the ground"), TEXT("1111"), { Link([](FNavigationLink& Is) { Is.Right.Z = 400; }) } },
			{ TEXT("...and not so far"), TEXT("0000"), { Link([](FNavigationLink& Is) { Is.Right.Z = 400; Is.MaxFallDownLength = 200; }) } },
			{ TEXT("whose other end falls, right to left"), TEXT("0101"), { Link([](FNavigationLink& Is) { Is.Left.Z = 400; Is.Direction = ENavLinkDirection::RightToLeft; }) } },
			{ TEXT("whose right end is up, right to left"), TEXT("0000"), { Link([](FNavigationLink& Is) { Is.Right.Z = 400; Is.Direction = ENavLinkDirection::RightToLeft; }) } },
			{ TEXT("dear beside a longer one"), TEXT("1111"), { Link([](FNavigationLink& Is) { Is.SetAreaClass(UNavArea_Obstacle::StaticClass()); }), FNavigationLink(FVector(-230, -90, 0), FVector(230, 90, 0)) } },
		});
		return All;
	}

	void Smart(UNavLinkCustomComponent& Is, const FKind& Of)
	{
		const FNavigationLink& Its = Of.Links[0];
		Is.SetLinkData(Its.Left, Its.Right, Its.Direction);
		Is.SetSupportedAgents(Its.SupportedAgents);
		if (Its.GetAreaClass()) Is.SetEnabledArea(Its.GetAreaClass());
		if (Of.Shut)
		{
			Is.SetDisabledArea(Of.Shut);
			Is.SetEnabled(false);
		}
	}

	ANavLinkProxy* Proxy(UWorld* World, const FTransform& At, UClass* Class = ANavLinkProxy::StaticClass())
	{
		FActorSpawnParameters Always;
		Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANavLinkProxy* Made = World->SpawnActor<ANavLinkProxy>(Class, At, Always);
		Made->PointLinks.Reset();
		return Made;
	}

	// As Smart Link Is Relevant and its Smart Link's own rows in Details
	ANavLinkProxy* Smart(ANavLinkProxy* On, const FVector& Left, const FVector& Right)
	{
		On->bSmartLinkIsRelevant = true;
		On->GetSmartLinkComp()->SetNavigationRelevancy(true);
		On->GetSmartLinkComp()->SetLinkData(Left, Right, ENavLinkDirection::BothWays);
		return On;
	}

	void Drop(UWorld* World)
	{
		Gone(World);
		for (TActorIterator<ANavLinkProxy> One(World); One; ++One) One->Destroy();
	}

	// Each kind over a gap of its own, and the ways over it: Unreal's of the NavMesh with it, and the match's
	void Kinds(UPurrMatch* Match, UWorld* World, bool bSmart, bool bSimulated)
	{
		const TArray<FKind> All = bSmart ? SmartKinds() : SimpleKinds();
		const FString Where = FString(bSmart ? TEXT("smart links") : TEXT("simple links")) + (bSimulated ? TEXT(" of simulated Actors") : TEXT(" of Nav Link Proxies"));
		constexpr double Each = 700;
		TArray<FBox> Floors;
		for (int32 i = 0; i < All.Num(); i++)
		{
			Floors.Add(FBox(FVector(0, i * Each, -100), FVector(400, i * Each + 400, 0)));
			Floors.Add(FBox(FVector(600, i * Each, -100), FVector(1000, i * Each + 400, 0)));
		}
		FHalls Fords(World, Floors, FBox(FVector(-200, -200, -200), FVector(1200, All.Num() * Each, 600)));
		for (int32 i = 0; i < All.Num(); i++)
		{
			const FTransform At = All[i].At * FTransform(FVector(0, i * Each, 0));
			if (bSimulated)
			{
				ALump* On = Lump(World, At.GetLocation(), At.Rotator(), At.GetScale3D());
				if (bSmart) Has<UNavLinkCustomComponent>(On, [&](UNavLinkCustomComponent& Is) { Smart(Is, All[i]); });
				else Has<UNavLinkComponent>(On, [&](UNavLinkComponent& Is) { Is.Links = All[i].Links; });
				continue;
			}
			ANavLinkProxy* On = Proxy(World, At);
			if (bSmart) Smart(*Smart(On, FVector::ZeroVector, FVector::ZeroVector)->GetSmartLinkComp(), All[i]);
			else On->PointLinks = All[i].Links;
		}
		Fords.Paths(EMode::Static);

		AWayfinder* Asks[2];
		TArray<FString> Unreals;
		Unreals.SetNum(All.Num());
		TArray<double> Lengths[2];
		for (int32 k = 0; k < 2; k++)
		{
			const ARecastNavMesh* Nav = Fords.Of(Agents[k]);
			Asks[k] = Put<AWayfinder>(World, FVector::ZeroVector);
			Asks[k]->Agent.Name = Agents[k];
			for (int32 i = 0; i < All.Num() * 2; i++)
			{
				const FVector West(200, i / 2 * Each + 200, 0), East(800, i / 2 * Each + 200, 0);
				Asks[k]->Starts.Add(i % 2 ? East : West);
				Asks[k]->Goals.Add(i % 2 ? West : East);
				const FPathFindingResult Path = Fords.System->FindPathSync(FPathFindingQuery(nullptr, *Nav, Asks[k]->Starts.Last(), Asks[k]->Goals.Last(), Nav->GetDefaultQueryFilter()));
				const bool bWhole = Path.IsSuccessful() && !Path.IsPartial();
				Unreals[i / 2] += bWhole ? TEXT("1") : TEXT("0");
				Lengths[k].Add(bWhole ? Path.Path->GetLength() : 0);
			}
		}
		Check(FPurrBuild::Build(World) && Match->Start(FString()), *FString::Printf(TEXT("a level with %s builds"), *Where));
		Until(Match, 8);
		FString Off, Longer, Not;
		for (int32 i = 0; i < All.Num(); i++)
		{
			FString Is;
			for (int32 k = 0; k < 4; k++)
			{
				const AWayfinder& Of = *Asks[k / 2];
				const int32 At = i * 2 + k % 2;
				Is += !Of.Ways.IsValidIndex(At) ? TEXT("?") : Of.Ways[At] ? TEXT("1") : TEXT("0");
				if (Of.Ways.IsValidIndex(At) && Of.Ways[At] && Lengths[k / 2][At] && FMath::Abs(Of.Lengths[At] - Lengths[k / 2][At]) > 30)
				{
					Longer += FString::Printf(TEXT(" %s (%.0f, not %.0f)"), All[i].What, Of.Lengths[At], Lengths[k / 2][At]);
				}
			}
			// Unreal 5.8's own walkers, and no other version's, go over one from right to left against its arrow. The match's
			// go as it points in every version
#if UE_VERSION_OLDER_THAN(5, 9, 0) && !UE_VERSION_OLDER_THAN(5, 8, 0)
			const bool bTurned = All[i].Links[0].Direction == ENavLinkDirection::RightToLeft;
#else
			constexpr bool bTurned = false;
#endif
			const FString Theirs = bTurned ? Unreals[i].Mid(1, 1) + Unreals[i].Left(1) + Unreals[i].Mid(3, 1) + Unreals[i].Mid(2, 1) : Unreals[i];
			if (Is != All[i].Ways) Off += FString::Printf(TEXT(" %s (%s, not %s)"), All[i].What, *Is, *All[i].Ways);
			if (Theirs != All[i].Ways) Not += FString::Printf(TEXT(" %s (%s, not %s)"), All[i].What, *Unreals[i], *All[i].Ways);
		}
		Match->Stop();
		Check(Not.IsEmpty(), *FString::Printf(TEXT("the ways Unreal finds over %s are those this test is of%s"), *Where, *Not));
		Check(Off.IsEmpty(), *FString::Printf(TEXT("the match's are the same, of %d%s"), All.Num(), *Off));
		Check(Longer.IsEmpty(), *FString::Printf(TEXT("and as long%s"), *Longer));
		Drop(World);
	}

	AClimber* Goes(UWorld* World, const FVector& From, const FVector& To, int32 Lane)
	{
		AClimber* Made = Put<AClimber>(World, From + FVector(0, 0, 73));
		Made->FindComponentByClass<UCapsuleComponent>()->SetCapsuleSize(30, 70); // A Walker's
		Made->Goal = To;
		Made->Lane = Lane;
		return Made;
	}

	FString AtOf(const AClimber* One)
	{
		return FString::Printf(TEXT("it's at %s, was %d ticks on a link, and %.0f cm up at the highest"), *One->GetActorLocation().ToCompactString(), One->Over, One->Highest);
	}

	bool IsAt(const AClimber* One, const FVector& Goal)
	{
		return FVector::Dist2D(One->GetActorLocation(), Goal) < 60 && FMath::Abs(One->GetActorLocation().Z - 72 - Goal.Z) < 15;
	}

	// The level of compiler/unreal/tests/nav-links, with the ground Unreal builds of it
	void Crosses(UPurrMatch* Match, UWorld* World)
	{
		const TArray<FBox> Floors = {
			FBox(FVector(0, 0, -100), FVector(800, 1000, 0)), FBox(FVector(1200, 0, -100), FVector(2000, 1000, 0)), FBox(FVector(0, 1000, -100), FVector(800, 1800, 300)),
			FBox(FVector(-800, 3000, -100), FVector(800, 3600, 0)), FBox(FVector(1200, 3000, -100), FVector(2000, 3600, 0)),
			FBox(FVector(0, 4000, -100), FVector(800, 4600, 0)), FBox(FVector(1200, 4000, -100), FVector(2000, 4600, 0)),
			FBox(FVector(-1600, 5000, -100), FVector(800, 5600, 0)) };
		FHalls Shores(World, Floors, FBox(FVector(-1800, -200, -200), FVector(2200, 5800, 700)));
		AStaticMeshActor* Beam = Shores.Lay(FVector(1000, 4300, -10), FVector(420, 100, 20)); // What somebody lays a plank's link over
		Beam->GetStaticMeshComponent()->SetCanEverAffectNavigation(false);
		ANavLinkProxy* Down = Proxy(World, FTransform(FVector(400, 1000, 0)));
		Down->PointLinks.Add(FNavigationLink(FVector(0, 80, 300), FVector(0, -80, 0)));
		Down->PointLinks[0].Direction = ENavLinkDirection::LeftToRight;
		Smart(Proxy(World, FTransform(FVector(1000, 300, 0))), FVector(-240, 0, 0), FVector(240, 0, 0));
		ANavLinkProxy* Gate = Smart(Proxy(World, FTransform(FVector(1000, 3300, 0))), FVector(-240, 0, 0), FVector(240, 0, 0));
		ALump* Ladder = Lump(World, FVector(100, 1000, 0));
		Has<UNavLinkCustomComponent>(Ladder, [](UNavLinkCustomComponent& Is) { Is.SetLinkData(FVector(0, -60, 0), FVector(0, 60, 300), ENavLinkDirection::BothWays); });
		Shores.Paths(EMode::Static);

		AGatekeeper* Keeper = Put<AGatekeeper>(World, FVector::ZeroVector);
		Keeper->Gate = Gate;
		Keeper->ShutsAt = 20;
		Keeper->OpensAt = 80;
		APlank* Plank = Put<APlank>(World, FVector(1000, 4300, 0));
		Plank->LaidAt = 40;
		Plank->GoneAt = 300;
		ABarge* Boat = Put<ABarge>(World, FVector(1450, 5300, 0));
		const FVector To[] = { FVector(400, 200, 0), FVector(1800, 300, 0), FVector(1800, 3200, 0), FVector(1800, 3400, 0), FVector(300, 1300, 300), FVector(1800, 4300, 0) };
		AClimber* Its[] = { Goes(World, FVector(400, 1500, 300), To[0], 1), Goes(World, FVector(200, 300, 0), To[1], 2), Goes(World, FVector(300, 3200, 0), To[2], 3), Goes(World, FVector(-600, 3400, 0), To[3], 4),
			Goes(World, FVector(200, 600, 0), To[4], 5), Goes(World, FVector(100, 4300, 0), To[5], 6), Goes(World, FVector(-1400, 5300, 0), FVector::ZeroVector, 7) };
		for (int32 i = 1; i < 4; i++) Its[i]->bLeaps = true;
		Its[4]->bClimbs = true;
		Its[6]->Boat = Boat;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with links and who goes over them builds"));
		Until(Match, 60);
		Check(!Gate->IsSmartLinkEnabled(), TEXT("this machine's Nav Link Proxy is off as simulated code has it"));
		bool bBusy = false, bOn = false;
		for (int32 Frame = 0; Frame < 1200 && Match->GetTick() < 295; Frame++)
		{
			Match->Advance(1 / 60.0f);
			bBusy |= Gate->HasMovingAgents();
			bOn |= Its[3]->Path->IsCurrentSegmentNavigationLink();
		}
		Check(Gate->IsSmartLinkEnabled() && bBusy && !Gate->HasMovingAgents(), TEXT("...on again, busy while one leaps over it and then not"));
		Check(bOn, TEXT("and sees that one's Purr Path Following on a link"));
		Check(IsAt(Its[0], To[0]) && Its[0]->Over > 20, *FString::Printf(TEXT("one goes down over a simple link by itself: %s"), *AtOf(Its[0])));
		Check(IsAt(Its[1], To[1]) && Its[1]->Highest > 150, *FString::Printf(TEXT("one leaps over a smart link: %s"), *AtOf(Its[1])));
		Check(!Its[2]->Over && Its[2]->GetActorLocation().X < 800 && Its[2]->GetActorLocation().X > 600, *FString::Printf(TEXT("one that's on its way to a link that's shut stops before the gap: %s"), *AtOf(Its[2])));
		Check(IsAt(Its[3], To[3]) && Its[3]->Highest > 150, *FString::Printf(TEXT("one that comes as it's open again leaps: %s"), *AtOf(Its[3])));
		Check(IsAt(Its[4], To[4]), *FString::Printf(TEXT("one climbs a ladder of a simulated Actor: %s"), *AtOf(Its[4])));
		Check(IsAt(Its[5], To[5]) && Its[5]->Over > 20, *FString::Printf(TEXT("one goes over a plank that code laid on its way: %s"), *AtOf(Its[5])));
		Check(Its[6]->GetActorLocation().Z > 85 && Its[6]->Over && FVector::Dist2D(Its[6]->GetActorLocation(), Boat->GetActorLocation()) < 200, *FString::Printf(TEXT("and one aboard a ferry over its gangway: %s"), *AtOf(Its[6])));
		Match->Stop();
		Drop(World);
	}

	FString Arc(UWorld* World, const FVector& To, float Gravity, float Param)
	{
		FVector Speed = FVector::OneVector;
		const bool bThere = UGameplayStatics::SuggestProjectileVelocity_CustomArc(World, Speed, FVector::ZeroVector, To, Gravity, Param);
		return FString::Printf(TEXT("%d, (%.2f, %.2f, %.2f)"), bThere ? 1 : 0, Speed.X, Speed.Y, Speed.Z);
	}

	// Every line simulated code has of them, said by nav-links-code/Harbour.cpp, and what this machine shows of it
	void Coded(UPurrMatch* Match, UWorld* World)
	{
		FHalls Rooms(World);
		UClass* const Water = UNavArea_Obstacle::StaticClass();
		ANavLinkProxy* Gate = Smart(Proxy(World, FTransform(FVector(100, 0, 0))), FVector(50, 0, 0), FVector(-50, 0, 0));
		Gate->GetSmartLinkComp()->SetEnabledArea(Water);
		APunt* Punt = Put<APunt>(World, FVector(0, 900, 0));
		AHarbour* Harbour = Put<AHarbour>(World, FVector::ZeroVector);
		Harbour->Gate = Gate;
		Harbour->Ferry = Punt;
		Harbour->Water = Water;
		Harbour->Jetty = FNavigationLink(FVector(100, 0, 0), FVector(200, 0, 0));
		for (int32 i = 0; i < 2; i++) Harbour->Bridges.Add(CastChecked<ARopeBridge>(Proxy(World, FTransform(FVector(500 + i * 200, 0, 0)), ARopeBridge::StaticClass())));
		Smart(Harbour->Bridges[0], FVector(0, -50, 0), FVector(0, 50, 0));
		Harbour->Bridges[1]->GetSmartLinkComp()->SetEnabled(false);
		Rooms.Paths(EMode::Static);
		FListens Listens;
		const bool bPlays = FPurrBuild::Build(World) && Match->Start(FString());
		Check(bPlays, TEXT("a level whose code changes links builds"));
		Check(Listens.Said.Contains(TEXT("which has no smart link: switching it does nothing")), TEXT("...and is told of a Nav Link Proxy it has that isn't relevant"));
		Until(Match, 4);
		UNavLinkCustomComponent* Its = Gate->GetSmartLinkComp();
		FNavAgentSelector For;
		Its->GetSupportedAgents(For);
		FVector Left, Right;
		ENavLinkDirection::Type Goes;
		Its->GetLinkData(Left, Right, Goes);
		Check(!Gate->IsSmartLinkEnabled() && !Harbour->Bridges[0]->IsSmartLinkEnabled() && Its->GetStartPoint().Equals(FVector::ZeroVector, 0.1) && Its->GetEndPoint().Equals(FVector(100, 200, 50), 0.1) && Goes == ENavLinkDirection::RightToLeft
			&& Its->GetEnabledArea() == Water && Its->GetDisabledArea() == UNavArea_Obstacle::StaticClass() && !For.Contains(0) && For.Contains(1), *FString::Printf(TEXT("this machine's have what the match's do: %d, %s to %s"), Gate->IsSmartLinkEnabled(), *Its->GetStartPoint().ToCompactString(), *Its->GetEndPoint().ToCompactString()));
		Check(!Edits(Punt->Ramp, TEXT("LinkRelativeStart")) && !Edits(Punt->Ramp, TEXT("bLinkEnabled")), TEXT("Details in Play greys what only the match changes"));
		Gate->SetSmartLinkEnabled(true);
		Until(Match, 10);
		Check(!Gate->IsSmartLinkEnabled(), TEXT("...and a Nav Link Proxy that's switched there is as the match has it again"));
		Check(Punt->Ramp->IsEnabled() && Punt->GetActorLocation().Equals(FVector(1000, 0, 0), 0.1), TEXT("and a simulated Actor's own is on where that went"));
		FNavigationLink Rope(FVector(1, 2, 3), FVector(4, 5, 6));
		Rope.Direction = ENavLinkDirection::RightToLeft;
		Rope.LeftProjectHeight = 7;
		Rope.MaxFallDownLength = 8;
		Rope.SnapRadius = 9;
		Rope.SnapHeight = 10;
		Rope.bUseSnapHeight = true;
		Rope.SupportedAgents.Empty();
		Rope.SupportedAgents.Set(1);
		Rope.SetAreaClass(Water);
		TArray<FNavigationLink> Ropes = { FNavigationLink(FVector(20, 0, 0), FVector(30, 0, 0)), Rope };
		Harbour->SendCommand<&AHarbour::Order>(Ropes, TSubclassOf<UNavArea>(Water));
		Until(Match, 30);
		Check(Listens.Said.Contains(TEXT("ordered (20, 0, 0) to (30, 0, 0), way 0, falls 0 and 1000, reaches 30 and 50 0, for 1 1, of the area 0"))
			&& Listens.Said.Contains(TEXT("ordered (1, 2, 3) to (4, 5, 6), way 2, falls 7 and 8, reaches 9 and 10 1, for 0 1, of the area 1")), TEXT("a command takes links and an area's class"));
		Match->Stop();
		Check(Edits(Its, TEXT("LinkRelativeStart")), TEXT("...and once it's over they're the level's again"));

		const FString Should[] = { TEXT("tick 1, the gate: on, (150, 0, 0) to (50, 0, 0)"), TEXT("tick 1, the ramp: on, (70, 900, 0) to (-70, 900, 0)"), TEXT("a bridge at 500 is on, busy 0"), TEXT("a bridge at 700 is off, busy 0"),
			TEXT("its own (50, 0) to (-50, 0), way 0"), TEXT("areas: null shut 1, water open 1"), TEXT("owners: the gate 1, the ferry 1"), TEXT("agents: 0 1"), TEXT("tick 3, the gate: off, (0, 0, 0) to (100, 200, 50)"), TEXT("the bridge is off"),
			TEXT("the ferry has 1, first its ramp 1"), TEXT("a bridge is a proxy 1, a punt 0, one's 1"), TEXT("the plank is for 0 and 1, of water 1, and a fresh one of ground 1, for 2147483647"), TEXT("turned (0, 100), put (200, 0, 100)"),
			TEXT("tick 7, the ramp: on, (1070, 0, 0) to (930, 0, 0)"), Arc(World, FVector(400, 0, 0), 0, 0.5f), Arc(World, FVector(300, 400, 200), -500, 0.3f), Arc(World, FVector(300, 0, 200), 0, 1) };
		int32 From = 0;
		FString Missing;
		for (const FString& Line : Should)
		{
			const int32 At = Listens.Said.Find(Line, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE) Missing += TEXT(" | ") + Line;
			From = At == INDEX_NONE ? From : At + Line.Len();
		}
		Check(Missing.IsEmpty(), *FString::Printf(TEXT("each line of code says what it should, and an arc is Unreal's own%s"), *Missing));
		if (!Missing.IsEmpty()) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      it said %s"), *Listens.Said.Replace(TEXT("\n"), TEXT(" | ")));
		Drop(World);
	}

	// A Blueprint that hears of a smart link and leaps, and one that switches it and gives an Actor links
	void Drawn(UPurrMatch* Match, UWorld* World)
	{
		const TGuardValue<FString> Source(FPurrBuild::OtherSource, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("NoSource"))); // Which isn't there: no C++ of the project's
		FHalls Shores(World, { FBox(FVector(0, 0, -100), FVector(800, 400, 0)), FBox(FVector(1200, 0, -100), FVector(2000, 400, 0)), FBox(FVector(0, 1000, -100), FVector(400, 1400, 0)), FBox(FVector(600, 1000, -100), FVector(1000, 1400, 0)) },
			FBox(FVector(-200, -200, -200), FVector(2200, 1600, 500)));
		ANavLinkProxy* Gate = Smart(Proxy(World, FTransform(FVector(1000, 200, 0))), FVector(-240, 0, 0), FVector(240, 0, 0));
		Shores.Paths(EMode::Static);
		UClass *const Nodes = UPurrMatchNodes::StaticClass(), *const Walk = UPurrPathFollowing::StaticClass();
		const FEdGraphPinType Vector = FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()), One = FDrawing::Type(S::PC_Object, ANavLinkProxy::StaticClass()), Bool = FDrawing::Type(S::PC_Boolean), Int = FDrawing::Type(S::PC_Int);

		FFlowDrawing On(TEXT("BP_Leaper"), ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = On.Blueprint->SimpleConstructionScript;
		USCS_Node* Capsule = Parts->CreateNode(UCapsuleComponent::StaticClass(), TEXT("Capsule"));
		CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCapsuleSize(30, 70);
		CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCollisionProfileName(TEXT("Pawn"));
		Parts->AddNode(Capsule);
		Parts->AddNode(Parts->CreateNode(UPurrCharacterMovement::StaticClass(), TEXT("Movement")));
		Parts->AddNode(Parts->CreateNode(Walk, TEXT("Path")));
		On.Variable(TEXT("Ticks"), Int);
		On.Variable(TEXT("Came"), One);
		On.Variable(TEXT("Where"), Vector);
		On.Variable(TEXT("Arc"), Bool);
		On.Variable(TEXT("Over"), Bool);
		On.Compile();
		const auto Its = [&On](const TCHAR* Part, UEdGraphNode* Node) { On.Wire(On.Get(Part), Part, Node, TEXT("self")); return Node; };
		On.From(On.Event(TEXT("SimulatedTick")));
		On.Grow(TEXT("Ticks"));
		UEdGraphNode* If = On.When(TEXT("Ticks"), 100);
		UEdGraphNode* Go = On.Do(Its(TEXT("Path"), On.Call(Walk, TEXT("MoveToLocation"))));
		On.Say(Go, TEXT("Dest"), TEXT("1800, 200, 0"));
		On.From(If, TEXT("else"));
		If = On.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		On.Wire(Its(TEXT("Path"), On.Call(Walk, TEXT("IsCurrentSegmentNavigationLink"))), TEXT("ReturnValue"), If, TEXT("Condition"));
		On.Do(If);
		On.Say(On.Do(On.Set(TEXT("Over"))), TEXT("Over"), TEXT("true"));
		UEdGraphNode* Reached = On.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Event = FSmartLinkReached::StaticStruct(); });
		GetDefault<S>()->SplitPin(On.Pin(Reached, TEXT("Event"), EGPD_Output));
		On.From(Reached);
		On.Wire(Reached, TEXT("Event_Link"), On.Do(On.Set(TEXT("Came"))), TEXT("Came"));
		On.Wire(Reached, TEXT("Event_Destination"), On.Do(On.Set(TEXT("Where"))), TEXT("Where"));
		UEdGraphNode* Speed = On.Do(On.Call(UGameplayStatics::StaticClass(), TEXT("SuggestProjectileVelocity_CustomArc")));
		On.Wire(On.Call(AActor::StaticClass(), TEXT("K2_GetActorLocation")), TEXT("ReturnValue"), Speed, TEXT("StartPos"));
		On.Wire(Reached, TEXT("Event_Destination"), Speed, TEXT("EndPos"));
		On.Keep(TEXT("Arc"), Speed);
		UEdGraphNode* Leap = On.Do(Its(TEXT("Movement"), On.Call(UPurrCharacterMovement::StaticClass(), TEXT("Launch"))));
		On.Wire(Speed, TEXT("OutLaunchVelocity"), Leap, TEXT("Speed"));
		On.Say(Leap, TEXT("bXYOverride"), TEXT("true"));
		On.Say(Leap, TEXT("bZOverride"), TEXT("true"));
		ASimulatedActor* Leaper = World->SpawnActor<ASimulatedActor>(On.Compile(), FVector(200, 200, 73), FRotator::ZeroRotator);

		FFlowDrawing Keeps(TEXT("BP_LinkKeeper"), ASimulatedActor::StaticClass());
		Keeps.Variable(TEXT("Ticks"), Int);
		Keeps.Variable(TEXT("Gate"), One);
		Keeps.Variable(TEXT("Sir"), FDrawing::Type(S::PC_Object, ACharacter::StaticClass()));
		Keeps.Variable(TEXT("Open"), Bool);
		Keeps.Variable(TEXT("Busy"), Bool);
		Keeps.Variable(TEXT("Ever"), Bool);
		Keeps.Variable(TEXT("Way"), FDrawing::Type(S::PC_Byte, StaticEnum<EPathStatus>()));
		for (const TCHAR* Name : { TEXT("Planks"), TEXT("Nothing") }) Keeps.Variable(Name, FDrawing::Type(S::PC_Struct, FNavigationLink::StaticStruct(), EPinContainerType::Array));
		Keeps.Compile();
		const auto Gates = [&Keeps](const TCHAR* Name) { UEdGraphNode* Node = Keeps.Call(ANavLinkProxy::StaticClass(), Name); Keeps.Wire(Keeps.Get(TEXT("Gate")), TEXT("Gate"), Node, TEXT("self")); return Node; };
		Keeps.From(Keeps.Event(TEXT("SimulatedTick")));
		Keeps.Grow(TEXT("Ticks"));
		Keeps.Keep(TEXT("Open"), Gates(TEXT("IsSmartLinkEnabled")));
		Keeps.Keep(TEXT("Busy"), Gates(TEXT("HasMovingAgents")));
		UEdGraphNode* Asks = Keeps.Do(Keeps.Call(Nodes, TEXT("MatchNavigationFindPath")));
		Keeps.Say(Asks, TEXT("From"), TEXT("200, 1200, 0"));
		Keeps.Say(Asks, TEXT("To"), TEXT("800, 1200, 0"));
		Keeps.Keep(TEXT("Way"), Asks);
		const auto When = [&](int32 Tick, TFunctionRef<void()> Then)
		{
			UEdGraphNode* Now = Keeps.When(TEXT("Ticks"), Tick);
			Then();
			Keeps.From(Now, TEXT("else"));
		};
		const auto Lays = [&](const TCHAR* Which) { Keeps.Wire(Keeps.Get(Which), Which, Keeps.Do(Keeps.Call(Nodes, TEXT("MatchNavigationSetLinks"))), TEXT("Links")); };
		const auto Sets = [&](const TCHAR* Is) { Keeps.Say(Keeps.Do(Gates(TEXT("SetSmartLinkEnabled"))), TEXT("bEnabled"), Is); };
		When(20, [&] { Lays(TEXT("Planks")); });
		When(30, [&] { Sets(TEXT("false")); });
		When(50, [&] { Lays(TEXT("Nothing")); });
		When(90, [&] { Sets(TEXT("true")); });
		UEdGraphNode* Now = Keeps.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Keeps.Wire(Keeps.Get(TEXT("Busy")), TEXT("Busy"), Now, TEXT("Condition"));
		Keeps.Do(Now);
		Keeps.Say(Keeps.Do(Keeps.Set(TEXT("Ever"))), TEXT("Ever"), TEXT("true"));
		UClass* Made = Keeps.Compile();
		FScriptArrayHelper_InContainer Planks(CastFieldChecked<FArrayProperty>(Made->FindPropertyByName(TEXT("Planks"))), Made->GetDefaultObject());
		*reinterpret_cast<FNavigationLink*>(Planks.GetRawPtr(Planks.AddValue())) = FNavigationLink(FVector(-230, 0, 0), FVector(230, 0, 0));
		ASimulatedActor* Keeper = World->SpawnActor<ASimulatedActor>(Made, FVector(500, 1200, 0), FRotator::ZeroRotator);
		CastFieldChecked<FObjectProperty>(Made->FindPropertyByName(TEXT("Gate")))->SetObjectPropertyValue_InContainer(Keeper, Gate);

		const bool bBuilt = FPurrBuild::Build(World);
		for (const FDrawing* Of : { static_cast<const FDrawing*>(&On), static_cast<const FDrawing*>(&Keeps) })
		{
			for (const UEdGraphNode* Node : Of->Graph->Nodes)
			{
				if (Node->bHasCompilerMessage) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("graphs that go over links and change them build"));
		const auto Way = [Keeper] { return EPathStatus(Read<uint8>(Keeper, TEXT("Way"))) == EPathStatus::Complete; };
		Until(Match, 18);
		const bool bBefore = Way();
		Until(Match, 45);
		const bool bLaid = Way();
		Check(!Read<bool>(Keeper, TEXT("Open")) && !Gate->IsSmartLinkEnabled(), TEXT("Set Smart Link Enabled turns it off, for the graph and on this machine"));
		Until(Match, 70);
		Check(!bBefore && bLaid && !Way(), TEXT("Match Navigation Set Links gives an Actor a link, and an empty list takes it away"));
		Until(Match, 300);
		Check(Read<bool>(Keeper, TEXT("Open")) && Read<bool>(Keeper, TEXT("Ever")) && !Read<bool>(Keeper, TEXT("Busy")), TEXT("it's on again, and Has Moving Agents says who went over it"));
		const FVector At = Leaper->GetActorLocation(), Where = Read<FVector>(Leaper, TEXT("Where"));
		Check(FVector::Dist2D(At, FVector(1800, 200, 0)) < 60 && Read<bool>(Leaper, TEXT("Over")) && Read<bool>(Leaper, TEXT("Arc")), *FString::Printf(TEXT("On Smart Link Reached has one leap over a gap: it's at %s"), *At.ToCompactString()));
		Check(Read<TObjectPtr<UObject>>(Leaper, TEXT("Came")) == Gate && FVector::Dist2D(Where, FVector(1240, 200, 0)) < 40, *FString::Printf(TEXT("...and says which link, and where to: %s"), *Where.ToCompactString()));
		Match->Stop();

		// What the match has another way for is said on its node
		UEdGraphNode* Spawned = Keeps.Event(TEXT("OnSpawned"));
		const auto Says = [&](UEdGraphNode* Node, const TCHAR* What)
		{
			Keeps.From(Spawned);
			Keeps.Do(Node);
			Keeps.Compile();
			Check(!FPurrBuild::Build(World) && Node->bHasCompilerMessage && Node->ErrorMsg.Contains(What), *FString::Printf(TEXT("%s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg));
			Keeps.Graph->RemoveNode(Node);
		};
		Says(Gates(TEXT("ResumePathFollowing")), TEXT("goes on by itself once it's across. Delete this node"));
		UEdGraphNode* Launch = Keeps.Call(ACharacter::StaticClass(), TEXT("LaunchCharacter"));
		Keeps.Wire(Keeps.Get(TEXT("Sir")), TEXT("Sir"), Launch, TEXT("self"));
		Says(Launch, TEXT("Use that component's Launch"));
		Says(Keeps.Call(UGameplayStatics::StaticClass(), TEXT("BlueprintSuggestProjectileVelocity")), TEXT("Use Suggest Projectile Velocity Custom Arc"));
		UEdGraphNode* Points = Keeps.Add<UK2Node_VariableGet>([](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("PointLinks"), ANavLinkProxy::StaticClass()); });
		Keeps.Wire(Keeps.Get(TEXT("Gate")), TEXT("Gate"), Points, TEXT("self"));
		UEdGraphNode* Takes = Keeps.Set(TEXT("Planks"));
		Keeps.Wire(Points, TEXT("PointLinks"), Takes, TEXT("Planks"));
		Keeps.From(Spawned);
		Keeps.Do(Takes);
		Keeps.Compile();
		Check(!FPurrBuild::Build(World) && Points->bHasCompilerMessage && Points->ErrorMsg.Contains(TEXT("simple links stay as they were when paths were built")), *FString::Printf(TEXT("Get Point Links: %s"), *Points->ErrorMsg));
		Drop(World);
	}

	// What nobody goes over, or would do nothing, by its name with what to do
	void Said(UWorld* World)
	{
		FHalls Shores(World, { FBox(FVector(0, 0, -100), FVector(400, 400, 0)), FBox(FVector(600, 0, -100), FVector(1000, 400, 0)), FBox(FVector(0, 400, -100), FVector(400, 800, 300)) }, FBox(FVector(-200, -200, -200), FVector(1200, 1000, 700)));
		const auto All = [](const FPurrLevelText& Of) { FString Out; for (const FPurrSaid& One : Of.Errors) Out += One.Text + TEXT(" "); return Out; };
		const auto Text = [World](const TArray<FString>& Also = {})
		{
			TArray<FString> Fields = { TEXT("navigation"), TEXT("links") };
			Fields.Append(Also);
			return FPurrBuild::LevelText(World, Fields);
		};
		const auto Says = [&](const TCHAR* What, const TArray<FString>& Also = {})
		{
			const FPurrLevelText Is = Text(Also);
			Check(Is.bGood && All(Is).Contains(What), *FString::Printf(TEXT("it says \"%s\": %s"), What, *All(Is).Left(500)));
			Drop(World);
		};
		const auto Quiet = [&](const TCHAR* What)
		{
			const FPurrLevelText Is = Text();
			Check(Is.bGood && Is.Errors.IsEmpty(), *FString::Printf(TEXT("it has nothing to say of %s: %s"), What, *All(Is).Left(500)));
			Drop(World);
		};
		const auto Ladder = [&](const FNavigationLink& Link, const FVector& At = FVector(500, 200, 0))
		{
			Put<ALump>(World, FVector(100, 100, 0)); // Else there's no match
			ANavLinkProxy* Made = Proxy(World, FTransform(At));
			Made->PointLinks.Add(Link);
			Made->SetActorLabel(TEXT("Ladder"));
			return Made;
		};
		const auto Hook = [&]
		{
			ALump* Made = Lump(World, FVector(500, 200, 0));
			Made->SetActorLabel(TEXT("Hook"));
			return Made;
		};
		Shores.Paths(EMode::DynamicModifiersOnly);

		Ladder(Link([](FNavigationLink&) {}));
		Quiet(TEXT("a link that joins ground"));
		Ladder(Link([](FNavigationLink& Is) { Is.SupportedAgents.Empty(); }));
		Says(TEXT("Ladder's simple link 0 is for no agent"));
		Ladder(Link([](FNavigationLink& Is) { Is.Right.X = 60; }));
		Says(TEXT("Ladder's simple link 0 has no ground at its Right end, so nobody goes over it: the nearest is"));
		Ladder(Link([](FNavigationLink& Is) { Is.Left.Z = 70; }));
		Says(TEXT("has no ground at its Left end"));
		Smart(Ladder(Link([](FNavigationLink&) {})), FVector(-230, 0, 0), FVector(230, 0, 300));
		Says(TEXT("Ladder's smart link has no ground at its end"));
		Ladder(FNavigationLink(FVector(0, -110, 0), FVector(0, 110, 300)), FVector(200, 400, 0));
		Says(TEXT("Set its Direction to Right to Left, and it's only a way down"));
		Ladder(Link([](FNavigationLink& Is) { Is.Left = FVector(0, -110, 0); Is.Right = FVector(0, 110, 300); Is.Direction = ENavLinkDirection::RightToLeft; }), FVector(200, 400, 0));
		Quiet(TEXT("a way down"));
		Ladder(Link([](FNavigationLink& Is) { Is.SetAreaClass(UNavArea_Null::StaticClass()); Is.Right.X = 60; }));
		Quiet(TEXT("one that nobody may cross"));

		// Of simulated Actors, which are asked for where a level has one
		Has<UNavLinkComponent>(Hook(), [](UNavLinkComponent& Is) { Is.Links = { Link([](FNavigationLink& Its) { Its.SupportedAgents.Empty(); }) }; });
		Says(TEXT("'s simple link 0 is for no agent"));
		Has<UNavLinkCustomComponent>(Hook(), [](UNavLinkCustomComponent& Is)
		{
			Is.SetLinkData(FVector(-230, 0, 0), FVector(230, 0, 0), ENavLinkDirection::BothWays);
			FindFProperty<FBoolProperty>(UNavLinkCustomComponent::StaticClass(), TEXT("bCreateBoxObstacle"))->SetPropertyValue_InContainer(&Is, true);
		});
		Says(TEXT("has Create Box Obstacle on. Its box stays on the NavMesh"));
		Check(!FPurrBuild::LevelText(World, { TEXT("navigation") }).Needs.Contains(TEXT("links")), TEXT("a level without one has no links in its match"));
		Has<UNavLinkComponent>(Hook(), [](UNavLinkComponent& Is) { Is.Links = { Link([](FNavigationLink&) {}) }; });
		Check(FPurrBuild::LevelText(World, { TEXT("navigation") }).Needs.Contains(TEXT("links")), TEXT("one with a simulated Actor's has them"));
		Drop(World);

		// Code's, at its line
		Put<AClimber>(World, FVector(200, 200, 91))->FindComponentByClass<UCapsuleComponent>()->SetCapsuleSize(30, 70);
		const FString Hears = TEXT("navhears\tAClimber\tE:/Game/Source/Climber.h:29");
		const auto Told = [&](const FPurrLevelText& Of, const TCHAR* What, int32 Line)
		{
			const FPurrSaid* One = Of.Errors.FindByPredicate([What](const FPurrSaid& Each) { return Each.Text.Contains(What); });
			return One && One->Line == Line && !One->bError;
		};
		Check(Told(Text({ Hears }), TEXT("Nothing in the match has a smart link, so this never runs"), 29), TEXT("code that hears of smart links where there's none is told so at its line"));
		Smart(Ladder(Link([](FNavigationLink&) {})), FVector(-230, 0, 0), FVector(230, 0, 0));
		Check(!Told(Text({ Hears }), TEXT("Nothing in the match has a smart link"), 29), TEXT("...and not where there's one"));
		Drop(World);

		// What a Nav Link Proxy's own Blueprint does is Unreal's alone
		FFlowDrawing On(TEXT("BP_Jump"), ANavLinkProxy::StaticClass());
		int32 Y = 0;
		On.From(FKismetEditorUtilities::AddDefaultEventNode(On.Blueprint, On.Graph, TEXT("ReceiveSmartLinkReached"), ANavLinkProxy::StaticClass(), Y));
		On.Say(On.Do(On.Call(ANavLinkProxy::StaticClass(), TEXT("SetSmartLinkEnabled"))), TEXT("bEnabled"), TEXT("false"));
		UClass* Jump = On.Compile();
		Smart(Proxy(World, FTransform(FVector(500, 200, 0)), Jump), FVector(-230, 0, 0), FVector(230, 0, 0));
		Says(TEXT("BP_Jump: Event Receive Smart Link Reached doesn't run in the match"));
		Smart(Proxy(World, FTransform(FVector(500, 200, 0)), Jump), FVector(-230, 0, 0), FVector(230, 0, 0));
		Says(TEXT("BP_Jump: Set Smart Link Enabled is this machine's alone in a Nav Link Proxy's own graph"));

		// One on a component that code moves
		ADoorway* Door = Put<ADoorway>(World, FVector(500, 200, 0));
		Door->SetActorLabel(TEXT("Door"));
		UNavLinkComponent* Sill = Has<UNavLinkComponent>(Door, [](UNavLinkComponent& Is) { Is.Links = { Link([](FNavigationLink&) {}) }; });
		Sill->AttachToComponent(Door->Leaf, FAttachmentTransformRules::KeepRelativeTransform);
		{
			FListens Listens;
			const bool bBuilt = FPurrBuild::Build(World);
			Check(bBuilt && Listens.Said.Contains(TEXT("Door's Leaf, which simulated code may move, has the links of")), *FString::Printf(TEXT("links on a component that code moves are said: %s"), *Listens.Said.Left(500).Replace(TEXT("\n"), TEXT(" "))));
		}
		Drop(World);

		Shores.Of(Agents[1])->Destroy();
		Ladder(Link([](FNavigationLink& Is) { Is.SupportedAgents.Empty(); Is.SupportedAgents.Set(1); }));
		Says(TEXT("Ladder's simple link 0 is only for agents that have no ground here"));
		Shores.Unlay();
		Put<APlank>(World, FVector(500, 200, 0));
		Check(Told(FPurrBuild::LevelText(World, { TEXT("navigation"), TEXT("links"), TEXT("navlinks\tAPlank\tE:/Game/Source/Climber.cpp:71") }), TEXT("The match has no ground for these links to join"), 71), TEXT("code that lays links where there's no ground is told so at its line"));
		Drop(World);
	}
}

void CheckLinks(UPurrMatch* Match, UWorld* World)
{
	Said(World);
	Drawn(Match, World);
	Crosses(Match, World);
	Coded(Match, World);
	for (const bool bSmart : { false, true })
	{
		for (const bool bSimulated : { false, true }) Kinds(Match, World, bSmart, bSimulated);
	}
}
