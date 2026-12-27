#include "Progress.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogProgress, Log, All);

namespace
{
    TArray<TSharedPtr<FJsonValue>> List(TSet<FString> Names)
    {
        Names.Sort([](const FString& A, const FString& B) { return A < B; });
        TArray<TSharedPtr<FJsonValue>> Out;
        for (const FString& Name : Names) Out.Add(MakeShared<FJsonValueString>(Name));
        return Out;
    }
    TSharedRef<FJsonObject> Amounts(const TMap<FString, float>& Pack)
    {
        const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
        for (const TPair<FString, float>& P : Pack) O->SetNumberField(P.Key, FMath::RoundToInt(P.Value));
        return O;
    }
    void ReadList(const FJsonObject& O, const TCHAR* Key, TSet<FString>& Out)
    {
        TArray<FString> Names;
        if (O.TryGetStringArrayField(Key, Names)) Out.Append(Names);
    }
    void ReadAmounts(const FJsonObject& O, const TCHAR* Key, TMap<FString, float>& Out)
    {
        const TSharedPtr<FJsonObject>* Pack;
        double Amount;
        if (O.TryGetObjectField(Key, Pack))
            for (const auto& P : (*Pack)->Values) if (P.Value && P.Value->TryGetNumber(Amount) && Amount > 0) Out.Add(FString(P.Key), float(Amount));
    }
}

void FProgress::Load()
{
    // Tests never touch the player's save. -SaveFile= gives one of their own.
    const TCHAR* Line = FCommandLine::Get();
    if (!FParse::Value(Line, TEXT("-SaveFile="), Path))
    {
        for (const TCHAR* Flag : {TEXT("-CarlPort="), TEXT("-Fight"), TEXT("-Cistern"), TEXT("-Garden"), TEXT("-Tour=")}) if (FCString::Stristr(Line, Flag)) return;
        Path = FPaths::ProjectSavedDir() / TEXT("progress.json");
    }
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent)) return;
    TSharedPtr<FJsonObject> O;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) || !O)
    {
        // Kept aside, never overwritten.
        const FString Aside = Path + TEXT(".broken-") + FDateTime::UtcNow().ToString();
        IFileManager::Get().Move(*Aside, *Path);
        UE_LOG(LogProgress, Error, TEXT("The save could not be read. It was moved to %s and a new one starts."), *Aside);
        return;
    }
    bNew = false;
    ReadList(*O, TEXT("skills"), Skills);
    ReadList(*O, TEXT("open_gates"), Gates);
    ReadList(*O, TEXT("beaten"), Beaten);
    ReadAmounts(*O, TEXT("pack"), Pack);
    ReadAmounts(*O, TEXT("carl_pack"), CarlPack);
    bool bPour = false;
    if (O->TryGetBoolField(TEXT("pour"), bPour) && bPour) Skills.Add(TEXT("pour"));    // v0.7
}

void FProgress::Save()
{
    if (Path.IsEmpty()) return;
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    O->SetArrayField(TEXT("skills"), List(Skills));
    O->SetArrayField(TEXT("open_gates"), List(Gates));
    O->SetArrayField(TEXT("beaten"), List(Beaten));
    O->SetObjectField(TEXT("pack"), Amounts(Pack));
    O->SetObjectField(TEXT("carl_pack"), Amounts(CarlPack));
    FString Text;
    FJsonSerializer::Serialize(O, TJsonWriterFactory<>::Create(&Text));
    if (Text == Written) return;
    // Written beside the old file first, so a crash can't leave half a save.
    const FString Next = Path + TEXT(".new");
    if (FFileHelper::SaveStringToFile(Text, *Next) && IFileManager::Get().Move(*Path, *Next)) Written = Text;
    else UE_LOG(LogProgress, Error, TEXT("The save could not be written to %s"), *Path);
}
