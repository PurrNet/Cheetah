// Bodies that spin in a project whose Max Angular Velocity is 420 degrees a second

#include "Scene.h"
#include "Tops.h"

using namespace Against;

namespace
{
	void Top(const TCHAR* Name, const TCHAR* Says, TFunction<void(ATop&)> Set, const TCHAR* Of = TEXT("Turns May"))
	{
		Scene(Name, 0.7, Says, [Set, Of] { Watch(TEXT("top"), Put<ATop>(V(0, 0, 0), [&](ATop& One) { One.Body->GravityScale = 0; Set(One); }), Of); });
	}
}

CASES(slow_tops)
{
	ProjectTopSpin(420);
	Top(TEXT("given"), TEXT("It is given 1200 degrees a second."), [](ATop& One) { One.Spin = V(0, 0, 1200); }, TEXT("turn Turns May"));
	Top(TEXT("slower"), TEXT("It is given 400 degrees a second, less than the project's."), [](ATop& One) { One.Spin = V(0, 0, 400); }, TEXT("turn Turns May"));
	Top(TEXT("about_two_axes"), TEXT("It is given 1000 degrees a second about a slanted axis, and keeps the axis."), [](ATop& One) { One.Spin = V(600, 0, 800); }, TEXT("turn Turns May"));
	Top(TEXT("pushed"), TEXT("A torque turns it faster and faster, up to the project's limit."), [](ATop& One) { One.Torque = V(0, 0, 1200); }, TEXT("Turns May"));
	Top(TEXT("own"), TEXT("Its own Max Angular Velocity is 900."), [](ATop& One) { One.Spin = V(0, 0, 1200); One.Body->bOverrideMaxAngularVelocity = true; One.Body->MaxAngularVelocity = 900; });
	Top(TEXT("set"), TEXT("Its code gives it a Max Angular Velocity of 800 as it plays."), [](ATop& One) { One.Spin = V(0, 0, 1200); One.bAlways = true; One.Sets = ETop::Degrees; One.To = 800; });
	Top(TEXT("set_radians"), TEXT("Its code gives it one of 3 radians a second."), [](ATop& One) { One.Spin = V(0, 0, 1200); One.bAlways = true; One.Sets = ETop::Radians; One.To = 3; });
	Top(TEXT("more"), TEXT("Its code adds 200 degrees a second to the project's."), [](ATop& One) { One.Spin = V(0, 0, 1200); One.bAlways = true; One.Sets = ETop::MoreDegrees; One.To = 200; });
	Top(TEXT("more_of_its_own"), TEXT("Its code adds 2 radians a second to its own of 300 degrees."), [](ATop& One)
	{
		One.Spin = V(0, 0, 1200);
		One.bAlways = true;
		One.Body->bOverrideMaxAngularVelocity = true;
		One.Body->MaxAngularVelocity = 300;
		One.Sets = ETop::MoreRadians;
		One.To = 2;
	});
	Scene(TEXT("kinematic"), 0.7, TEXT("One that code turns by 15 degrees a tick, 900 a second."), []
	{
		Watch(TEXT("turned"), Put<ATurned>(V(0, 0, 0), [](ATurned& One) { One.Each = 15; }), TEXT("turn"));
	});
}
