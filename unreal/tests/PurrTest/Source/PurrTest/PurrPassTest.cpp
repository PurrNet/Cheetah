#include "PurrPassTest.h"

#include "PurrJoinTest.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

void CheckPassing(UPurrMatch* Match, ABall* Ball)
{
	const FPlayerID Host = Ball->OwnerId;
	Check(Ball->Last.Speed == 7 && Ball->Last.Shout == TEXT("ready"), TEXT("a struct the level set has what it derives from too"));
	Check(Ball->Order == TArray<FString>{ TEXT("made"), TEXT("placed"), TEXT("ticked") }, TEXT("ON(EarlySpawned) runs before ON(Spawned), and both before a tick"));
	Check(!Ball->IsOwner() && Host != FPlayerID() && Ball->Players == 2, TEXT("a ball in another's match is that player's, who joined it first"));

	// Commands arrive in order, so once the second ran the first was dropped
	FPassed How;
	How.To = Host;
	How.Speed = 1;
	Ball->SendCommand<&ABall::Pass>(How);
	Ball->SendCommand<&ABall::Grab>();
	Check(Until(Match, 20, [&] { return Ball->Grabs == 1 && Ball->IsOwner(); }) && !Ball->Passes, TEXT("a command WithOwnership from one who doesn't own it is dropped, and GiveOwnership gives it to who sent the next"));
	const FPlayerID Own = Ball->OwnerId;

	FAimInput Aim;
	Aim.bFire = true;
	const int32 Heard = Ball->Heard, Sure = Ball->Sure;
	const bool bSet = Session::SetInput(Aim);
	const bool bHeard = Until(Match, 20, [&] { return Ball->Heard > Heard; });
	Check(bSet && bHeard && Ball->Sure == Sure && Ball->Kicker == Own, TEXT("a player who joined hears their own event at once, before the server confirmed it"));
	Check(Until(Match, 20, [&] { return Ball->Sure == Sure + 1; }), TEXT("and ON(Kicked, Local, Verified) once it has"));
	Aim.bFire = false;
	Session::SetInput(Aim);

	How.Speed = 2.5f;
	How.bHigh = true;
	How.Shout = TEXT("für dich");
	How.Marks = { 3, 1, 4 };
	How.Places = { { 7, FVector(1, 2, 3) }, { 9, FVector(-4, 5, 0.5) } };
	Ball->SendCommand<&ABall::Pass>(How);
	Check(Until(Match, 20, [&] { return Ball->Passes == 1; }) && Ball->From == Own && Ball->Last.To == Host && Ball->Last.Speed == 2.5f && Ball->Last.bHigh && Ball->Last.Shout == TEXT("für dich")
		&& Ball->Last.Marks == TArray<int32>{ 3, 1, 4 } && Ball->Last.Places.Num() == 2 && Ball->Last.Places[1].Kind == 9 && Ball->Last.Places[1].At == FVector(-4, 5, 0.5), TEXT("its owner's command arrives with text and lists in a struct that derives from another, and who sent it"));
	Check(!Ball->IsOwner() && Ball->OwnerId == Host, TEXT("and the ball is the other's again"));
	Check(Until(Match, 20, [&] { return Ball->SureWhistles == 1; }) && Ball->Whistles == 1 && Ball->Heard == Heard + 1 && Ball->Sure == Sure + 1, TEXT("an event sent to all is heard too, and each is once"));
}

void CheckPassed(UPurrMatch* Match, ABall* Ball)
{
	Check(Ball->IsOwner() && Ball->Passes == 1 && Ball->From != Ball->OwnerId && Ball->Last.Shout == TEXT("für dich"), TEXT("the one who hosts has the ball the other passed"));
	Check(Ball->Kicks == 1 && Ball->Heard == 1 && Ball->Sure == 1 && Ball->Kicker == Ball->From && Ball->Whistles == 1 && Ball->SureWhistles == 1, TEXT("and heard the other's events, each once"));
	Check(Until(Match, 20, [&] { return Ball->Lefts == 1; }), TEXT("ON(PlayerLeft) hears who left"));
}
