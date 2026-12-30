#include "VerdantHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SWindow.h"
#include "GenericPlatform/GenericWindow.h"
#include "Companion.h"
#include "Stonehenge.h"
#include "Kismet/GameplayStatics.h"
#include "Wanderer.h"
#include "WardenHall.h"

#if PLATFORM_LINUX
// Unreal sets this only when it creates a window, so ask its own copy of SDL directly.
extern "C" bool SDL_SetWindowMinimumSize(struct SDL_Window* Window, int Width, int Height);
#endif

namespace
{
    /** Two cells side by side of the owner's desktop grid. The game opens at this size and never gets smaller. */
    constexpr int32 LeastWidth = 1718, LeastHeight = 696;
}

bool AVerdantHUD::KeepWide()
{
#if PLATFORM_LINUX
    const TSharedPtr<SWindow> Window = GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
    if (!Window || !Window->GetNativeWindow()) return false;
    SDL_SetWindowMinimumSize(static_cast<struct SDL_Window*>(Window->GetNativeWindow()->GetOSWindowHandle()), LeastWidth, LeastHeight);
#endif
    return true;
}

/** An invisible sheet over the game. A click or Escape asks for the mouse back. */
class SMouseVeil : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SMouseVeil) {}
        SLATE_EVENT(FSimpleDelegate, OnGrab)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args) { OnGrab = Args._OnGrab; SetCursor(EMouseCursor::Default); }
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
    // On release, so the button isn't still held when play resumes.
    virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { OnGrab.ExecuteIfBound(); return FReply::Handled(); }
    virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
    {
        if (E.GetKey() != EKeys::Escape || E.IsRepeat()) return FReply::Unhandled();
        OnGrab.ExecuteIfBound();
        return FReply::Handled();
    }
private:
    FSimpleDelegate OnGrab;
};

AVerdantHUD::AVerdantHUD() { PrimaryActorTick.bCanEverTick = PrimaryActorTick.bTickEvenWhenPaused = true; }

ACompanion* AVerdantHUD::GetCarl() const { return Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass())); }

void AVerdantHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseChat();
    GrabMouse();
    Super::EndPlay(Reason);
}

void AVerdantHUD::OpenChat(bool bVoice)
{
    if (Panel || !GEngine->GameViewport) return;
    bByVoice = bVoice; bSend = bCancel = false; OpenedAt = ChangedAt = GetWorld()->GetRealTimeSeconds();
    // A click anywhere sends and a right click cancels, so chat works without a keyboard.
    SAssignNew(Panel, SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).HAlign(HAlign_Fill).VAlign(VAlign_Bottom).Padding(FMargin(24, 0, 24, 20))
        .OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E) { (E.GetEffectingButton() == EKeys::RightMouseButton ? bCancel : bSend) = true; return FReply::Handled(); })
        [
            SAssignNew(Box, SEditableTextBox)
            .HintText(NSLOCTEXT("Verdant", "Chat", "Say something to Carl. Enter or click sends, right click cancels."))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
            .ClearKeyboardFocusOnCommit(false)
            .MaximumLength(400)
            .OnTextChanged_Lambda([this](const FText&) { ChangedAt = GetWorld()->GetRealTimeSeconds(); })
            .OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) bSend = true; })
            .OnKeyDownHandler_Lambda([this](const FGeometry&, const FKeyEvent& E) { if (E.GetKey() != EKeys::Escape) return FReply::Unhandled(); bCancel = true; return FReply::Handled(); })
        ];
    GEngine->GameViewport->AddViewportWidgetContent(Panel.ToSharedRef(), 10);
    PlayerOwner->FlushPressedKeys();
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(Box);
    // The click that sends must not land on another window.
    Mode.SetLockMouseToViewportBehavior(Veil ? EMouseLockMode::DoNotLock : EMouseLockMode::LockAlways);
    PlayerOwner->SetInputMode(Mode);
}

void AVerdantHUD::CloseChat()
{
    if (!Panel) return;
    if (GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
    Panel.Reset(); Box.Reset();
    if (!PlayerOwner) return;
    if (Veil) PlayerOwner->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Veil).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    else PlayerOwner->SetInputMode(FInputModeGameOnly());
}

