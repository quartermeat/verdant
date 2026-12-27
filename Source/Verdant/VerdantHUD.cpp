#include "VerdantHUD.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Wanderer.h"

void AVerdantHUD::DrawHUD()
{
    Super::DrawHUD();
    AWanderer* Walker = Cast<AWanderer>(GetOwningPawn());
    APlanetWorld* Planet = Walker ? Walker->GetPlanet() : nullptr;
    if (!Planet || !Canvas) return;
    UFont* Font = GEngine->GetMediumFont();
    const float CX = Canvas->ClipX / 2, CY = Canvas->ClipY / 2, Unit = FMath::Max(1.f, Canvas->ClipY / 720);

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
    DrawRect(Mark, CX - 2 * Unit, CY - 2 * Unit, 4 * Unit, 4 * Unit);

    float Y = 24 * Unit;
    for (const TPair<FString, float>& Item : Walker->Pack)
    {
        DrawText(FString::Printf(TEXT("%s  %d"), *Item.Key, FMath::FloorToInt(Item.Value)), FLinearColor(1, 1, 1, 0.9f), 24 * Unit, Y, Font, Unit);
        Y += 22 * Unit;
    }
}
