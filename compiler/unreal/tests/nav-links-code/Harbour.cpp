#include "Harbour.h"
#include "Kismet/GameplayStatics.h"
#include "NavAreas/NavArea_Default.h"

APunt::APunt()
{
	Ramp = CreateDefaultSubobject<UNavLinkCustomComponent>(TEXT("Ramp"));
}

void APunt::Sail()
{
	const int32 Tick = Match::Tick();
	if (Tick == 5) Ramp->SetEnabled(false);
	if (Tick == 6)
	{
		SetActorLocation(FVector(1000, 0, 0));
		Ramp->SetEnabled(!Ramp->IsEnabled());
	}
}

void AHarbour::Say(const TCHAR* What, const UNavLinkCustomComponent* Link) const
{
	const FVector From = Link->GetStartPoint(), To = Link->GetEndPoint();
	UE_LOG(LogTemp, Log, TEXT("tick %d, %s: %s, (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f)"), Match::Tick(), What, Link->IsEnabled() ? TEXT("on") : TEXT("off"), From.X, From.Y, From.Z, To.X, To.Y, To.Z);
}

void AHarbour::Order(FPlayerID Sender, const TArray<FNavigationLink>& Links, TSubclassOf<UNavArea> Of)
{
	Laid = Links;
	FMatchNavigation::SetLinks(this, Laid);
	for (const FNavigationLink& One : Laid)
	{
		UE_LOG(LogTemp, Log, TEXT("ordered (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f), way %d, falls %.0f and %.0f, reaches %.0f and %.0f %d, for %d %d, of the area %d"), One.Left.X, One.Left.Y, One.Left.Z, One.Right.X, One.Right.Y, One.Right.Z,
			static_cast<int32>(One.Direction), One.LeftProjectHeight, One.MaxFallDownLength, One.SnapRadius, One.SnapHeight, One.bUseSnapHeight ? 1 : 0, One.SupportedAgents.Contains(0) ? 1 : 0, One.SupportedAgents.Contains(1) ? 1 : 0, One.GetAreaClass() == Of ? 1 : 0);
	}
}

