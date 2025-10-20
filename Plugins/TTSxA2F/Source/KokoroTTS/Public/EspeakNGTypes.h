#pragma once

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "EspeakNGTypes.generated.h"

UENUM(BlueprintType)
enum class EEspeakNGStatus : uint8
{
    Success         UMETA(DisplayName = "Success"),
    NotInitialized  UMETA(DisplayName = "Not Initialized"),
    InitializeFailed UMETA(DisplayName = "Initialize Failed"),
    InvalidParameter UMETA(DisplayName = "Invalid Parameter"),
    VoiceNotFound   UMETA(DisplayName = "Voice Not Found"),
    ConversionError UMETA(DisplayName = "Conversion Error"),
    UnknownError    UMETA(DisplayName = "Unknown Error")
};

UENUM(BlueprintType)
enum class EEspeakNGLanguage : uint8
{
    English_US      UMETA(DisplayName = "English (US)"),
    English_GB      UMETA(DisplayName = "English (GB)"),
    Korean          UMETA(DisplayName = "Korean"),
    Japanese        UMETA(DisplayName = "Japanese"),
    Chinese         UMETA(DisplayName = "Chinese"),
    French          UMETA(DisplayName = "French"),
    German          UMETA(DisplayName = "German"),
    Spanish         UMETA(DisplayName = "Spanish"),
    Italian         UMETA(DisplayName = "Italian"),
    Custom          UMETA(DisplayName = "Custom")
};

UENUM(BlueprintType)
enum class EEspeakNGPhonemeMode : uint8
{
    Default         UMETA(DisplayName = "Default"),
    IPA             UMETA(DisplayName = "IPA (International Phonetic Alphabet)"),
    Features        UMETA(DisplayName = "Features"),
    Mbrola          UMETA(DisplayName = "Mbrola"),
    Tie             UMETA(DisplayName = "Tie")
};

USTRUCT(BlueprintType)
struct KOKOROTTS_API FEspeakNGVoiceSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Voice Settings")
    EEspeakNGLanguage Language = EEspeakNGLanguage::English_US;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voice Settings", meta = (ClampMin = "50", ClampMax = "450"))
    int32 Rate = 175;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voice Settings", meta = (ClampMin = "0", ClampMax = "200"))
    int32 Volume = 100;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voice Settings", meta = (ClampMin = "0", ClampMax = "100"))
    int32 Pitch = 50;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voice Settings", meta = (ClampMin = "0", ClampMax = "100"))
    int32 Range = 50;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Voice Settings")
    FString CustomVoiceName;

    FEspeakNGVoiceSettings()
    {
        Language = EEspeakNGLanguage::English_US;
        Rate = 175;
        Volume = 100;
        Pitch = 50;
        Range = 50;
        CustomVoiceName = TEXT("");
    }
};

USTRUCT(BlueprintType)
struct KOKOROTTS_API FEspeakNGPhonemeResult
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phoneme Result")
    FString Phonemes;

    UPROPERTY(EditAnywhere, Category = "Phoneme Result")
    EEspeakNGStatus Status = EEspeakNGStatus::Success;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phoneme Result")
    FString ErrorMessage;

    FEspeakNGPhonemeResult()
    {
        Phonemes = TEXT("");
        Status = EEspeakNGStatus::Success;
        ErrorMessage = TEXT("");
    }
};

class KOKOROTTS_API FEspeakNGUtils
{
public:
    static FString LanguageToVoiceName(EEspeakNGLanguage Language);
    static const char* LanguageToEspeakName(EEspeakNGLanguage Language);
    static EEspeakNGStatus ConvertEspeakError(int32 EspeakErrorCode);
    static FString StatusToString(EEspeakNGStatus Status);
}; 