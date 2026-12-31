// Bodies that spin in a project whose Max Angular Velocity is 5000 degrees a second, 83 a tick. How far they turn in a tick isn't
// watched: Unreal's own steps come short of it, by 5 degrees at 60

#include "Scene.h"
#include "Tops.h"

using namespace Against;

namespace
{
	void Top(const TCHAR* Name, const TCHAR* Says, TFunction<void(ATop&)> Set)
	{
		Scene(Name, 0.7, Says, [Set] { Watch(TEXT("top"), Put<ATop>(V(0, 0, 0), [&](ATop& One) { One.Body->GravityScale = 0; Set(One); }), TEXT("Turns May")); });
	}
}

CASES(fast_tops)
{
	ProjectTopSpin(5000);
	Top(TEXT("given"), TEXT("It is given 9000 degrees a second."), [](ATop& One) { One.Spin = V(0, 0, 9000); });
	Top(TEXT("slower"), TEXT("It is given 4500 degrees a second, less than the project's."), [](ATop& One) { One.Spin = V(0, 0, 4500); });
	Top(TEXT("own"), TEXT("Its own Max Angular Velocity is 3000."), [](ATop& One) { One.Spin = V(0, 0, 9000); One.Body->bOverrideMaxAngularVelocity = true; One.Body->MaxAngularVelocity = 3000; });
}
