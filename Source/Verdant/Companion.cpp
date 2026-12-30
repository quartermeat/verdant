#include "Companion.h"
#include "Blocks.h"
#include "BellYard.h"
#include "Stonehenge.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "Kismet/GameplayStatics.h"
#include "Music.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PlanetWorld.h"
#include "PlantShapes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "Wanderer.h"
#include "WardenHall.h"

DEFINE_LOG_CATEGORY_STATIC(LogCarl, Log, All);

namespace
{
    // -CarlPort= lets a test run beside the real game.
    uint32 CarlPort()
    {
        static const uint32 Chosen = [] { uint32 P = 8777; FParse::Value(FCommandLine::Get(), TEXT("-CarlPort="), P); return P; }();
        return Chosen;
    }
    const TCHAR* Compass[] = {TEXT("north"), TEXT("northeast"), TEXT("east"), TEXT("southeast"), TEXT("south"), TEXT("southwest"), TEXT("west"), TEXT("northwest")};
    // +X is north and +Y is east.
    FVector Bearing(int32 I) { return FRotator(0, I * 45.f, 0).Vector(); }
    const TCHAR* Direction(const FVector& D) { return Compass[(FMath::RoundToInt(D.Rotation().Yaw / 45) + 8) % 8]; }
    double Metres(double Cm) { return FMath::RoundToDouble(Cm / 10) / 10; }

    void Reply(const FHttpResultCallback& Done, const TSharedRef<FJsonObject>& O)
    {
        FString Text;
        FJsonSerializer::Serialize(O, TJsonWriterFactory<>::Create(&Text));
        Done(FHttpServerResponse::Create(Text, TEXT("application/json")));
    }
    TSharedRef<FJsonObject> PackJson(const TMap<FString, float>& Pack)
    {
        const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
        for (const TPair<FString, float>& P : Pack) O->SetNumberField(P.Key, FMath::FloorToInt(P.Value));
        return O;
    }
    TSharedPtr<FJsonObject> Parse(const FHttpServerRequest& R)
    {
        const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(R.Body.GetData()), R.Body.Num());
        TSharedPtr<FJsonObject> O;
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Text.Length(), Text.Get())), O);
        return O;
    }
    // Web pages send an Origin header; Carl's program does not.
    bool FromWebPage(const FHttpServerRequest& R) { return R.Headers.Contains(TEXT("Origin")); }
}

ACompanion::ACompanion()
{
    PrimaryActorTick.bCanEverTick = true;
    // He must never block the player's way.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    GetCapsuleComponent()->InitCapsuleSize(38, 78);
    const auto Part = [this](const TCHAR* Name)
    {
        UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        C->SetupAttachment(GetCapsuleComponent());
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return C;
    };
    Body = Part(TEXT("Body")); Tool = Part(TEXT("Tool")); Beam = Part(TEXT("Beam"));
    Tool->SetRelativeLocation(FVector(34, 40, 4));
    Beam->SetUsingAbsoluteLocation(true); Beam->SetUsingAbsoluteRotation(true); Beam->SetUsingAbsoluteScale(true);
    Beam->SetCastShadow(false);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(GetCapsuleComponent());
    Camera->SetUsingAbsoluteLocation(true); Camera->SetUsingAbsoluteRotation(true);
    Camera->SetFieldOfView(85);
    UCharacterMovementComponent* Move = GetCharacterMovement();
    Move->bRunPhysicsWithNoController = true;
    Move->MaxWalkSpeed = 480; Move->JumpZVelocity = 620; Move->GravityScale = 0.75f;
    Move->AirControl = 0.45f; Move->MaxAcceleration = 1800;
    Move->SetWalkableFloorAngle(52); Move->MaxStepHeight = 55;
}

