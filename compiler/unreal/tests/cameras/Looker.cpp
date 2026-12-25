#include "Looker.h"

void ALooker::Aim()
{
	Steps++;
	if (Steps != 5 && Steps != 25) return;
	FVector Start, Direction;
	const bool bThere = Input::DeprojectMousePositionToWorld(Start, Direction);
	UE_LOG(LogTemp, Display, TEXT("%d mouse %d from %.1f %.1f %.1f way %.3f %.3f %.3f"), Steps, bThere, Start.X, Start.Y, Start.Z, Direction.X, Direction.Y, Direction.Z);
	if (Input::DeprojectScreenPositionToWorld(640, 360, From, Way)) // Into the Actor's own
	{
		UE_LOG(LogTemp, Display, TEXT("%d middle from %.1f %.1f %.1f way %.3f %.3f %.3f"), Steps, From.X, From.Y, From.Z, Way.X, Way.Y, Way.Z);
	}
	FHitResult Hit;
	if (Input::GetHitResultUnderCursor(ECC_Visibility, false, Hit) && Cast<ALever>(Hit.GetActor()))
	{
		UE_LOG(LogTemp, Display, TEXT("%d under the pointer at %.0f %.0f %.0f"), Steps, Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z);
	}
	const FVector2D Corner(1, 1);
	if (!Input::GetHitResultAtScreenPosition(Corner, ECC_Visibility, false, Hit))
	{
		UE_LOG(LogTemp, Display, TEXT("%d nothing in the corner"), Steps);
	}
}

void ALooker::Point()
{
	if (Steps != 5) return;
	Lift();
	FVector2D Screen;
	if (Input::ProjectWorldLocationToScreen(From + Way * 500, Screen))
	{
		UE_LOG(LogTemp, Display, TEXT("ahead is at %.1f %.1f"), Screen.X, Screen.Y);
	}
	if (!Input::ProjectWorldLocationToScreen(From - Way * 500, Screen)) UE_LOG(LogTemp, Display, TEXT("behind is nowhere"));
	double Along = 0;
	int32 Wide = 0;
	Input::GetViewportSize(Wide, Down);
	Input::GetMousePosition(Along, Across); // Into the Actor's own
	float X = 0, Y = 0;
	if (Input::GetMousePosition(X, Y))
	{
		UE_LOG(LogTemp, Display, TEXT("pointer %.0f %.0f of %d %d, %.0f %.0f"), X, Y, Wide, Down, Along, Across);
	}
}

void ALooker::Lift()
{
	FVector Eye;
	Input::GetPlayerViewPoint(Eye, Turned);
	const FRotator Control = Input::GetControlRotation();
	UE_LOG(LogTemp, Display, TEXT("eye %.1f %.1f %.1f turned %.2f %.2f %.2f control %.2f %.2f %.2f"), Eye.X, Eye.Y, Eye.Z, Turned.Pitch, Turned.Yaw, Turned.Roll, Control.Pitch, Control.Yaw, Control.Roll);
	const FVector Ahead = FRotator(0, Control.Yaw, 0).Vector(); // The Third Person template's walk
	UE_LOG(LogTemp, Display, TEXT("walks to %.3f %.3f %.3f"), Ahead.X, Ahead.Y, Ahead.Z);
}

void ALooker::Watch()
{
	if (Steps != 5 && Steps != 25) return;
	const FPlayerCamera Cam = FPlayerCamera::Of(Watching);
	const FVector Eye = EyeOf(Watching), Ahead = Cam.Rotation.Vector();
	UE_LOG(LogTemp, Display, TEXT("%d sees %.1f %.1f %.1f ahead %.3f %.3f %.3f pitch %.2f yaw %.2f"), Steps, Eye.X, Eye.Y, Eye.Z, Ahead.X, Ahead.Y, Ahead.Z, Cam.Rotation.Pitch, Cam.Rotation.Yaw);
	UE_LOG(LogTemp, Display, TEXT("%d lens %.2f %.3f near %.0f far %.0f wide %.1f"), Steps, FPlayerCamera::Of(Watching).FOV, Cam.AspectRatio, Cam.NearClipPlane, Cam.FarClipPlane, WideOf(Cam));
}

FVector ALooker::EyeOf(FPlayerID Who) const
{
	return FPlayerCamera::Of(Who).Location;
}

FMatchTask ALooker::Later()
{
	co_await Match::Wait(0.2f);
	UE_LOG(LogTemp, Display, TEXT("later sees %.1f"), EyeOf(Watching).X);
}

// The first finger comes down on the floor in the 3rd tick and lifts in the 8th, and the second is there all along
void ALooker::Feel()
{
	if (Input::WasKeyJustPressed(EKeys::TouchKeys[ETouchIndex::Touch1])) Taps++;
	if (Input::WasKeyJustReleased(EKeys::TouchKeys[ETouchIndex::Touch1])) UE_LOG(LogTemp, Display, TEXT("%d lifted, taps %d"), Steps, Taps);
	if (Steps != 5 && Steps != 12) return;
	double X = 0, Y = 0;
	bool bDown = false;
	Input::GetInputTouchState(ETouchIndex::Touch1, X, Y, bDown);
	UE_LOG(LogTemp, Display, TEXT("%d first finger %.0f %.0f down %d"), Steps, X, Y, bDown);
	FHitResult Hit;
	if (Input::GetHitResultUnderFinger(ETouchIndex::Touch1, ECC_Visibility, false, Hit))
	{
		UE_LOG(LogTemp, Display, TEXT("%d under the finger at %.0f %.0f %.0f"), Steps, Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z);
	}
	float OtherY = 0;
	Input::GetInputTouchState(ETouchIndex::Touch2, PinchX, OtherY, bDown);
	if (bDown && Input::IsKeyDown(EKeys::TouchKeys[ETouchIndex::Touch2])) UE_LOG(LogTemp, Display, TEXT("%d second finger %.0f %.0f"), Steps, PinchX, OtherY);
}
