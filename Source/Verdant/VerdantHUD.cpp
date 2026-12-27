#include "VerdantHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Companion.h"
#include "Kismet/GameplayStatics.h"
#include "Wanderer.h"

void AVerdantHUD::DrawHUD()
{
    Super::DrawHUD();
    AWanderer* Walker = Cast<AWanderer>(GetOwningPawn());
    APlanetWorld* Planet = Walker ? Walker->GetPlanet() : nullptr;
    if (!Planet || !Canvas) return;
    UFont* Font = GEngine->GetMediumFont();
    const float CX = Canvas->ClipX / 2, CY = Canvas->ClipY / 2, Unit = FMath::Max(1.f, Canvas->ClipY / 720);

    const ACompanion* Carl = Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass()));
    const bool bWatching = Carl && PlayerOwner->GetViewTarget() == Carl;
    FLinearColor Mark(1, 1, 1, 0.6f);
    if (Walker->Target.IsValid())
    {
        const FResourceKind& K = Planet->Kind(Walker->Target.Kind);
        Mark = K.Color;
        const FString Label = FString::Printf(TEXT("%s (%s)"), *K.Name, *K.State);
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
        const FString Name = Carl->IsAwake() ? FString::Printf(TEXT("Carl, %s"), *Carl->Doing) : FString(TEXT("Carl, asleep"));
        const FVector Above = Project(Carl->GetActorLocation() + FVector(0, 0, 125));
        if (Above.Z > 0)
        {
            GetTextSize(Name, W, H, Font, Unit);
            Shadowed(Name, Above.X - W / 2, Above.Y - H, Unit, FLinearColor(0.6f, 0.95f, 1));
        }
        if (GetWorld()->GetTimeSeconds() - Carl->SpokeAt < 9)
        {
            const FString Line = FString::Printf(TEXT("Carl: %s"), *Carl->Speech);
            GetTextSize(Line, W, H, Font, Unit);
            const float Fit = FMath::Min(1.f, Canvas->ClipX * 0.94f / FMath::Max(W, 1.f));
            Shadowed(Line, CX - W * Fit / 2, Canvas->ClipY - 60 * Unit, Unit * Fit, FLinearColor::White);
        }
        float Top = 24 * Unit;
        for (const TPair<FString, float>& Item : Carl->Pack)
        {
            const FString Line = FString::Printf(TEXT("%s  %d"), *Item.Key, FMath::FloorToInt(Item.Value));
            GetTextSize(Line, W, H, Font, Unit);
            Shadowed(Line, Canvas->ClipX - W - 24 * Unit, Top, Unit, FLinearColor(0.6f, 0.95f, 1));
            Top += 22 * Unit;
        }
    }

    float Y = 24 * Unit;
    for (const TPair<FString, float>& Item : Walker->Pack)
    {
        DrawText(FString::Printf(TEXT("%s  %d"), *Item.Key, FMath::FloorToInt(Item.Value)), FLinearColor(1, 1, 1, 0.9f), 24 * Unit, Y, Font, Unit);
        Y += 22 * Unit;
    }
}