void ACompanion::BeginPlay()
{
    Super::BeginPlay();
    Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    Session = FGuid::NewGuid().ToString();
    Body->SetStaticMesh(Plants::Robot().Build(this));
    Tool->SetStaticMesh(Plants::MiningTool().Build(this));
    Beam->SetStaticMesh(Plants::Beam().Build(this));
    UMaterialInterface* Shell = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Verdant/M_Tool.M_Tool"));
    Body->SetMaterial(0, Shell); Tool->SetMaterial(0, Shell);
    if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Verdant/M_Beam.M_Beam"))) Beam->SetMaterial(0, BeamMaterial = UMaterialInstanceDynamic::Create(M, this));
    Beam->SetVisibility(false);

    const TSharedPtr<IHttpRouter> Router = FHttpServerModule::Get().GetHttpRouter(CarlPort());
    if (!Router) return;
    Routes.Add(Router->BindRoute(FHttpPath(TEXT("/state")), EHttpServerRequestVerbs::VERB_GET, FHttpRequestHandler::CreateUObject(this, &ACompanion::OnState)));
    Routes.Add(Router->BindRoute(FHttpPath(TEXT("/act")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateUObject(this, &ACompanion::OnAct)));
    Routes.Add(Router->BindRoute(FHttpPath(TEXT("/chat")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateUObject(this, &ACompanion::OnChat)));
    Routes.Add(Router->BindRoute(FHttpPath(TEXT("/photo")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateUObject(this, &ACompanion::OnPhoto)));
    Routes.Add(Router->BindRoute(FHttpPath(TEXT("/think")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateUObject(this, &ACompanion::OnThink)));
    Routes.Add(Router->BindRoute(FHttpPath(TEXT("/voice")), EHttpServerRequestVerbs::VERB_POST, FHttpRequestHandler::CreateUObject(this, &ACompanion::OnVoice)));
    Listen();
}

void ACompanion::Listen()
{
    // For about a minute after the last game closes, the system can still hold the port, so Tick keeps trying.
    FHttpServerModule& Http = FHttpServerModule::Get();
    if (Http.IsListening(CarlPort(), Http.GetHttpRouter(CarlPort()))) return;
    const bool bOpen = Http.StartListener(CarlPort()).IsValid();
    UE_LOG(LogCarl, Display, TEXT("Port %u %s"), CarlPort(), bOpen ? TEXT("is open for Carl's mind") : TEXT("is busy; trying again soon"));
}

void ACompanion::EndPlay(const EEndPlayReason::Type Reason)
{
    if (FHttpServerModule::IsAvailable())
        if (const TSharedPtr<IHttpRouter> Router = FHttpServerModule::Get().GetHttpRouter(CarlPort()))
            for (const FHttpRouteHandle& Route : Routes) if (Route) Router->UnbindRoute(Route);
    Super::EndPlay(Reason);
}

AWardenHall* ACompanion::GetHall()
{
    if (!Hall) Hall = Cast<AWardenHall>(UGameplayStatics::GetActorOfClass(this, AWardenHall::StaticClass()));
    return Hall;
}

bool ACompanion::IsAwake() const { return GetWorld()->GetRealTimeSeconds() - HeardAt < 15; }

double ACompanion::ThinkingFor() const { return ThinkingAt < 0 ? -1 : GetWorld()->GetRealTimeSeconds() - ThinkingAt; }

void ACompanion::SetThinking(bool bOn)
{
    if (bOn == (ThinkingAt >= 0)) return;
    if (!bOn) UE_LOG(LogCarl, Display, TEXT("Thought for %.1f s"), ThinkingFor());
    ThinkingAt = bOn ? GetWorld()->GetRealTimeSeconds() : -1;
    UGameplayStatics::SetGamePaused(this, bOn);
    // Even a still picture is redrawn, so draw it seldom.
    GEngine->SetMaxFPS(bOn ? 20 : 100);
}

bool ACompanion::OnThink(const FHttpServerRequest& Request, const FHttpResultCallback& Done)
{
    if (FromWebPage(Request)) return false;
    const TSharedPtr<FJsonObject> In = Parse(Request);
    bool bOn = false;
    if (In) In->TryGetBoolField(TEXT("on"), bOn);
    SetThinking(bOn);
    const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
    Out->SetBoolField(TEXT("ok"), true);
    Reply(Done, Out);
    return true;
}

bool ACompanion::OnVoice(const FHttpServerRequest& Request, const FHttpResultCallback& Done)
{
    if (FromWebPage(Request)) return false;
    const FString* Rate = Request.QueryParams.Find(TEXT("rate"));
    const int32 Hertz = Rate ? FCString::Atoi(**Rate) : 0;
    const bool bGood = Hertz >= 8000 && Hertz <= 48000;
    if (AMusic* Music = Cast<AMusic>(UGameplayStatics::GetActorOfClass(this, AMusic::StaticClass())); Music && bGood) Music->Speak(Request.Body, Hertz);
    const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
    Out->SetBoolField(TEXT("ok"), bGood);
    Reply(Done, Out);
    return true;
}

void ACompanion::AddLine(FChatLine::EWho Who, const FString& Text)
{
    const FString Clean = Text.Replace(TEXT("\n"), TEXT(" ")).TrimStartAndEnd().Left(400);
    if (Clean.IsEmpty()) return;
    Chat.Add({Who, Clean, ++LineCount, GetWorld()->GetRealTimeSeconds()});
    if (Chat.Num() > 40) Chat.RemoveAt(0);
    UE_LOG(LogCarl, Display, TEXT("%s: %s"), Who == FChatLine::Friend ? TEXT("Friend") : Who == FChatLine::Carl ? TEXT("Carl") : TEXT("Notice"), *Clean);
}

void ACompanion::Tell(const FString& Text)
{
    AddLine(FChatLine::Friend, Text);
    LastRequest = LineCount;
    // Interrupt even a model call in flight. Reject its stale action below.
    FString Words = Text.ToLower().TrimStartAndEnd();
    for (const TCHAR* Mark : {TEXT(","), TEXT("."), TEXT("!"), TEXT("?")}) Words.ReplaceInline(Mark, TEXT(""));
    Words.RemoveFromStart(TEXT("carl "));
    Words.RemoveFromStart(TEXT("please "));
    Words.RemoveFromEnd(TEXT(" carl"));
    Words.RemoveFromEnd(TEXT(" please"));
    if (Words == TEXT("stop") || Words == TEXT("wait") || Words == TEXT("stay") || Words == TEXT("hold on"))
    {
        SetThinking(false);
        Order = EOrder::Wait;
        Doing = TEXT("waiting for you");
        GetCharacterMovement()->StopMovementImmediately();
    }
    if (!IsAwake()) AddLine(FChatLine::Notice, TEXT("Carl is asleep and can't hear you. His model or his program isn't running."));
}

void ACompanion::Finish(const FString& Result)
{
    UE_LOG(LogCarl, Display, TEXT("%s"), *Result);
    LastResult = Result;
    Order = EOrder::None;
    Doing = TEXT("thinking");
}

void ACompanion::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Planet) return;
    // Loaded victories are progress, not observations of this session.
    if (!bBaseline) { Completed = Planet->Progress.Beaten; bBaseline = true; }
    for (const FString& Key : Planet->Progress.Beaten)
        if (!Completed.Contains(Key))
        {
            Completed.Add(Key);
            Observe(TEXT("pair"), Key, TEXT("complete"), TEXT("completed"));
        }
    if (Planet->AllDeposits().Num() >= 3)
        for (int32 I = 0; I < 3; ++I)
            if (Planet->AllDeposits()[I].Left >= Planet->AllDeposits()[I].Full) Drainers[I] = 0;
    const float Clock = GetWorld()->GetTimeSeconds();
    if ((UntilListen -= DeltaSeconds) <= 0) { UntilListen = 3; Listen(); }
    Beam->SetVisibility(false);
    Body->SetRelativeLocation(FVector(0, 0, FMath::Sin(Clock * 2.2f) * 4));

    // Reshaped ground may have risen over him.
    FVector P = GetActorLocation();
    if (const float Floor = Planet->HeightAt(P.X, P.Y); P.Z < Floor) { P.Z = Floor + 90; TeleportTo(P, GetActorRotation(), false, true); }

    if (Order != EOrder::None && Order != EOrder::Wait && !IsAwake()) Finish(TEXT("Stopped: the mind went quiet."));
    if (Order != EOrder::None && Order != EOrder::Follow && Order != EOrder::Wait && Order != EOrder::Draw && !(Order == EOrder::Pour && ADungeon::At(GetWorld(), GetActorLocation())) && (TimeLeft -= DeltaSeconds) <= 0)
        Finish(FString::Printf(TEXT("Gave up %s: it took too long. The way may be blocked."), *Doing));

    if (Order == EOrder::Walk)
    {
        if (WalkToward(Goal, StopWithin, DeltaSeconds)) Finish(TEXT("Arrived."));
    }
    else if (Order == EOrder::Stand)
    {
        if (!GetHall() || !Hall->IsApproach()) Finish(TEXT("Left Two Stones."));
        else if (WalkToward(Goal, 105, DeltaSeconds))
        {
            Order = EOrder::Wait;
            Doing = TEXT("holding a floor stone");
            GetCharacterMovement()->StopMovementImmediately();
        }
    }
    else if (Order == EOrder::Follow)
    {
        // Stays close until he gets another order.
        if (const APawn* Friend = UGameplayStatics::GetPlayerPawn(this, 0)) WalkToward(Friend->GetActorLocation(), 450, DeltaSeconds);
    }
    else if (Order == EOrder::Come)
    {
        const APawn* Friend = UGameplayStatics::GetPlayerPawn(this, 0);
        if (!Friend || WalkToward(Friend->GetActorLocation(), 350, DeltaSeconds)) Finish(TEXT("Reached your friend."));
    }
    else if (Order == EOrder::Mine)
    {
        const TArray<FDeposit>& All = Planet->AllDeposits();
        const bool bSpent = !All.IsValidIndex(Deposit) || All[Deposit].Left <= 0 || All[Deposit].bLocked;
        if (bSpent && Deposit < APlanetWorld::WardenDeposits && GetHall() && Hall->bInside && !Hall->IsBeaten())
        {
            if (const int32 Next = NextInFight(); Next != INDEX_NONE)
            {
                Deposit = Next; TimeLeft = 60;
                Doing = TEXT("mining ") + Planet->NameOf(All[Next]);
                UE_LOG(LogCarl, Display, TEXT("Goes on to the %s"), *Planet->NameOf(All[Next]));
            }
        }
        else if (Gathered >= Packful && All[Deposit].Flow > 1) Finish(FString::Printf(TEXT("Took a packful from the %s."), *Planet->NameOf(All[Deposit])));
        else if (bSpent)
        {
            const FString Name = All.IsValidIndex(Deposit) ? Planet->NameOf(All[Deposit]) : FString(TEXT("deposit"));
            Finish(FString::Printf(TEXT("Collected %d from the %s. It is now empty."), FMath::RoundToInt(Gathered), *Name));
        }
        else if (WalkToward(All[Deposit].Place.GetLocation(), Planet->ToolReach() * 0.45f, DeltaSeconds)) UseTool(Deposit, DeltaSeconds);
    }

    else if (Order == EOrder::Pour) TickPour(DeltaSeconds);
    else if (Order == EOrder::Build) TickBuild(DeltaSeconds);
    else if (Order == EOrder::Restore) TickRestore(DeltaSeconds);
    else if (Order == EOrder::Lift) TickLift(DeltaSeconds);
    else if (Order == EOrder::Draw)
    {
        // He keeps opposite the player, in plain sight, until the thing is done or he is asked something else.
        const ADungeon* Room = ADungeon::At(GetWorld(), GetActorLocation());
        if (!Room || !Room->WantsDecoy()) Finish(TEXT("There is nothing left to draw away."));
        else if (WalkToward(Room->DecoySpot(), 260, DeltaSeconds) && FMath::Fmod(Clock, 1.6f) < DeltaSeconds) { Jump(); }
        else StopJumping();
    }

    // The chase view behind his shoulder, kept above the ground.
    const FRotator Behind(0, GetActorRotation().Yaw, 0);
    FVector Eye = GetActorLocation() + Behind.RotateVector(FVector(-400, 110, 150));
    Eye.Z = FMath::Max(Eye.Z, Planet->HeightAt(Eye.X, Eye.Y) + 90);
    Eye = FMath::VInterpTo(Camera->GetComponentLocation(), Eye, DeltaSeconds, 3);
    if (FVector::DistSquared(Eye, GetActorLocation()) > FMath::Square(1500.f)) Eye = GetActorLocation() + FVector(-400, 0, 200);
    Camera->SetWorldLocationAndRotation(Eye, (GetActorLocation() + Behind.Vector() * 250 + FVector(0, 0, 40) - Eye).Rotation());
}

bool ACompanion::InReach(int32 Id) const
{
    if (const ADungeon* Room = ADungeon::At(GetWorld(), GetActorLocation()))
    {
        if (const AWardenHall* Warden = Cast<AWardenHall>(Room); Warden && Warden->IsApproach()) return false;
        if (Id < Room->FirstId || Id >= Room->EndId) return false;
        // An approach and its boss arena share the same dungeon actor.
        const FVector At = Planet->AllDeposits()[Id].Place.GetLocation();
        return FVector::Dist(GetActorLocation(), At) < 7500;
    }
    return Id == APlanetWorld::GateBasin || Id == APlanetWorld::GardenBasin || Id == APlanetWorld::SluiceBasin || Id == APlanetWorld::WindBasin ||
        Id == APlanetWorld::BellBasin || (Id >= APlanetWorld::RingStart && Id < APlanetWorld::RingStart + 8) || Id >= APlanetWorld::DungeonDeposits;
}

void ACompanion::TickPour(float DeltaSeconds)
{
    const TArray<FDeposit>& All = Planet->AllDeposits();
    const float Near = Planet->ToolReach() * 0.45f;
    // In a dungeon he keeps at it by reflex: on to the next basin that needs him, and back to the spring when he runs out.
    const ADungeon* Room = ADungeon::At(GetWorld(), GetActorLocation());
    if (Room)
    {
        const int32 Next = Room->NextPour(Deposit);
        if (Next == INDEX_NONE) { Finish(TEXT("There is nothing left to fill.")); return; }
        if (Next != Deposit)
        {
            Deposit = Next; bRefilling = false; Doing = TEXT("pouring into the ") + Planet->NameOf(All[Next]);
            UE_LOG(LogCarl, Display, TEXT("Goes on to the %s"), *Planet->NameOf(All[Next]));
        }
    }
    const FDeposit& Basin = All[Deposit];
    const int32 Spring = Room ? Room->SpringFor(Deposit) : INDEX_NONE, Liquid = Planet->LiquidFor(Planet->Progress.Pack, Basin);
    if (Spring == INDEX_NONE)
    {
        if (Basin.Left >= Basin.Full) { Finish(FString::Printf(TEXT("The %s is full."), *Planet->NameOf(Basin))); return; }
        if (Liquid == INDEX_NONE) { Finish(Basin.Wants.IsEmpty() ? FString(TEXT("You have no liquid left to pour. Mine some first.")) : FString::Printf(TEXT("You have no %s left to pour. Mine some first."), *Basin.Wants)); return; }
    }
    else if (Liquid == INDEX_NONE) bRefilling = true;
    if (bRefilling)
    {
        if (Planet->Progress.Pack.FindRef(Planet->Kind(All[Spring].Kind).Name) >= (All[Spring].Flow > 1 ? Packful : 120)) bRefilling = false;
        else if (WalkToward(All[Spring].Place.GetLocation(), Near, DeltaSeconds) && All[Spring].Left > 0) UseTool(Spring, DeltaSeconds);
        return;
    }
    if (!WalkToward(Basin.Place.GetLocation(), Near, DeltaSeconds)) return;
    if (Planet->Pour(Planet->Progress.Pack, Deposit, DeltaSeconds) != INDEX_NONE) ShowBeam(Basin.Place.GetLocation() + FVector(0, 0, 70 * Basin.Place.GetScale3D().X), Planet->Kind(Liquid).Color);
}

void ACompanion::TickBuild(float DeltaSeconds)
{
    if (ToSet.IsEmpty()) { Finish(FString::Printf(TEXT("Built it with %d blocks."), WasSet)); return; }
    const FVector At = ABlocks::Middle(ToSet[0]);
    const FVector Away = (GetActorLocation() - At) * FVector(1, 1, 0);
    // He stands back a little, so he isn't in the way of his own work.
    if (Away.Size() < 230) { AddMovementInput(Away.IsNearlyZero() ? -GetActorForwardVector() : Away.GetSafeNormal()); }
    else if (Away.Size() > 800 && !WalkToward(At, 700, DeltaSeconds)) return;
    SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, (-Away).Rotation().Yaw, 0), DeltaSeconds, 6));
    if (WasSet && UntilSet > 0.12f) ShowBeam(At, FLinearColor(1, 0.9f, 0.7f));
    if ((UntilSet -= DeltaSeconds) > 0) return;
    const FString Why = Planet->GetBlocks()->SetIn(ToSet[0], Planet->Progress.Pack);
    if (Why.IsEmpty()) { ++WasSet; UntilSet = 0.25f; WaitedFor = 0; ToSet.RemoveAt(0); return; }
    // Someone in the way may move; anything else will not change.
    if (Why.Contains(TEXT("stands there")) && (WaitedFor += 0.25f) < 4) { UntilSet = 0.25f; return; }
    WaitedFor = 0;
    if (Why.Contains(TEXT("solids")) || Why.Contains(TEXT("no more blocks"))) { ToSet.Reset(); Finish(FString::Printf(TEXT("Stopped after %d blocks: %s."), WasSet, *Why)); return; }
    ToSet.RemoveAt(0);
}

