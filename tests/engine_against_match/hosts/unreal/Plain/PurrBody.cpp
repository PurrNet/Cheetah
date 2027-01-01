#include "PurrBody.h"

UPrimitiveComponent* UPurrBodyComponent::Is() const
{
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent())) return Root;
	TInlineComponentArray<UPrimitiveComponent*> All(GetOwner());
	UPrimitiveComponent** First = All.FindByPredicate([](const UPrimitiveComponent* One) { return One->GetCollisionEnabled() != ECollisionEnabled::NoCollision; });
	checkf(First, TEXT("%s has a body and no collision"), *GetOwner()->GetClass()->GetName());
	return *First;
}

void UPurrBodyComponent::InitializeComponent()
{
	Super::InitializeComponent();
	UPrimitiveComponent* Its = Is();
	checkf(GravityScale == 0 || GravityScale == 1, TEXT("%s: a body of Unreal's has its gravity or none, and no scale of it"), *GetOwner()->GetClass()->GetName());
	if (Type == EPurrBodyType::Kinematic) return; // One that code moves is one that doesn't simulate
	FBodyInstance& Body = Its->BodyInstance;
	Body.DOFMode = EDOFMode::SixDOF;
	Body.bLockXTranslation = bLockXTranslation;
	Body.bLockYTranslation = bLockYTranslation;
	Body.bLockZTranslation = bLockZTranslation;
	Body.bLockXRotation = bLockXRotation;
	Body.bLockYRotation = bLockYRotation;
	Body.bLockZRotation = bLockZRotation;
	if (Plane != EPurrPlane::Project && Plane != EPurrPlane::None)
	{
		Body.DOFMode = Plane == EPurrPlane::YZPlane ? EDOFMode::YZPlane : Plane == EPurrPlane::XZPlane ? EDOFMode::XZPlane : EDOFMode::XYPlane;
		Body.bLockTranslation = Body.bLockRotation = true;
	}
	Its->SetLinearDamping(LinearDamping);
	Its->SetAngularDamping(AngularDamping);
	if (bOverrideMaxAngularVelocity) Its->SetPhysicsMaxAngularVelocityInDegrees(MaxAngularVelocity);
	Its->SetUseCCD(bUseCCD);
	Its->SetEnableGravity(GravityScale != 0);
	if (Mass > 0) Its->SetMassOverrideInKg(NAME_None, Mass);
	Its->SetSimulatePhysics(true);
	Body.SetDOFLock(Body.DOFMode); // A lock is a constraint, which only a body that simulates has
	if (!CenterOfMassOffset.IsZero()) Its->SetCenterOfMass(CenterOfMassOffset);
	if (!bStartAwake) // Which counts as the body is made
	{
		Body.bStartAwake = false;
		Its->RecreatePhysicsState();
	}
}
