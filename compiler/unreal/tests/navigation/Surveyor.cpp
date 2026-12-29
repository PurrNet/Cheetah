#include "Surveyor.h"
#include "NavAreas/NavArea_Obstacle.h"

void ASurveyor::Survey()
{
	const int32 Mask = bNoObstacles ? ~FMatchNavigation::MaskOf(UNavArea_Obstacle::StaticClass()) : -1;
	for (int32 i = 0; i < Starts.Num(); i++)
	{
		Ways.Add(static_cast<int32>(Agent.FindPath(Starts[i], Goals[i], Corners, Mask)));
		float Length = 0;
		for (int32 k = 1; k < Corners.Num(); k++) Length += FVector::Dist(Corners[k - 1], Corners[k]);
		Lengths.Add(Length);
		Ends.Add(Corners.Num() ? Corners.Last() : Starts[i]);
		FVector At;
		Blocked.Add(Agent.Raycast(Starts[i], Goals[i], At, Mask));
		Stops.Add(At);
		Agent.Nearest(Goals[i] + FVector(0, 0, 100), At, Mask);
		Grounds.Add(At);
	}
}