void ACompanion::TickRestore(float DeltaSeconds)
{
    AStonehenge* Ring = Cast<AStonehenge>(UGameplayStatics::GetActorOfClass(this, AStonehenge::StaticClass()));
    if (!Ring || Ring->Next() != RestoreStep || ADungeon::At(GetWorld(), GetActorLocation()))
    {
        Finish(TEXT("The arch has changed. Check the next step."));
        return;
    }
    const FVector Target = Ring->Target();
    if (!WalkToward(Target, 500, DeltaSeconds)) return;
    const FVector Eye = GetActorLocation() + FVector(0, 0, 65), Aim = (Target - Eye).GetSafeNormal();
    const bool bLift = RestoreStep == TEXT("lift");
    const bool bTried = bLift ? Ring->TryLift(Eye, Aim, DeltaSeconds) : Ring->TrySet(Eye, Aim);
    if (Ring->Next() != RestoreStep)
    {
        Observe(TEXT("carl"), TEXT("Stonehenge"), RestoreStep, bLift ? TEXT("raised") : TEXT("supported"));
        Finish(bLift ? TEXT("Raised the lintel.") : TEXT("Set the support."));
    }
    else if (!bTried || !bLift || (Lifting += DeltaSeconds) > 3)
        Finish(bLift ? TEXT("Could not lift. Check gas and reach.") : TEXT("Could not set. Check solids and reach."));
}

