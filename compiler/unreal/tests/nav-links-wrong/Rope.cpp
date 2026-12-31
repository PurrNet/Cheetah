#include "Rope.h"
#include "Kismet/GameplayStatics.h"

void ARope::Send(UNavLinkCustomComponent* Which) { }

void ARope::Jump(const FSmartLinkReached& Link)
{
	LaunchCharacter(FVector(0, 0, 500), true, true);
	Link.Link->ResumePathFollowing(this);
	Path->FinishUsingCustomLink(Knot);
	if (Path->GetCurrentCustomLinkOb()) Count++;
}

void ARope::Proxies()
{
	Gate->PointLinks[0].SetAreaClass(UNavArea_Null::StaticClass());
	Gate->bSmartLinkIsRelevant = true;
	Gate->CopyEndPointsFromSimpleLinkToSmartLink();
	Gate->OnSmartLinkReached.AddDynamic(this, &ARope::Knots);
	Gate->SetSmartLinkEnabled();
	Gate->SetSmartLink(false);
	Gate->SetEnabled(false);
	Gate->SetLinkData(FVector(0), FVector(1), ENavLinkDirection::BothWays);
	Gate->Destroyed();
}

void ARope::Knots()
{
	Knot->SetMoveReachedLink(this, &ARope::Knots);
	Knot->AddNavigationObstacle(UNavArea_Null::StaticClass(), FVector(50));
	Knot->SetBroadcastData(500);
	Knot->SetEnable(false);
	Knot->SetSmartLinkEnabled(false);
	Knot->SetVisibility(false);
	if (Knot->bLinkEnabled) Count++;
	Knot->SetLinkData(FVector(0), FVector(1));
	Knot->SetEnabledArea(3);
	FVector Start;
	int32 End = 0;
	ENavLinkDirection::Type Way;
	Knot->GetLinkData(Start, End, Way);
	Knot = Other;
	ARope* Whose = Knot;
	Knot = this;
	if (Cast<UNavLinkCustomComponent>(this)) Count++;
	if (FindComponentByClass<UKnotComponent>()) Count++;
}

void ARope::Code()
{
	FMatchNavigation::SetLinks(this);
	FNavigationLink Link;
	FMatchNavigation::SetLinks(this, Link);
	Link.bSnapToCheapestArea = false;
	Link.bCustomFlag3 = true;
	Link.Description = TEXT("Rope");
	Link.AreaClass = 3;
	Link.SupportedAgents = 3;
	Link.SupportedAgents.bSupportsAgent31 = true;
	Link.SnapRadios = 3;
}

void ARope::Arcs()
{
	FVector Speed;
	UGameplayStatics::SuggestProjectileVelocity(this, Speed, FVector(0), FVector(100), 500);
	UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed);
	UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Count, FVector(0), FVector(100));
}