void AVerdantHUD::FreeMouse()
{
    if (Veil || !GEngine->GameViewport) return;
    bGrab = false;
    SAssignNew(Veil, SMouseVeil).OnGrab_Lambda([this] { bGrab = true; });
    GEngine->GameViewport->AddViewportWidgetContent(Veil.ToSharedRef(), 5);
    PlayerOwner->FlushPressedKeys();
    PlayerOwner->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Veil).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void AVerdantHUD::GrabMouse()
{
    if (!Veil) return;
    if (GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Veil.ToSharedRef());
    Veil.Reset(); bGrab = false;
    if (PlayerOwner) PlayerOwner->SetInputMode(FInputModeGameOnly());
}

FString AVerdantHUD::WordsPath() const { return FPlatformMisc::GetEnvironmentVariable(TEXT("XDG_RUNTIME_DIR")) / TEXT("verdant-words.txt"); }

void AVerdantHUD::Voice(const TCHAR* Command)
{
    const bool bStart = FCString::Strcmp(Command, TEXT("start")) == 0, bCancelled = FCString::Strcmp(Command, TEXT("cancel")) == 0;
    if (bStart || bCancelled) IFileManager::Get().Delete(*WordsPath(), false, false, true);
    const FString Line = FString::Printf(TEXT("voxtype record %s"), Command) + (bStart ? FString::Printf(TEXT(" \"--file=%s\""), *WordsPath()) : FString());
    FProcHandle Process = FPlatformProcess::CreateProc(TEXT("/usr/bin/env"), *Line, true, true, true, nullptr, 0, nullptr, nullptr);
    FPlatformProcess::CloseProc(Process);
    bTalking = bStart;
    bHandsFree = false;
    if (bStart) { bAwaitingWords = true; BusyAt = GetWorld()->GetRealTimeSeconds(); }
    if (bCancelled) { bAwaitingWords = false; CancelledAt = GetWorld()->GetRealTimeSeconds(); }
    UE_LOG(LogTemp, Display, TEXT("Voice %s"), Command);
}

void AVerdantHUD::TickWords(double Now)
{
    if (!bAwaitingWords) return;
    if (bVoiceBusy || bTalking) { BusyAt = Now; return; }
    FString Words;
    FFileHelper::LoadFileToString(Words, *WordsPath(), FFileHelper::EHashOptions::None, FILEREAD_Silent);
    Words = Words.Replace(TEXT("\n"), TEXT(" ")).TrimStartAndEnd().Left(400);
    // Silence leaves no words, so stop waiting soon after Voxtype is done.
    if (Words.IsEmpty() && Now - BusyAt < 2) return;
    bAwaitingWords = false;
    IFileManager::Get().Delete(*WordsPath(), false, false, true);
    UE_LOG(LogTemp, Display, TEXT("Voice gave %d letters"), Words.Len());
    if (ACompanion* Carl = GetCarl(); Carl && !Words.IsEmpty()) Carl->Tell(Words);
}

void AVerdantHUD::TickTalkKey(double Now)
{
    if (bTalking && !FSlateApplication::Get().IsActive())
    {
        // Whoever turns to another program is no longer talking to Carl.
        Voice(TEXT("cancel"));
        return;
    }
    const bool bPressed = PlayerOwner->WasInputKeyJustPressed(EKeys::T);
    if (!bTalking)
    {
        if (!bPressed) return;
        if (!bVoiceReady) OpenChat(false);
        else if (!bVoiceBusy) { Voice(TEXT("start")); TalkAt = Now; }
    }
    else if (bHandsFree ? bPressed : !PlayerOwner->IsInputKeyDown(EKeys::T))
    {
        // Letting go sends. A quick tap keeps listening until the next one.
        if (bHandsFree || Now - TalkAt > 0.35) Voice(TEXT("stop"));
        else bHandsFree = true;
    }
}

void AVerdantHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!PlayerOwner) return;
    const double Now = GetWorld()->GetRealTimeSeconds();
    if (!bSized) bSized = KeepWide();
    // A mind that got lost in thought must not hold the game.
    if (ACompanion* Carl = GetCarl(); Carl && Carl->ThinkingFor() > 5) Carl->SetThinking(false);
    // Voxtype, the desktop's dictation, publishes its state and then types what it heard into the focused window.
    if ((UntilVoice -= DeltaSeconds) <= 0)
    {
        UntilVoice = 0.04f;
        FString State;
        const FString Folder = FPlatformMisc::GetEnvironmentVariable(TEXT("XDG_RUNTIME_DIR"));
        if (Folder.IsEmpty() || !FFileHelper::LoadFileToString(State, *(Folder / TEXT("voxtype/state")), FFileHelper::EHashOptions::None, FILEREAD_Silent)) State.Reset();
        State.TrimStartAndEndInline();
        const bool bHere = FSlateApplication::Get().IsActive();
        const bool bWasListening = bListening, bWasBusy = bVoiceBusy;
        bListening = bHere && State == TEXT("recording");
        bVoiceBusy = !State.IsEmpty() && State != TEXT("idle");
        bVoiceReady = !State.IsEmpty();
        if (State == TEXT("idle") && Now - TalkAt > 1) bTalking = false;
        // Dictation from Voxtype's own key is typed, so it needs a box. Words spoken with T don't.
        if (bWasListening && !bListening && bHere && !bAwaitingWords && Now - CancelledAt > 1) OpenChat(true);
        if (bWasBusy && !bVoiceBusy) ChangedAt = Now;
        TickWords(Now);
    }
    if (!Panel)
    {
        if (bGrab) { GrabMouse(); return; }
        if (PlayerOwner->WasInputKeyJustPressed(EKeys::Escape)) { if (bTalking || bAwaitingWords) Voice(TEXT("cancel")); else FreeMouse(); return; }
        if (!Veil) TickTalkKey(Now);
        if (Panel) return;
        if (PlayerOwner->WasInputKeyJustPressed(EKeys::Enter) || PlayerOwner->WasInputKeyJustPressed(EKeys::MouseScrollUp)) OpenChat(false);
        return;
    }
    const FString Text = Box->GetText().ToString().TrimStartAndEnd();
    // Dictated words send themselves once they stop arriving.
    if (bByVoice && !bVoiceBusy && Now - ChangedAt > (Text.IsEmpty() ? 2.0 : 0.6)) (Text.IsEmpty() ? bCancel : bSend) = true;
    if (bSend && Text.IsEmpty() && Now - OpenedAt < 0.3) bSend = false;
    if (bSend && !Text.IsEmpty()) if (ACompanion* Carl = GetCarl()) Carl->Tell(Text);
    if (bSend || bCancel) CloseChat();
}

void AVerdantHUD::DrawThinking(const ACompanion& Carl, UFont* Font, float Unit)
{
    const float For = Carl.ThinkingFor();
    if (For < 0) return;
    const float Fade = FMath::Min(1.f, For / 0.25f);
    DrawRect(FLinearColor(0.01f, 0.05f, 0.1f, 0.45f * Fade), 0, 0, Canvas->ClipX, Canvas->ClipY);
    // Rings of light turn around his head, or the middle of the screen when he is out of sight.
    FVector At = Project(Carl.GetActorLocation() + FVector(0, 0, 45));
    if (At.Z <= 0 || At.X < 0 || At.X > Canvas->ClipX || At.Y < 0 || At.Y > Canvas->ClipY) At = FVector(Canvas->ClipX / 2, Canvas->ClipY * 0.42f, 1);
    const FLinearColor Glow(0.45f, 0.95f, 1);
    for (int32 Ring = 0; Ring < 3; ++Ring)
    {
        const float R = (46 + Ring * 20 + 4 * FMath::Sin(For * 5 + Ring)) * Unit, Turn = For * (Ring % 2 ? -2.6f : 2.1f) + Ring;
        for (int32 I = 0; I < 36; ++I)
        {
            if (I % 12 >= 8 - Ring) continue;
            const float A = Turn + I * UE_TWO_PI / 36, B = A + UE_TWO_PI / 36;
            FLinearColor C = Glow; C.A = Fade * (1 - Ring * 0.25f);
            DrawLine(At.X + FMath::Cos(A) * R, At.Y + FMath::Sin(A) * R, At.X + FMath::Cos(B) * R, At.Y + FMath::Sin(B) * R, C, 3 * Unit);
        }
    }
    const FString Text = TEXT("Carl is thinking");
    float W, H;
    GetTextSize(Text, W, H, Font, 1.6f * Unit);
    const float Top = FMath::Min(At.Y + 105 * Unit, Canvas->ClipY - 2 * H);
    DrawText(Text, FLinearColor(0, 0, 0, 0.85f), At.X - W / 2 + Unit, Top + Unit, Font, 1.6f * Unit);
    DrawText(Text, Glow, At.X - W / 2, Top, Font, 1.6f * Unit);
}

