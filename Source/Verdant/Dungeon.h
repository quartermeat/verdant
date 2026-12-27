#pragma once
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "Dungeon.generated.h"

class ACompanion;
class APlanetWorld;
class UPointLightComponent;
class UStaticMeshComponent;

/** What every dungeon shares: a closed room high above the planet, its gate on the ground, and messages for the player and Carl. */
UCLASS(Abstract)
class ADungeon : public AActor
{
    GENERATED_BODY()
public:
    ADungeon();
    virtual void BeginPlay() override;
    /** The dungeon whose room holds this point, or null outdoors. */
    static ADungeon* At(const UWorld* World, const FVector& P);
    virtual bool Holds(const FVector& P) const { return false; }
    /** Keeps a walking goal inside the walls. */
    virtual FVector Clamp(const FVector& P) const { return P; }
    /** Where Carl should walk to get as near to this point as he safely can. */
    virtual FVector Reachable(const FVector& P) const { return P; }
    /** What Carl senses in here. */
    virtual TSharedRef<FJsonObject> Describe() const { return MakeShared<FJsonObject>(); }

    /** The reserved deposits inside its room: FirstId up to, not including, EndId. */
    int32 FirstId = 0, EndId = 0;
    bool bInside = false;
    FString Event;
    int32 EventId = 0;
    double EventAt = -100;

protected:
    void Announce(const FString& Text);
    void Send(class ACharacter* Who, const FVector& To, float Yaw);
    /** Finds the player and Carl. False until the player is here. */
    bool FindPeople();
    UStaticMeshComponent* Part(const struct FShape& Shape, const TCHAR* Material, USceneComponent* Parent);
    UPointLightComponent* Lamp(const FVector& At, FLinearColor Color, float Candelas, float Reach);
    class UBoxComponent* Block(const FVector& At, const FVector& Half, float Yaw = 0);

    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class ACharacter> Player;
    UPROPERTY() TObjectPtr<ACompanion> Carl;
};