void ACompanion::TickLift(float DeltaSeconds)
{
    ABlocks* Blocks = Planet->GetBlocks();
    const int32 Index = Blocks->IndexOf(ToLift);
    if (Index == INDEX_NONE) { Finish(TEXT("That block is gone.")); return; }
    if (!WalkToward(ABlocks::Middle(ToLift), 700, DeltaSeconds)) return;
    const int32 Gas = Planet->SpendGas(Planet->Progress.Pack, DeltaSeconds);
    if (Gas == INDEX_NONE) { Finish(TEXT("You have no gas left to lift with. Mine Aether or Mistral.")); return; }
    ShowBeam(Blocks->Where(Index), Planet->Kind(Gas).Color);
    if ((!Blocks->Lift(Index, DeltaSeconds) && Lifting > 0.5f) || (Lifting += DeltaSeconds) > 3.2f) Finish(TEXT("Finished lifting. Check the block before stepping off."));
}

int32 ACompanion::NextInFight()
{
    const TArray<FDeposit>& All = Planet->AllDeposits();
    // An opening comes first.
    for (int32 I = 3; I < APlanetWorld::WardenDeposits; ++I) if (All[I].Left > 0 && !All[I].bLocked) return I;
    // Then the pool the player is farthest from, which shares the work and still helps with the last one.
    const APawn* Friend = UGameplayStatics::GetPlayerPawn(this, 0);
    int32 Best = INDEX_NONE;
    float Far = -1;
    for (int32 I = 0; I < 3; ++I)
        if (const float D = Friend ? FVector::Dist2D(Friend->GetActorLocation(), All[I].Place.GetLocation()) : 0; All[I].Left > 0 && D > Far) { Far = D; Best = I; }
    return Best;
}