void AVerdantHUD::DrawChat(const ACompanion& Carl, UFont* Font, float Unit)
{
    Unit *= 1.3f;
    struct FRow { FString Text; FLinearColor Color; };
    TArray<FRow> Rows;
    const double Now = GetWorld()->GetRealTimeSeconds();
    const float Widest = Canvas->ClipX - 48 * Unit;
    // Only someone without a save needs telling.
    const APlanetWorld* World = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    const bool bHints = World && World->Progress.bNew && Now < 45;
    const auto Add = [&](const FString& Text, FLinearColor Color)
    {
        TArray<FString> Words;
        Text.ParseIntoArray(Words, TEXT(" "));
        FString Row;
        for (const FString& Word : Words)
        {
            const FString Longer = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
            float W, H;
            GetTextSize(Longer, W, H, Font, Unit);
            if (W > Widest && !Row.IsEmpty()) { Rows.Add({Row, Color}); Row = TEXT("   ") + Word; }
            else Row = Longer;
        }
        Rows.Add({Row, Color});
    };
    const FLinearColor Voice(0.6f, 0.95f, 1), Hint(1, 0.8f, 0.45f);
    for (int32 I = FMath::Max(0, Carl.Chat.Num() - 6); I < Carl.Chat.Num(); ++I)
    {
        const FChatLine& Line = Carl.Chat[I];
        if (!Panel && !bListening && Now - Line.At > 20) continue;
        if (Line.Who == FChatLine::Notice) Add(Line.Text, Hint);
        else if (Line.Who == FChatLine::Carl) Add(TEXT("Carl: ") + Line.Text, Voice);
        else Add(TEXT("You: ") + Line.Text, FLinearColor::White);
    }
    if (Carl.OwesReply() && Carl.IsAwake()) Add(TEXT("Carl is thinking..."), Voice * 0.8f);
    if (bListening) Add(bHandsFree ? TEXT("Listening... Press T to send, Escape to cancel.") : TEXT("Listening..."), Hint);
    else if (Carl.Chat.IsEmpty() && bHints) Add(TEXT("Talk to Carl: hold T and speak, or scroll up or press Enter to type."), Hint);
    if (Veil && !Panel) Add(TEXT("Mouse free. Click here to play."), Hint);
    else if (bHints) Add(TEXT("Press Escape to free the mouse."), Hint);
    float Y = Canvas->ClipY - 55 * Unit - Rows.Num() * 20 * Unit;
    float Broad = 0;
    for (const FRow& Row : Rows) { float W, H; GetTextSize(Row.Text, W, H, Font, Unit); Broad = FMath::Max(Broad, W); }
    if (Rows.Num()) DrawRect(FLinearColor(0, 0, 0, 0.55f), 14 * Unit, Y - 6 * Unit, Broad + 20 * Unit, Rows.Num() * 20 * Unit + 12 * Unit);
    for (const FRow& Row : Rows)
    {
        DrawText(Row.Text, FLinearColor(0, 0, 0, 0.85f), 25 * Unit, Y + Unit, Font, Unit);
        DrawText(Row.Text, Row.Color, 24 * Unit, Y, Font, Unit);
        Y += 20 * Unit;
    }
}

