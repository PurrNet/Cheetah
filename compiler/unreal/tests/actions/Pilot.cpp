#include "Pilot.h"

void APilot::Fly()
{
	const FVector2D Move = Input::Axis2D(MoveAction);
	Went += FVector(Move.X, Move.Y, 0) * Match::DeltaTime();
	if (Input::Started(JumpAction)) Jumps++;
	if (Input::Triggered(JumpAction) && !Input::IsKeyDown(EKeys::LeftShift)) Held++;
	Climb();
}

void APilot::Climb()
{
	Lift += Input::Axis(TEXT("/Game/Input/IA_Lift.IA_Lift"));
	Went += Input::Axis3D(MoveAction);
}

void AAce::Roll()
{
	if (Input::Completed(this->JumpAction)) Rolls++;
}
