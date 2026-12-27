#pragma once
#include "GameFramework/HUD.h"
#include "VerdantHUD.generated.h"

/** Crosshair, what the tool is aimed at, both packs, and the chat with Carl. */
UCLASS()
class AVerdantHUD : public AHUD
{
    GENERATED_BODY()
public:
    AVerdantHUD();
    virtual void DrawHUD() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    bool IsTyping() const { return Panel.IsValid(); }

private:
    class ACompanion* GetCarl() const;
    void OpenChat(bool bVoice);
    void CloseChat();
    void DrawChat(const class ACompanion& Carl, UFont* Font, float Unit);

    TSharedPtr<class SWidget> Panel;
    TSharedPtr<class SEditableTextBox> Box;
    /** Set by the text box and carried out in Tick, because closing destroys the box. */
    bool bSend = false, bCancel = false;
    bool bByVoice = false, bListening = false, bVoiceBusy = false;
    double OpenedAt = 0, ChangedAt = 0;
    float UntilVoice = 0;
};