void AVerdantHUD::DrawHUD()
{
    Super::DrawHUD();
    AWanderer* Walker = Cast<AWanderer>(GetOwningPawn());
    APlanetWorld* Planet = Walker ? Walker->GetPlanet() : nullptr;
    if (!Planet || !Canvas) return;
    UFont* Font = GEngine->GetMediumFont();
    const float CX = Canvas->ClipX / 2, CY = Canvas->ClipY / 2, Unit = FMath::Max(1.f, Canvas->ClipY / 720);

    const ACompanion* Carl = GetCarl();
    const bool bWatching = Carl && PlayerOwner->GetViewTarget() == Carl;
    FLinearColor Mark(1, 1, 1, 0.6f);
    if (Walker->Target.IsValid())
    {
        const FResourceKind& K = Planet->Kind(Walker->Target.Kind);
        Mark = K.Color;
        const bool bBasin = Walker->Target.Deposit != INDEX_NONE && Planet->AllDeposits()[Walker->Target.Deposit].bBasin;
        const FString Label = bBasin ? Planet->NameOf(Planet->AllDeposits()[Walker->Target.Deposit]) + (Planet->Remaining(Walker->Target) >= 1 ? TEXT(": full") : Planet->LiquidFor(Planet->Progress.Pack, Planet->AllDeposits()[Walker->Target.Deposit]) == INDEX_NONE ? *(TEXT(": you have no ") + (Planet->AllDeposits()[Walker->Target.Deposit].Wants.IsEmpty() ? FString(TEXT("liquid to pour")) : Planet->AllDeposits()[Walker->Target.Deposit].Wants)) : TEXT(": hold to pour"))
            : FString::Printf(TEXT("%s"), Walker->Target.Deposit == INDEX_NONE ? *K.Name : *Planet->NameOf(Planet->AllDeposits()[Walker->Target.Deposit]));
        float W, H;
        GetTextSize(Label, W, H, Font, Unit);
        DrawText(Label, FLinearColor(0, 0, 0, 0.8f), CX - W / 2 + Unit, CY + 27 * Unit, Font, Unit);
        DrawText(Label, FLinearColor::White, CX - W / 2, CY + 26 * Unit, Font, Unit);
        DrawRect(FLinearColor(0, 0, 0, 0.45f), CX - 60 * Unit, CY + 30 * Unit + H, 120 * Unit, 5 * Unit);
        DrawRect(K.Color, CX - 60 * Unit, CY + 30 * Unit + H, 120 * Unit * Planet->Remaining(Walker->Target), 5 * Unit);
    }
    if (!bWatching) DrawRect(Mark, CX - 2 * Unit, CY - 2 * Unit, 4 * Unit, 4 * Unit);

    if (Carl)
    {
        const auto Shadowed = [&](const FString& Text, float X, float Top, float Size, FLinearColor Color)
        {
            DrawText(Text, FLinearColor(0, 0, 0, 0.85f), X + Unit, Top + Unit, Font, Size);
            DrawText(Text, Color, X, Top, Font, Size);
        };
        float W, H;
        const FString Name = Carl->IsAwake() ? TEXT("Carl") : TEXT("Carl, asleep");
        const bool bTag = !Carl->IsAwake() || FVector::Dist(Carl->GetActorLocation(), Walker->GetActorLocation()) > 1500;
        const FVector Above = Project(Carl->GetActorLocation() + FVector(0, 0, 125));
        if (Above.Z > 0 && bTag && !bWatching)
        {
            GetTextSize(Name, W, H, Font, Unit);
            Shadowed(Name, Above.X - W / 2, Above.Y - H, Unit, FLinearColor(0.6f, 0.95f, 1));
        }
        DrawThinking(*Carl, Font, Unit);
        DrawChat(*Carl, Font, Unit);
    }

    const auto Middle = [&](const FString& Text, float Top, float Size, FLinearColor Color)
    {
        float W, H;
        GetTextSize(Text, W, H, Font, Size);
        // Narrow windows shrink the line instead of cutting it off.
        if (const float Room = Canvas->ClipX - 20 * Unit; W > Room) { Size *= Room / W; W = Room; }
        DrawText(Text, FLinearColor(0, 0, 0, 0.85f), CX - W / 2 + Unit, Top + Unit, Font, Size);
        DrawText(Text, Color, CX - W / 2, Top, Font, Size);
    };
    const ADungeon* Newest = nullptr;
    for (TActorIterator<AStonehenge> It(GetWorld()); It; ++It)
        if (GetWorld()->GetTimeSeconds() - It->NoticeAt < 6 && !ADungeon::At(GetWorld(), Walker->GetActorLocation()))
            Middle(It->Notice, 128 * Unit, 1.15f * Unit, FLinearColor(1, 0.86f, 0.56f));
    for (TActorIterator<ADungeon> It(GetWorld()); It; ++It) if (!Newest || It->EventAt > Newest->EventAt) Newest = *It;
    if (Newest && GetWorld()->GetTimeSeconds() - Newest->EventAt < 6) Middle(Newest->Event.Replace(TEXT("Your friend"), TEXT("You"), ESearchCase::CaseSensitive).Replace(TEXT("your friend"), TEXT("you"), ESearchCase::CaseSensitive), 92 * Unit, 1.3f * Unit, FLinearColor::White);

    if (GetWorld()->GetTimeSeconds() - Walker->HintAt < 2) Middle(Walker->Hint, CY + 70 * Unit, Unit, FLinearColor(1, 0.85f, 0.6f));
    // Until the first block, the way to set one is shown while there is something to set and somewhere to set it.
    else if (Planet->CanSet() && !Planet->Progress.Learned.Contains(TEXT("set")) && !ADungeon::At(GetWorld(), Walker->GetActorLocation()))
        Middle(TEXT("Scroll down, or press Q, to set a solid as a block."), Canvas->ClipY - 40 * Unit, Unit, FLinearColor(1, 0.85f, 0.6f));

    else if (Planet->CanLift() && !Planet->Progress.Learned.Contains(TEXT("lift")))
        Middle(TEXT("Hold R to lift the block you aim at or stand on, or else yourself."), Canvas->ClipY - 40 * Unit, Unit, FLinearColor(1, 0.85f, 0.6f));

    if (const AWardenHall* Hall = Cast<AWardenHall>(UGameplayStatics::GetActorOfClass(this, AWardenHall::StaticClass())); Hall && Hall->bInside)
    {
        const TArray<FDeposit>& All = Planet->AllDeposits();
        const auto Bar = [&](float X, float Top, float W, const FDeposit& D, FLinearColor Color)
        {
            DrawRect(FLinearColor(0, 0, 0, 0.55f), X, Top, W, 7 * Unit);
            DrawRect(Color, X, Top, W * D.Left / D.Full, 7 * Unit);
        };
        Middle(Hall->IsBeaten() ? FString(TEXT("The Warden has fallen. Leave by the green door below the ledge.")) : TEXT("The Warden, ") + Hall->Mood(), 20 * Unit, 1.2f * Unit, FLinearColor(1, 0.8f, 0.55f));
        // Four pieces of armour, then the heart under them.
        for (int32 I = 0; I < 4; ++I) Bar(CX + (I * 52 - 103) * Unit, 46 * Unit, 48 * Unit, All[3 + I], FLinearColor(1, 0.4f, 0.1f));
        Bar(CX - 103 * Unit, 57 * Unit, 204 * Unit, All[7], FLinearColor(1, 0.65f, 0.2f));
        const FLinearColor Colors[] = {FLinearColor(1, 0.2f, 0.15f), FLinearColor(0.2f, 0.5f, 1), FLinearColor(1, 0.75f, 0.15f)};
        for (int32 I = 0; I < 3; ++I) Bar(CX + (I * 70 - 103) * Unit, 72 * Unit, 64 * Unit, All[I], Colors[I]);
    }

    DrawPack(*Walker, bWatching, Font, Unit);
}

void AVerdantHUD::DrawPack(const AWanderer& Walker, bool bWatching, UFont* Font, float Unit)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const APlanetWorld* Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    if (!Planet) return;
    float Y = 24 * Unit;
    for (const TPair<FString, float>& Item : Planet->Progress.Pack)
    {
        FSeen& Was = Seen.FindOrAdd(Item.Key);
        if (Was.Amount != Item.Value) { Was.Amount = Item.Value; if (Now > 3 && (bWatching || Now - Walker.UsedAt.FindRef(Item.Key, -100) < 0.3)) Was.At = Now; }
        const float Shown = FMath::Clamp(3 - float(Now - Was.At), 0.f, 1.f);
        if (Shown <= 0) continue;
        const FString Line = FString::Printf(TEXT("%s  %d"), *Item.Key, FMath::FloorToInt(Item.Value));
        DrawText(Line, FLinearColor(0, 0, 0, 0.85f * Shown), 25 * Unit, Y + Unit, Font, Unit);
        DrawText(Line, FLinearColor(1, 1, 1, 0.9f * Shown), 24 * Unit, Y, Font, Unit);
        Y += 22 * Unit;
    }
}