bool ACompanion::WalkToward(const FVector& Wanted, float Near, float DeltaSeconds)
{
    const FVector Here = GetActorLocation();
    const ADungeon* Room = ADungeon::At(GetWorld(), Here);
    const FVector To = Room ? Room->Reachable(Wanted) : Wanted;
    const FVector Way = (To - Here) * FVector(1, 1, 0);
    const auto Face = [&](const FVector& D) { SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, D.Rotation().Yaw, 0), DeltaSeconds, 6)); };
    if (Way.Size() < Near) { Face(Way); return true; }

    // Little progress since the last check means a trunk or rock is in the way: hop and step around it.
    if ((UntilCheck -= DeltaSeconds) <= 0)
    {
        if (FVector::Dist2D(Here, Checkpoint) < 150)
        {
            ++Stuck;
            Jump();
            Dodge = 1.2f; DodgeAngle = Stuck % 2 ? 80 : -80;
        }
        Checkpoint = Here; UntilCheck = 1;
    }
    else if (UntilCheck < 0.7f) StopJumping();
    Dodge -= DeltaSeconds;

    // Indoors the floor is flat, so only outdoor ground needs reading.
    if (Room)
    {
        const FVector D = FRotator(0, (Room->Around(Here, To) - Here).Rotation().Yaw + (Dodge > 0 ? DodgeAngle : 0), 0).Vector();
        AddMovementInput(D);
        Face(D);
        return false;
    }

    // Turn as little as possible from the straight line to stay out of lakes and off cliffs.
    FVector Best = Way.GetSafeNormal();
    const float Bias = Dodge > 0 ? DodgeAngle : 0;
    for (const float Turn : {0.f, 25.f, -25.f, 50.f, -50.f, 80.f, -80.f, 115.f, -115.f})
    {
        const FVector D = FRotator(0, Way.Rotation().Yaw + Bias + Turn, 0).Vector(), Q = Here + D * 350;
        const float Next = Planet->HeightAt(Q.X, Q.Y);
        if (Next < Planet->WaterHeight() + 20 || Next - (Here.Z - 78) > 400) continue;
        Best = D;
        break;
    }
    AddMovementInput(Best);
    Face(Best);
    return false;
}

void ACompanion::UseTool(int32 Index, float DeltaSeconds)
{
    const FDeposit& D = Planet->AllDeposits()[Index];
    FMineTarget Target;
    Target.Kind = D.Kind; Target.Deposit = Index;
    Target.Point = D.Place.GetLocation() + FVector(0, 0, 60 * D.Place.GetScale3D().X);
    const FResourceKind& Kind = Planet->Kind(D.Kind);
    const float Taken = Planet->Mine(Target, DeltaSeconds);
    RecordMining(Index, Taken, true);
    Planet->Progress.Pack.FindOrAdd(Kind.Name) += Taken; Gathered += Taken;
    ShowBeam(Target.Point, Kind.Color);
}

void ACompanion::RecordMining(int32 Index, float Taken, bool bCarl)
{
    if (!Planet || Taken <= 0 || Index < 0 || Index >= 3) return;
    const FDeposit& Pool = Planet->AllDeposits()[Index];
    Drainers[Index] |= bCarl ? 1 : 2;
    if (Pool.Left > 0) return;
    Observe(Drainers[Index] == 3 ? TEXT("pair") : bCarl ? TEXT("carl") : TEXT("friend"),
            TEXT("Warden"), Pool.Label, TEXT("drained"));
    Drainers[Index] = 0;
}

void ACompanion::Observe(const FString& ActorName, const FString& Place, const FString& Action, const FString& Result)
{
    const auto Event = MakeShared<FJsonObject>();
    Event->SetNumberField(TEXT("id"), ++ObservationCount);
    Event->SetStringField(TEXT("actor"), ActorName);
    Event->SetStringField(TEXT("place"), Place);
    Event->SetStringField(TEXT("action"), Action);
    Event->SetStringField(TEXT("result"), Result);
    Observations.Add(MakeShared<FJsonValueObject>(Event));
    if (Observations.Num() > 32) Observations.RemoveAt(0);
}

void ACompanion::ShowBeam(const FVector& To, const FLinearColor& Color)
{
    const FVector Muzzle = Tool->GetComponentTransform().TransformPosition(FVector(30, 0, 0));
    Beam->SetVisibility(true);
    Beam->SetWorldLocationAndRotation(Muzzle, (To - Muzzle).Rotation());
    Beam->SetWorldScale3D(FVector((To - Muzzle).Size(), 1, 1));
    if (BeamMaterial) BeamMaterial->SetVectorParameterValue(TEXT("Color"), Color);
}