void AHarbour::Open()
{
	const int32 Tick = Match::Tick();
	UNavLinkCustomComponent* Smart = Gate->GetSmartLinkComp();
	if (Tick == 1)
	{
		Say(TEXT("the gate"), Smart);
		Say(TEXT("the ramp"), Ferry->Ramp);
		for (ARopeBridge* Bridge : Bridges) UE_LOG(LogTemp, Log, TEXT("a bridge at %.0f is %s, busy %d"), Bridge->GetActorLocation().X, Bridge->IsSmartLinkEnabled() ? TEXT("on") : TEXT("off"), Bridge->HasMovingAgents() ? 1 : 0);
		FVector Start, End;
		ENavLinkDirection::Type Way;
		Smart->GetLinkData(Start, End, Way);
		UE_LOG(LogTemp, Log, TEXT("its own (%.0f, %.0f) to (%.0f, %.0f), way %d"), Start.X, Start.Y, End.X, End.Y, static_cast<int32>(Way));
		UE_LOG(LogTemp, Log, TEXT("areas: null shut %d, water open %d"), Smart->GetDisabledArea() == UNavArea_Null::StaticClass() ? 1 : 0, Smart->GetEnabledArea() == Water ? 1 : 0);
		UE_LOG(LogTemp, Log, TEXT("owners: the gate %d, the ferry %d"), Smart->GetOwner() == Gate ? 1 : 0, Ferry->Ramp->GetOwner<APunt>() == Ferry ? 1 : 0);
	}
	if (Tick == 2)
	{
		Smart->SetLinkData(FVector(-100, 0, 0), FVector(0, 200, 50), ENavLinkDirection::RightToLeft);
		Smart->SetEnabledArea(Water);
		Smart->SetDisabledArea(UNavArea_Obstacle::StaticClass());
		FNavAgentSelector Large;
		Large.Empty();
		Large.Set(1);
		Smart->SetSupportedAgents(Large);
		FNavAgentSelector Its;
		Smart->GetSupportedAgents(Its);
		UE_LOG(LogTemp, Log, TEXT("agents: %d %d"), Its.Contains(0) ? 1 : 0, Its.Contains(1) ? 1 : 0);
		Gate->SetSmartLinkEnabled(false);
		Bridges[0]->SetSmartLinkEnabled(false);
	}
	if (Tick == 3)
	{
		Say(TEXT("the gate"), Smart);
		UE_LOG(LogTemp, Log, TEXT("the bridge is %s"), Bridges[0]->IsSmartLinkEnabled() ? TEXT("on") : TEXT("off"));
		TArray<UNavLinkCustomComponent*> All;
		Ferry->GetComponents(All);
		UE_LOG(LogTemp, Log, TEXT("the ferry has %d, first its ramp %d"), All.Num(), Ferry->FindComponentByClass<UNavLinkCustomComponent>() == Ferry->Ramp ? 1 : 0);
		const AActor* Any = Bridges[0];
		const AActor* Other = Ferry;
		UE_LOG(LogTemp, Log, TEXT("a bridge is a proxy %d, a punt %d, one's %d"), Cast<ANavLinkProxy>(Any) ? 1 : 0, Cast<ANavLinkProxy>(Other) ? 1 : 0, IsValid(Bridges[0]) ? 1 : 0);
	}
	if (Tick == 4)
	{
		FNavigationLink Plank(FVector(0, -50, 0), FVector(0, 300, 0));
		Plank.Direction = ENavLinkDirection::LeftToRight;
		Plank.SnapRadius = 20;
		Plank.bUseSnapHeight = true;
		Plank.SnapHeight = 80;
		Plank.SetAreaClass(Water);
		Plank.SetAreaClass(nullptr); // Which changes nothing
		Plank.SupportedAgents.bSupportsAgent0 = false;
		UE_LOG(LogTemp, Log, TEXT("the plank is for %d and %d, of water %d, and a fresh one of ground %d, for %d"), Plank.SupportedAgents.Contains(0) ? 1 : 0, Plank.SupportedAgents.Contains(1) ? 1 : 0, Plank.GetAreaClass() == Water ? 1 : 0,
			FNavigationLink().GetAreaClass() == UNavArea_Default::StaticClass() ? 1 : 0, FNavigationLink().SupportedAgents.GetAgentBits());
		Laid.Add(Plank);
		Laid.Add(Plank.Translate(FVector(10, 0, 0)));
		Laid.Add(Jetty.Rotate(FRotator(0, 90, 0)));
		Laid.Add(Jetty.Transform(FTransform(FVector(0, 0, 100))));
		FMatchNavigation::SetLinks(this, Laid);
		UE_LOG(LogTemp, Log, TEXT("turned (%.0f, %.0f), put (%.0f, %.0f, %.0f)"), Laid[2].Left.X, Laid[2].Left.Y, Laid[3].Right.X, Laid[3].Right.Y, Laid[3].Right.Z);
	}
	if (Tick == 7) Say(TEXT("the ramp"), Ferry->Ramp);
	if (Tick == 8)
	{
		Laid.Reset();
		FMatchNavigation::SetLinks(this, Laid);
		FVector Speed = FVector::ZeroVector;
		const bool bThere = UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, FVector::ZeroVector, FVector(400, 0, 0));
		UE_LOG(LogTemp, Log, TEXT("%d, (%.2f, %.2f, %.2f)"), bThere ? 1 : 0, Speed.X, Speed.Y, Speed.Z);
		const bool bSteep = UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, FVector(0, 0, 0), FVector(300, 400, 200), -500, 0.3f);
		UE_LOG(LogTemp, Log, TEXT("%d, (%.2f, %.2f, %.2f)"), bSteep ? 1 : 0, Speed.X, Speed.Y, Speed.Z);
		const bool bFlat = UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, FVector::ZeroVector, FVector(300, 0, 200), 0, 1);
		UE_LOG(LogTemp, Log, TEXT("%d, (%.2f, %.2f, %.2f)"), bFlat ? 1 : 0, Speed.X, Speed.Y, Speed.Z);
	}
}
