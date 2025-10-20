#include "EspeakNGTypes.h"

FString FEspeakNGUtils::LanguageToVoiceName(EEspeakNGLanguage Language)
{
    switch (Language)
    {
        case EEspeakNGLanguage::English_US:
            return TEXT("en-us");
        case EEspeakNGLanguage::English_GB:
            return TEXT("en-gb");
        case EEspeakNGLanguage::Korean:
            return TEXT("ko");
        case EEspeakNGLanguage::Japanese:
            return TEXT("ja");
        case EEspeakNGLanguage::Chinese:
            return TEXT("zh");
        case EEspeakNGLanguage::French:
            return TEXT("fr");
        case EEspeakNGLanguage::German:
            return TEXT("de");
        case EEspeakNGLanguage::Spanish:
            return TEXT("es");
        case EEspeakNGLanguage::Italian:
            return TEXT("it");
        case EEspeakNGLanguage::Custom:
        default:
            return TEXT("en-us");
    }
}

const char* FEspeakNGUtils::LanguageToEspeakName(EEspeakNGLanguage Language)
{
    switch (Language)
    {
        case EEspeakNGLanguage::English_US:
            return "en-us";
        case EEspeakNGLanguage::English_GB:
            return "en-gb";
        case EEspeakNGLanguage::Korean:
            return "ko";
        case EEspeakNGLanguage::Japanese:
            return "ja";
        case EEspeakNGLanguage::Chinese:
            return "zh";
        case EEspeakNGLanguage::French:
            return "fr";
        case EEspeakNGLanguage::German:
            return "de";
        case EEspeakNGLanguage::Spanish:
            return "es";
        case EEspeakNGLanguage::Italian:
            return "it";
        case EEspeakNGLanguage::Custom:
        default:
            return "en-us";
    }
}

EEspeakNGStatus FEspeakNGUtils::ConvertEspeakError(int32 EspeakErrorCode)
{
    if (EspeakErrorCode == 0)
    {
        return EEspeakNGStatus::Success;
    }
    
    switch (EspeakErrorCode)
    {
        case -1:
            return EEspeakNGStatus::UnknownError;
        case 1:
            return EEspeakNGStatus::ConversionError;
        case 2:
            return EEspeakNGStatus::VoiceNotFound;
        default:
            return EEspeakNGStatus::UnknownError;
    }
}

FString FEspeakNGUtils::StatusToString(EEspeakNGStatus Status)
{
    switch (Status)
    {
        case EEspeakNGStatus::Success:
            return TEXT("Success");
        case EEspeakNGStatus::NotInitialized:
            return TEXT("EspeakNG is not initialized");
        case EEspeakNGStatus::InitializeFailed:
            return TEXT("Failed to initialize EspeakNG");
        case EEspeakNGStatus::InvalidParameter:
            return TEXT("Invalid parameter provided");
        case EEspeakNGStatus::VoiceNotFound:
            return TEXT("Voice not found");
        case EEspeakNGStatus::ConversionError:
            return TEXT("Text to phoneme conversion error");
        case EEspeakNGStatus::UnknownError:
        default:
            return TEXT("Unknown error occurred");
    }
} 