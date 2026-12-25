class ACameraTools : public ASimulatedActor
{
    COMMAND(Local) UFUNCTION() void MissingDev(float Value);
    COMMAND(Dev, Local, WithOwnership) UFUNCTION() void Owned();
    COMMAND(Dev, Local) void MissingFunction();
    COMMAND(Dev, Local) UFUNCTION() void WithPlayer(FPlayerID Player);
    COMMAND(Dev, Local, Secret) UFUNCTION() void Hushed();
};
