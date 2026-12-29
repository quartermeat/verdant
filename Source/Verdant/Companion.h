#pragma once
#include "GameFramework/Character.h"
#include "HttpResultCallback.h"
#include "HttpRouteHandle.h"
#include "Companion.generated.h"

class APlanetWorld;
struct FHttpServerRequest;

struct FChatLine
{
    enum EWho { Friend, Carl, Notice };
    EWho Who; FString Text; int32 Id; double At;
};

/**
 * Carl's body: the same legs, reach and mining tool as the player. His mind is a separate program (Carl/main.go)
 * that reads GET /state and posts one order at a time to POST /act on 127.0.0.1:8777. The body carries each order out.
 */
UCLASS()
class ACompanion : public ACharacter
{
    GENERATED_BODY()
public:
    ACompanion();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    /** Called by both tools after taking material, never for a planned move. */
    void RecordMining(int32 Index, float Taken, bool bCarl);
    FString Doing = TEXT("waiting");
    /** The conversation, oldest first. */
    TArray<FChatLine> Chat;
    /** The player says something to Carl. */
    void Tell(const FString& Text);
    /** True while the player's last words have no answer. */
    bool OwesReply() const { return Chat.Num() && Chat.Last().Who == FChatLine::Friend; }
    /** False when no mind has asked for the state lately. */
    bool IsAwake() const;
    /** The world ends his current order and tells him why. */
    void Interrupt(const FString& Why) { Finish(Why); }
    /** He is keeping a boss busy for the player. */
    bool IsDrawing() const { return Order == EOrder::Draw; }
    bool IsMining() const { return Order == EOrder::Mine; }
    /** His mind shares the graphics card with the picture. While he thinks hard, the world holds still and the card is his. */
    void SetThinking(bool bOn);
    /** Seconds he has held the world still, or -1. */
    double ThinkingFor() const;

private:
    enum class EOrder : uint8 { None, Walk, Stand, Mine, Pour, Build, Draw, Lift, Restore, Come, Follow, Wait };
    void AddLine(FChatLine::EWho Who, const FString& Text);
    bool OnState(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnAct(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnChat(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnThink(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnVoice(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnPhoto(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    void Listen();
    void Finish(const FString& Result);
    /** Steers one tick toward Goal. True once within Near of it. */
    bool WalkToward(const FVector& Goal, float Near, float DeltaSeconds);
    void UseTool(int32 Deposit, float DeltaSeconds);
    void ShowBeam(const FVector& To, const FLinearColor& Color);
    /** Once fighting, he goes from pool to armour to heart by reflex; thinking about each step held up the player. INDEX_NONE when there is nothing yet. */
    int32 NextInFight();
    void TickPour(float DeltaSeconds);
    /** Sets the next block of what he was asked to build. */
    void TickBuild(float DeltaSeconds);
    void TickRestore(float DeltaSeconds);
    FString RestoreStep;
    void Observe(const FString& ActorName, const FString& Place, const FString& Action, const FString& Result);
    TArray<TSharedPtr<class FJsonValue>> Observations;
    FString Session;
    int32 ObservationCount = 0, LastRequest = 0;
    bool bBaseline = false;
    TSet<FString> Completed;
    uint8 Drainers[3] = {};
    void TickLift(float DeltaSeconds);
    FIntVector ToLift = FIntVector::ZeroValue;
    float Lifting = 0;
    TArray<FIntVector> ToSet;
    int32 WasSet = 0;
    float UntilSet = 0, WaitedFor = 0;
    /** Whether he can walk to this deposit from where he is: each dungeon room keeps its own. */
    bool InReach(int32 Id) const;
    /** What he takes from a dungeon spring before he stops. */
    static constexpr float Packful = 300;

    class AWardenHall* GetHall();
    UPROPERTY() TObjectPtr<AWardenHall> Hall;
    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Tool;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Beam;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BeamMaterial;
    UPROPERTY() TObjectPtr<class UCameraComponent> Camera;

    EOrder Order = EOrder::None;
    bool bRefilling = false;
    int32 Deposit = INDEX_NONE, OrderCount = 0, Stuck = 0, LineCount = 0;
    FVector Goal = FVector::ZeroVector, Checkpoint = FVector::ZeroVector;
    float Gathered = 0, StopWithin = 200, TimeLeft = 0, UntilCheck = 0, Dodge = 0, DodgeAngle = 0, UntilListen = 3;
    FString LastResult = TEXT("You just landed.");
    double HeardAt = -100, ThinkingAt = -1;
    TArray<FHttpRouteHandle> Routes;
};
