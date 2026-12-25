#include "Wrong.h"

FMatchTask AWrong::Step()
{
	co_await Match::NextTick();
}

FMatchTask AWrong::Ask()
{
	co_await Match::NextTick();
}

void AWrong::Uses()
{
	Waits();
	Never();
	Takes(Hp);
	Fine();
	Reads();
	Match::Wait(1);
	Kept = Other->Fine();
	int32 N = Fine();
}

void AWrong::Waits()
{
	co_await Match::Wait(1);
}

FMatchTask AWrong::Never()
{
	Hp--;
}

FMatchTask AWrong::Takes(int32& Number)
{
	co_await Match::NextTick();
	Number++;
}

FMatchTask AWrong::Fine()
{
	co_await Match::NextTick();
	Hp--;
}

FMatchTask AWrong::Reads()
{
	co_await Match::WaitUntil(Hp < 3);
	co_await Match::WaitWhile([this] { Hp--; });
	Match::WaitUntil([this] { return Hp < 3; });
	co_await Hp;
	co_await Other->Fine();
	int32 Got = co_await Fine();
	if (Input::IsKeyDown(EKeys::SpaceBar)) Hp++;
	return;
}

void AWrong::Tick(float DeltaSeconds)
{
	Fine();
}
