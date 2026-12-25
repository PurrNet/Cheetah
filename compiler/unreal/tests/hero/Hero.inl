// What Hero.cpp includes: simulated code may be in a file of any of C++'s kinds
void AHero::Move()
{
	FVector2D In = Input::Axis2D(EKeys::Gamepad_Left2D);
	if (Input::IsKeyDown(EKeys::W)) In.X += 1;
	if (Input::IsKeyDown(EKeys::S)) In.X -= 1.f;
	const FVector Step = FVector(In.X, In.Y, 0) * FMath::Min(Speed, TopSpeed) * Match::DeltaTime();
	AddActorWorldOffset(Step);
	Walked += Step.Size();
	Stance = Step.IsZero() ? EStance::Standing : EStance::Running;
	AddActorLocalRotation(FRotator(0, 90 * Match::DeltaTime(), 0));
	if (Input::WasKeyJustPressed(EKeys::SpaceBar) && !IsDown())
	{
		ABullet* Bullet = Match::Spawn<ABullet>(GetActorLocation() + GetActorForwardVector() * 100, GetActorQuat());
		Bullet->Shooter = this;
		Bullet->Life = 40 + Hits.Num();
		UE_LOG(LogTemp, Log, TEXT("%s fires {%d} at %.2f"), *Title, Hp, Match::Time());
	}
}
