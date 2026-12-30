#pragma once
#include "GameFramework/HUD.h"
#include "VerdantHUD.generated.h"

/** Crosshair, what the tool is aimed at, both packs, and the chat with Carl. */
UCLASS()
class AVerdantHUD : public AHUD
{
    GENERATED_BODY()
public:
    /** Keeps the desktop from squeezing the window below two cells. False until there is a window. */
    static bool KeepWide();
    AVerdantHUD();
    virtual void DrawHUD() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** True while the chat box is open or the mouse is free, when input must not move the player. */
    bool IsTyping() const { return Panel.IsValid() || Veil.IsValid(); }

    /** The player is talking into the microphone. */
    bool IsListening() const { return bListening || bTalking; }

private:
    class ACompanion* GetCarl() const;
    void OpenChat(bool bVoice);
    void CloseChat();
    void FreeMouse();
    void GrabMouse();
    /** Runs Voxtype's own command: start, stop or cancel. Its Scroll Lock key works as before. */
    void Voice(const TCHAR* Command);
    void TickTalkKey(double Now);
    /** Where Voxtype writes what was said with T. No keys are typed, so none can mix with the words. */
    FString WordsPath() const;
    /** Sends those words to Carl once Voxtype has finished with them. */
    void TickWords(double Now);
    /** Shows what the pack just gained or lost, for a few seconds. Otherwise nothing: Carl can be asked. */
    /** Amounts the player has just changed. What Carl brings in meanwhile stays off the screen. */
    void DrawPack(const class AWanderer& Walker, bool bWatching, UFont* Font, float Unit);
    void DrawThinking(const class ACompanion& Carl, UFont* Font, float Unit);
    void DrawChat(const class ACompanion& Carl, UFont* Font, float Unit);

    TSharedPtr<class SWidget> Panel;
    TSharedPtr<class SEditableTextBox> Box;
    /** Covers the game while the mouse is free, so the click that grabs it again does nothing else. */
    TSharedPtr<class SWidget> Veil;
    bool bGrab = false, bSized = false;
    /** Set by the text box and carried out in Tick, because closing destroys the box. */
    bool bSend = false, bCancel = false;
    bool bByVoice = false, bListening = false, bVoiceBusy = false, bVoiceReady = false;
    /** T started this recording; bHandsFree after a tap, when a second tap sends. */
    bool bTalking = false, bHandsFree = false;
    /** From pressing T until its words are sent, cancelled or found to be none. */
    bool bAwaitingWords = false;
    double TalkAt = 0, CancelledAt = -10, BusyAt = 0;
    double OpenedAt = 0, ChangedAt = 0;
    float UntilVoice = 0;
    struct FSeen { float Amount = 0; double At = -100; };
    TMap<FString, FSeen> Seen;
};
