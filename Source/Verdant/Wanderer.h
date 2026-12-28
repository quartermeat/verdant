#pragma once
#include "GameFramework/Character.h"

#include "PlanetWorld.h"
#include "Wanderer.generated.h"

/** First-person walker. With the mouse alone, the left button mines what it points at and otherwise walks; the right button jumps. */
UCLASS()
class AWanderer : public ACharacter
{
    GENERATED_BODY()
public:
    AWanderer();
    virtual void Tick(float DeltaSeconds) override;
    void Tune(float WalkSpeed, float JumpSpeed, float Gravity);

    FMineTarget Target;
    bool bMining = false;
    /** Holds the trigger during an unattended photo tour. */
    bool bAutoMine = false;
    /** Puts one block down where the player points. */
    void SetBlock();
    /** One tick of Lift: raises the block aimed at or stood on, or the player. Yourself keeps it to the player. */
    void Puff(float DeltaSeconds, bool bYourself = false);
    /** A short word to the player, such as why a block can't go there. */
    FString Hint;
    double HintAt = -100;
    /** Collected amounts by resource name. */
    /** When the player last added to or spent each kind in the pack they share with Carl. */
    TMap<FString, double> UsedAt;
    class APlanetWorld* GetPlanet();

private:
    /** -SetTest sets blocks, asks Carl for steps, climbs them and takes one back. */
    void TestSet(class APlayerController* PC, float DeltaSeconds);
    /** -LiftTest rides a block up and down, and jumps with and without Lift. */
    void TestLift(class APlayerController* PC, float DeltaSeconds);
    /** Seconds of lift left before the player has to land again. */
    float LiftLeft = 0, JumpHeld = 0;
    static constexpr float LiftSeconds = 0.65f;
    float TestClock = -1;
    int32 TestStage = 0;
    void UseTool(class APlayerController* PC, float DeltaSeconds);
    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Tool;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Beam;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BeamMaterial;
    UPROPERTY() TObjectPtr<class UCameraComponent> Camera;
    float Stride = 0;
    /** This press of the left button has mined something, so it must not start walking when that runs out. */
    bool bPressMined = false;
    /** This press is walking, so it must not eat the blocks it walks up to. */
    bool bPressWalks = false;
    float UntilSet = 0;
    /** Lets go of keys the game believes are held but the keyboard and mouse say are not. */
    void DropStuckKeys(class APlayerController* PC, float DeltaSeconds);
    /** Logs each change in what is moving the player, and any movement nothing asked for. */
    void LogMovement(class APlayerController* PC, float Forward, float Right, float DeltaSeconds);
    int32 StuckFrames = 0;
    float StuckFor = 0, LooseFor = 0;
    /** Movement keys the keyboard itself was seen holding down. */
    TSet<FKey> FromBoard;
    float LastAhead = 1, LastAside = 1, JumpWanted = 0;
    FString Movers;
};
