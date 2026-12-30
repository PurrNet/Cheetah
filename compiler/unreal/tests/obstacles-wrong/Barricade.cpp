#include "Barricade.h"

void ABarricade::Send(UNavModifierComponent* Which) { }
void ABarricade::Changed() { }

void ABarricade::Shapes()
{
	if (Box->AreaClassOverride) Count++;
	Box->bUseSystemDefaultObstacleAreaClass = true;
	Box->bDynamicObstacle++;
	Box->bDynamicObstacel = true;
	Mesh->bDynamicObstacle = true;
	Mesh->SetAreaClassOverride(UNavArea_Null::StaticClass());
	Any->SetUseSystemDefaultObstacleAreaClass();
	Box->SetAreaClassOverride();
	Box->UpdateNavigationData();
}

void ABarricade::Modifiers()
{
	Modifier->SetAreaClassToReplace(UNavArea_Null::StaticClass());
	Modifier->NavMeshResolution = ENavigationDataResolution::High;
	Modifier->CalcAndUpdateBounds();
	Modifier->SetAreaClas(Area);
	Modifier->SetVisibility(false);
	Modifier->FailsafeExtent.X = 50;
	Modifier = Other;
	Volume->SetAreaClass(UNavArea_Null::StaticClass());
	Count += Volume->GetAreaClass() ? 1 : 0;
	if (Cast<UNavModifierComponent>(Box)) Count++;
	if (Cast<UBoxComponent>(Modifier)) Count++;
	if (FindComponentByClass<UGooComponent>()) Count++;
}

void ABarricade::Areas()
{
	Modifier->SetAreaClass(3);
	Modifier->SetAreaClass(ABarricade::StaticClass());
	Count = Area;
	Count = static_cast<int32>(Area);
	Area = Count;
	Count = FMatchNavigation::MaskOf(3);
	Count = Area->GetDefaultCost();
}

void ABarricade::Code()
{
	FMatchNavigation::SetObstacle(this);
	FMatchNavigation::SetObstacle(Box, FMatchNavObstacle());
	FMatchNavigation::SetObstacle(this, Box);
	FMatchNavigation::RemoveObstacle();
	FMatchNavigation::SetGround(this);
	FMatchNavObstacle Crate;
	Crate.Extent = FVector(50);
}
