#pragma once
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "Dungeon.generated.h"

class ACompanion;
class APlanetWorld;
class UPointLightComponent;
class UStaticMeshComponent;

/** One number of a fight that World/bosses.json can change while the game runs. A key that is missing there means the usual value. */
struct FKnob
{
    FKnob(const TCHAR* InKey, float& InValue, float InLeast, float InMost) : Key(InKey), Value(&InValue), Usual(InValue), Least(InLeast), Most(InMost) {}
    const TCHAR* Key;
    float* Value;
    float Usual, Least, Most;
};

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
    /** The next point to walk to on the way there, around whatever stands between. */
    virtual FVector Around(const FVector& From, const FVector& To) const { return To; }
    /** The spring in this room that refills what a basin takes, or INDEX_NONE. Carl then keeps pouring by himself. */
    virtual int32 SpringFor(int32 Basin) const { return INDEX_NONE; }
    /** Where Carl should pour next, by reflex. INDEX_NONE when there is nothing left to fill. */
    virtual int32 NextPour(int32 Current) const { return Current; }
    /** Pulls a spot someone points at onto the block cell meant for it, such as a hole to plug. False when this place has none there. */
    virtual bool SnapBlock(const FVector& P, FIntVector& Cell) const { return false; }
    /** The cell that would stop this gate's leak, while it leaks. */
    virtual bool LeakPlug(FIntVector& Cell) const { return false; }
    /** Whether a block holds in this cell. Dungeons take none unless they are made for them. */
    virtual bool AllowsBlock(const FIntVector& Cell) const { return false; }
    /** The cells Carl should fill in here when asked to build. */
    virtual TArray<FIntVector> PlanBlocks(const FString& Shape, const FVector& Spot) const { return {}; }
    /** What a shut basin waits for, when Carl may stand ready to pour into it. Empty when waiting is no use. */
    virtual FString WaitToPour() const { return FString(); }
    /** Whether something in here can be drawn away from the player, and where Carl should stand to do it. */
    virtual bool WantsDecoy() const { return false; }
    virtual FVector DecoySpot() const { return FVector::ZeroVector; }
    /** What the soundtrack plays in here (FScore::ETune), and how tense it is, from 0 to 1. Once its boss is at peace, the planet's own song comes in. */
    virtual int32 Tune() const { return 0; }
    virtual float Tension() const { return 0; }
    /** Where every gate of the ring stands. */
    static TArray<FVector2D> AllGates();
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
    /** A sealed gate in the ring, with the basin that opens it for good. Wants names its liquid, or is empty for any. High puts the basin up on a pillar, to be poured into from above. */
    void BuildGate(const FVector2D& Place, int32 Basin, const TCHAR* Key, const TCHAR* Wants, float Full, FLinearColor Glow, float High = 0);
    /** True when the player walks in. Says Hint when they come near while it is sealed. */
    bool TickGate(const TCHAR* Hint);
    bool IsOpen() const { return bOpen; }
    FVector BasinPlace() const { return BasinAt; }
    /** How fast a broken gate basin loses what is poured in. */
    virtual float GateLeak() const { return 0; }
    /** Reads this fight's section of World/bosses.json again when the file has changed. True when a number did. */
    bool Retune(const TCHAR* Section, TArrayView<const FKnob> Knobs);
    /** Gives a deposit a new size and keeps it as full as it was. */
    void Resize(int32 Id, float Full);
    /** Finds the player and Carl. False until the player is here. */
    bool FindPeople();
    UStaticMeshComponent* Part(const struct FShape& Shape, const TCHAR* Material, USceneComponent* Parent);
    UPointLightComponent* Lamp(const FVector& At, FLinearColor Color, float Candelas, float Reach);
    class UBoxComponent* Block(const FVector& At, const FVector& Half, float Yaw = 0);

    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class ACharacter> Player;
    UPROPERTY() TObjectPtr<ACompanion> Carl;

private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DarkVeil;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LitVeil;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateWater;
    FVector BasinAt = FVector::ZeroVector;
    FVector2D GateAt = FVector2D::ZeroVector;
    FString GateKey;
    int32 GateId = INDEX_NONE;
    FDateTime TunedAt = FDateTime::MinValue();
    double NextLook = 0;
    bool bOpen = false, bNear = false;
};