bool ACompanion::OnState(const FHttpServerRequest& Request, const FHttpResultCallback& Done)
{
    if (FromWebPage(Request) || !Planet) return false;
    HeardAt = GetWorld()->GetRealTimeSeconds();
    const FVector Here = GetActorLocation();
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    O->SetStringField(TEXT("session"), Session);
    O->SetBoolField(TEXT("alternate_save"), FCString::Stristr(FCommandLine::Get(), TEXT("-SaveFile=")) != nullptr || FCString::Stristr(FCommandLine::Get(), TEXT("-CarlPort=")) != nullptr);
    O->SetNumberField(TEXT("request_id"), LastRequest);
    O->SetArrayField(TEXT("observations"), Observations);
    const auto ListNames = [](const TSet<FString>& Names)
    {
        TArray<TSharedPtr<FJsonValue>> Values;
        for (const FString& Name : Names) Values.Add(MakeShared<FJsonValueString>(Name));
        return Values;
    };
    O->SetArrayField(TEXT("completed"), ListNames(Planet->Progress.Beaten));
    TArray<TSharedPtr<FJsonValue>> Told;
    for (const FString& Line : Planet->Progress.Described) Told.Add(MakeShared<FJsonValueString>(Line));
    O->SetArrayField(TEXT("described"), Told);
    O->SetArrayField(TEXT("open_gates"), ListNames(Planet->Progress.Gates));
    O->SetArrayField(TEXT("practiced"), ListNames(Planet->Progress.Learned));
    O->SetBoolField(TEXT("waiting"), Order == EOrder::Wait);
    O->SetBoolField(TEXT("busy"), Order != EOrder::None);
    O->SetNumberField(TEXT("order"), OrderCount);
    O->SetStringField(TEXT("doing"), Doing);
    O->SetStringField(TEXT("last_result"), LastResult);
    O->SetNumberField(TEXT("north_m"), Metres(Here.X));
    O->SetNumberField(TEXT("east_m"), Metres(Here.Y));
    O->SetObjectField(TEXT("pack"), PackJson(Planet->Progress.Pack));

    // The nearest two full deposits of each kind.
    const TArray<FDeposit>& All = Planet->AllDeposits();
    TMap<int32, TArray<TPair<float, int32>>> Near;
    const ADungeon* Room = ADungeon::At(GetWorld(), Here);
    const bool bIndoors = Room != nullptr;
    if (Room) O->SetObjectField(TEXT("hall"), Room->Describe());
    else if (const AStonehenge* Ring = Cast<AStonehenge>(UGameplayStatics::GetActorOfClass(this, AStonehenge::StaticClass())))
        O->SetObjectField(TEXT("stonehenge"), Ring->Describe());
    O->SetBoolField(TEXT("can_pour"), Planet->CanPour());
    O->SetBoolField(TEXT("can_set"), Planet->CanSet());
    O->SetBoolField(TEXT("can_lift"), Planet->CanLift());
    O->SetStringField(TEXT("music"), AMusic::Levels()[FMath::Clamp(Planet->Progress.Music, 0, 3)]);
    O->SetStringField(TEXT("voice"), AMusic::Levels()[FMath::Clamp(Planet->Progress.Voice, 0, 3)]);
    O->SetNumberField(TEXT("blocks_standing"), Planet->GetBlocks() ? Planet->GetBlocks()->Num() : 0);
    // Basins are listed apart, so a nearer pool never hides one.
    for (int32 I = 0; I < All.Num(); ++I)
        if ((All[I].Left > 0 || All[I].bBasin) && (!All[I].bLocked || (All[I].bBasin && Room && !Room->WaitToPour().IsEmpty())) && InReach(I)) Near.FindOrAdd(All[I].bBasin ? INDEX_NONE : All[I].Kind).Emplace(FVector::Dist2D(Here, All[I].Place.GetLocation()), I);
    TArray<TSharedPtr<FJsonValue>> Deposits;
    for (TPair<int32, TArray<TPair<float, int32>>>& Kind : Near)
    {
        Kind.Value.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
        for (int32 N = 0; N < FMath::Min(bIndoors || Kind.Key == INDEX_NONE ? 16 : 2, Kind.Value.Num()); ++N)
        {
            const FDeposit& D = All[Kind.Value[N].Value];
            const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
            E->SetNumberField(TEXT("id"), Kind.Value[N].Value);
            E->SetStringField(TEXT("name"), Planet->NameOf(D));
            E->SetStringField(TEXT("state"), D.bLeaks ? FString(TEXT("BROKEN basin: it leaks and can never fill until a solid block is set on the glowing square beside it")) : D.bLocked ? Room->WaitToPour() : D.bHigh && D.Left < D.Full ? FString(TEXT("basin high on a pillar: it can only be filled from above, so your friend needs steps to climb, and then pours")) : D.bBasin ? FString::Printf(TEXT("basin to pour %s into, %d%% full"), D.Wants.IsEmpty() ? TEXT("any liquid") : *D.Wants, FMath::RoundToInt(100 * D.Left / D.Full)) : Planet->Kind(D.Kind).State);
            E->SetNumberField(TEXT("metres"), FMath::RoundToInt(Kind.Value[N].Key / 100));
            E->SetStringField(TEXT("direction"), Direction(D.Place.GetLocation() - Here));
            E->SetNumberField(TEXT("amount"), FMath::RoundToInt(D.Left));
            Deposits.Add(MakeShared<FJsonValueObject>(E));
        }
    }
    O->SetArrayField(TEXT("deposits"), Deposits);

    const TSharedRef<FJsonObject> Land = MakeShared<FJsonObject>();
    for (int32 I = 0; I < 8; ++I)
    {
        const FVector Q = Here + Bearing(I) * 6000;
        const float Z = Planet->HeightAt(Q.X, Q.Y), Rise = Z - Here.Z;
        Land->SetStringField(Compass[I], Z < Planet->WaterHeight() ? TEXT("lake") : Rise > 1500 ? TEXT("high ground") : Rise < -1500 ? TEXT("valley") : TEXT("open"));
    }
    if (!bIndoors) O->SetObjectField(TEXT("land_60m_away"), Land);
    if (const APawn* Friend = UGameplayStatics::GetPlayerPawn(this, 0))
    {
        const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
        F->SetNumberField(TEXT("metres"), FMath::RoundToInt(FVector::Dist2D(Here, Friend->GetActorLocation()) / 100));
        F->SetStringField(TEXT("direction"), Direction(Friend->GetActorLocation() - Here));
        if (const AWanderer* Walker = Cast<AWanderer>(Friend))
        {
            if (All.IsValidIndex(Walker->Target.Deposit))
            {
                const TSharedRef<FJsonObject> L = MakeShared<FJsonObject>();
                L->SetNumberField(TEXT("id"), Walker->Target.Deposit);
                L->SetStringField(TEXT("name"), Planet->NameOf(All[Walker->Target.Deposit]));
                F->SetObjectField(TEXT("pointing_at"), L);
            }
        }
        O->SetObjectField(TEXT("friend"), F);
    }
    TArray<TSharedPtr<FJsonValue>> Lines;
    for (const FChatLine& Line : Chat)
    {
        if (Line.Who == FChatLine::Notice) continue;
        const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
        E->SetNumberField(TEXT("id"), Line.Id);
        E->SetStringField(TEXT("from"), Line.Who == FChatLine::Carl ? TEXT("Carl") : TEXT("Friend"));
        E->SetStringField(TEXT("text"), Line.Text);
        Lines.Add(MakeShared<FJsonValueObject>(E));
    }
    O->SetArrayField(TEXT("chat"), Lines);
    Reply(Done, O);
    return true;
}

bool ACompanion::OnChat(const FHttpServerRequest& Request, const FHttpResultCallback& Done)
{
    if (FromWebPage(Request)) return false;
    const TSharedPtr<FJsonObject> In = Parse(Request);
    FString Text;
    if (In) In->TryGetStringField(TEXT("text"), Text);
    Tell(Text);
    const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
    Out->SetBoolField(TEXT("ok"), !Text.IsEmpty());
    Reply(Done, Out);
    return true;
}

bool ACompanion::OnAct(const FHttpServerRequest& Request, const FHttpResultCallback& Done)
{
    if (FromWebPage(Request) || !Planet) return false;
    HeardAt = GetWorld()->GetRealTimeSeconds();
    const TSharedPtr<FJsonObject> In = Parse(Request);
    const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
    const auto Refuse = [&](const TCHAR* Why) { Out->SetStringField(TEXT("error"), Why); Reply(Done, Out); return true; };
    if (!In) return Refuse(TEXT("not JSON"));

    double RequestId;
    FString RequestSession;
    if ((In->TryGetNumberField(TEXT("request_id"), RequestId) && RequestId != LastRequest) ||
        (In->TryGetStringField(TEXT("session"), RequestSession) && RequestSession != Session))
        return Refuse(TEXT("interrupted by new words"));
    FString Action, Say, Toward;
    In->TryGetStringField(TEXT("action"), Action);
    In->TryGetStringField(TEXT("say"), Say);
    if (Action == TEXT("reply") || Action == TEXT("music") || Action == TEXT("voice"))
    {
        if (FString Level; Action != TEXT("reply"))
        {
            In->TryGetStringField(TEXT("level"), Level);
            const int32 Index = AMusic::Levels().IndexOfByKey(Level);
            if (Index == INDEX_NONE) return Refuse(TEXT("the level is off, quiet, normal or loud"));
            (Action == TEXT("music") ? Planet->Progress.Music : Planet->Progress.Voice) = Index;
        }
        // Talking leaves the current order running.
        AddLine(FChatLine::Carl, Say);
        Out->SetBoolField(TEXT("ok"), true);
        Reply(Done, Out);
        return true;
    }
    double Id = -1, Far = 0;
    const FVector Here = GetActorLocation();
    const ADungeon* Room = ADungeon::At(GetWorld(), Here);
    StopWithin = 200;
    if (Action == TEXT("mine") || Action == TEXT("go"))
    {
        const bool bMine = Action == TEXT("mine");
        const TArray<FDeposit>& All = Planet->AllDeposits();
        if (!In->TryGetNumberField(TEXT("id"), Id) || !All.IsValidIndex(int32(Id)) || !InReach(int32(Id))) return Refuse(TEXT("no deposit has that id"));
        if (bMine && All[int32(Id)].bBasin) return Refuse(TEXT("that is a basin: pour into it instead"));
        if (bMine && All[int32(Id)].bLocked) return Refuse(TEXT("the Warden is sealed: its armour opens only while all three pools are dry, and its heart only after all the armour is gone"));
        if (bMine && All[int32(Id)].Left <= 0) return Refuse(TEXT("that deposit is empty"));
        Order = bMine ? EOrder::Mine : EOrder::Walk; StopWithin = bMine ? 200 : 500; Deposit = int32(Id); Goal = All[Deposit].Place.GetLocation();
        Doing = (bMine ? TEXT("mining ") : TEXT("going to the ")) + Planet->NameOf(All[Deposit]);
    }
    else if (Action == TEXT("pour"))
    {
        const TArray<FDeposit>& All = Planet->AllDeposits();
        if (!Planet->CanPour()) return Refuse(TEXT("you can not pour yet: the Warden holds that ability"));
        if (!In->TryGetNumberField(TEXT("id"), Id) || !All.IsValidIndex(int32(Id)) || !InReach(int32(Id)) || !All[int32(Id)].bBasin) return Refuse(TEXT("no basin has that id"));
        const FDeposit& Basin = All[int32(Id)];
        if (Basin.bLocked && !(Room && !Room->WaitToPour().IsEmpty())) return Refuse(Room ? TEXT("it is shut: the Husk's heart opens only while all four roots are pinned") : TEXT("it is shut"));
        if (Basin.bHigh && Here.Z < Basin.Place.GetLocation().Z) return Refuse(TEXT("it is too high for you to pour into. Use set with shape steps, so your friend can climb and pour"));
        if (Basin.bLeaks) return Refuse(TEXT("it leaks onto the glowing square beside it, so nothing stays in. First use set with shape block, which plugs the leak. Then pour"));
        if (!Room && Planet->LiquidFor(Planet->Progress.Pack, Basin) == INDEX_NONE) return Refuse(Basin.Wants.IsEmpty() ? TEXT("you have no liquid to pour: mine some first") : TEXT("you have none of the liquid it wants: mine some first"));
        Order = EOrder::Pour; Deposit = int32(Id); bRefilling = false; Goal = All[Deposit].Place.GetLocation();
        Doing = TEXT("pouring into the ") + Planet->NameOf(All[Deposit]);
    }
    else if (Action == TEXT("set"))
    {
        FString Shape = TEXT("block");
        In->TryGetStringField(TEXT("shape"), Shape);
        if (Shape != TEXT("block") && Shape != TEXT("steps") && Shape != TEXT("bridge") && Shape != TEXT("wall"))
            return Refuse(TEXT("choose a block, steps, a bridge or a wall. Use restore at Stonehenge"));
        const ACharacter* Friend = UGameplayStatics::GetPlayerCharacter(this, 0);
        if (!Planet->CanSet()) return Refuse(TEXT("you can not set blocks yet: the Husk holds that ability"));
        if (!Friend) return Refuse(TEXT("your friend is not here"));
        // Built where the friend is pointing, facing the way they face.
        const FVector Eye = Friend->GetActorLocation() + FVector(0, 0, 72), Aim = Friend->GetControlRotation().Vector();
        ToSet = Planet->GetBlocks()->Plan(Shape, Friend->GetActorLocation() - FVector(0, 0, 90), Planet->GetBlocks()->Pointed(Eye, Aim, 1500), Aim.Rotation().Yaw);
        // Beside a leaking gate, one block means the one that stops the leak.
        if (Shape == TEXT("block") && !Room)
            for (TActorIterator<ADungeon> It(GetWorld()); It; ++It)
                if (FIntVector Plug; It->LeakPlug(Plug) && FVector::Dist2D(ABlocks::Middle(Plug), Friend->GetActorLocation()) < 1600) ToSet = {Plug};
        if (ToSet.IsEmpty()) return Refuse(Room ? TEXT("no blocks hold in here, or every hole is plugged already") : TEXT("there is no room for it there"));
        Order = EOrder::Build; WasSet = 0; UntilSet = WaitedFor = 0; Goal = ABlocks::Middle(ToSet[0]);
        Doing = Shape == TEXT("steps") ? TEXT("building steps") : TEXT("building a ") + Shape;
    }
    else if (Action == TEXT("draw"))
    {
        if (!Room || !(Room->WantsDecoy() || !Room->WaitToPour().IsEmpty())) return Refuse(TEXT("there is nothing here to draw away"));
        if (!Room->WantsDecoy()) return Refuse(TEXT("the Drift is not awake yet. Wait until your friend steps past the wall, then draw"));
        Order = EOrder::Draw; Goal = Room->DecoySpot(); Doing = TEXT("drawing the wind");
    }
    else if (Action == TEXT("stand"))
    {
        const AWardenHall* Warden = Cast<AWardenHall>(Room);
        In->TryGetStringField(TEXT("direction"), Toward);
        if (!Warden || !Warden->IsApproach() || (Toward != TEXT("north") && Toward != TEXT("south")))
            return Refuse(TEXT("choose north or south in Two Stones"));
        Goal = Warden->ApproachStone(Toward == TEXT("north"));
        Order = EOrder::Stand;
        Doing = TEXT("walking to the ") + Toward + TEXT(" stone");
    }
    else if (Action == TEXT("ride"))
    {
        const ABellYard* Yard = Cast<ABellYard>(Room);
        if (!Yard || !Yard->BoardCarl()) return Refuse(TEXT("cannot board the Bell Yard block now"));
        Order = EOrder::Wait;
        Doing = TEXT("waiting on the block");
    }
    else if (Action == TEXT("restore") || Action == TEXT("replay"))
    {
        AStonehenge* Ring = Cast<AStonehenge>(UGameplayStatics::GetActorOfClass(this, AStonehenge::StaticClass()));
        if (Room || !Ring) return Refuse(TEXT("return outside to Stonehenge first"));
        if (Action == TEXT("replay"))
        {
            if (!Ring->Replay()) return Refuse(TEXT("the circle is not complete"));
            Finish(TEXT("Replayed the restoration."));
        }
        else
        {
            FString Step = Ring->Next();
            In->TryGetStringField(TEXT("shape"), Step);
            if (Step != Ring->Next() || (Step != TEXT("lift") && Step != TEXT("set")))
                return Refuse(TEXT("check the next arch step. Use pour for the channel"));
            if (Step == TEXT("lift") ? !Planet->CanLift() : !Planet->CanSet()) return Refuse(TEXT("skill not yet learned"));
            RestoreStep = Step; Order = EOrder::Restore; Lifting = 0; Goal = Ring->Target();
            Doing = TEXT("restoring the arch: ") + Step;
        }
    }
    else if (Action == TEXT("lift"))
    {
        const AWanderer* Friend = Cast<AWanderer>(UGameplayStatics::GetPlayerCharacter(this, 0));
        if (!Planet->CanLift()) return Refuse(TEXT("you can not lift yet: the Drift holds that ability"));
        int32 Block = !Friend ? INDEX_NONE : Planet->GetBlocks()->Under(Friend) != INDEX_NONE ? Planet->GetBlocks()->Under(Friend) : Friend->Target.Block;
        if (const ABellYard* Yard = Cast<ABellYard>(Room); Yard && Block == INDEX_NONE) Block = Yard->LessonBlock();
        if (Block == INDEX_NONE) return Refuse(TEXT("your friend has to stand on a block or point at one"));
        Order = EOrder::Lift; Lifting = 0; ToLift = Planet->GetBlocks()->CellAt(Block); Goal = ABlocks::Middle(ToLift); Doing = TEXT("lifting a block");
    }
    else if (Action == TEXT("walk"))
    {
        In->TryGetStringField(TEXT("direction"), Toward); In->TryGetNumberField(TEXT("metres"), Far);
        int32 Way = INDEX_NONE;
        for (int32 I = 0; I < 8; ++I) if (Toward.Equals(Compass[I], ESearchCase::IgnoreCase)) Way = I;
        if (Way == INDEX_NONE) return Refuse(TEXT("direction must be a compass direction such as northeast"));
        Order = EOrder::Walk; Goal = Here + Bearing(Way) * FMath::Clamp(Far, 5., 300.) * 100;
        if (Room) Goal = Room->Clamp(Goal);
        else if (Planet->HeightAt(Goal.X, Goal.Y) < Planet->WaterHeight() + 20) { Order = EOrder::None; return Refuse(TEXT("that spot is under a lake")); }
        Doing = FString::Printf(TEXT("walking %s"), Compass[Way]);
    }
    else if (Action == TEXT("friend"))
    {
        const APawn* Friend = UGameplayStatics::GetPlayerPawn(this, 0);
        if (!Friend) return Refuse(TEXT("your friend is not here"));
        Order = EOrder::Come; Goal = Friend->GetActorLocation(); Doing = TEXT("walking to you");
    }
    else if (Action == TEXT("follow")) { Order = EOrder::Follow; Doing = TEXT("following you"); }
    else if (Action == TEXT("wait")) { Order = EOrder::Wait; Doing = TEXT("waiting for you"); }
    else if (Action == TEXT("jump")) { Jump(); Finish(TEXT("Jumped.")); }
    else if (Action == TEXT("stop")) Finish(TEXT("Stopped."));
    else return Refuse(TEXT("unknown action"));

    ++OrderCount; Gathered = 0; Stuck = 0; Dodge = 0; Checkpoint = FVector(1e9f); UntilCheck = 1;
    TimeLeft = 25 + FVector::Dist2D(Here, Goal) / 480 * 3;
    AddLine(FChatLine::Carl, Say);
    Out->SetBoolField(TEXT("ok"), true);
    Out->SetNumberField(TEXT("order"), OrderCount);
    Reply(Done, Out);
    return true;
}

bool ACompanion::OnPhoto(const FHttpServerRequest& Request, const FHttpResultCallback& Done)
{
    if (FromWebPage(Request)) return false;
    const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("photo.png"));
    FScreenshotRequest::RequestScreenshot(Path, true, false);
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    O->SetStringField(TEXT("path"), Path);
    Reply(Done, O);
    return true;
}
