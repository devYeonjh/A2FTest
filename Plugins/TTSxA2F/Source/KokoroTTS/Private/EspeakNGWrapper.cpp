#include "EspeakNGWrapper.h"
#include "HAL/PlatformFilemanager.h"
#include "Misc/Paths.h"
#include "Tasks/Task.h"
#include "Async/TaskGraphInterfaces.h"

// EspeakNG 헤더
#include "speak_lib.h"

DEFINE_LOG_CATEGORY(LogEspeakNGWrapper);

UEspeakNGWrapper::UEspeakNGWrapper()
    : bIsInitialized(false)
{
}

void UEspeakNGWrapper::BeginDestroy()
{
    if (bIsInitialized)
    {
        Shutdown();
    }
    Super::BeginDestroy();
}

bool UEspeakNGWrapper::Initialize(const FString& DataPath)
{
    FScopeLock Lock(&EspeakCriticalSection);
    
    if (bIsInitialized)
    {
        UE_LOG(LogEspeakNGWrapper, Warning, TEXT("EspeakNG already initialized"));
        return true;
    }

    // 데이터 경로 결정
    FString ResolvedDataPath = DataPath.IsEmpty() ? GetDefaultDataPath() : DataPath;
    
    if (!FPaths::DirectoryExists(ResolvedDataPath))
    {
        UE_LOG(LogEspeakNGWrapper, Error, TEXT("EspeakNG data directory not found: %s"), *ResolvedDataPath);
        return false;
    }

    // EspeakNG 초기화
    int SampleRate = espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS, 0, TCHAR_TO_UTF8(*ResolvedDataPath), 0);
    
    if (SampleRate == -1)
    {
        UE_LOG(LogEspeakNGWrapper, Error, TEXT("Failed to initialize EspeakNG"));
        return false;
    }

    // 기본 음성 설정
    espeak_SetVoiceByName("en-us");

    bIsInitialized = true;
    UE_LOG(LogEspeakNGWrapper, Log, TEXT("EspeakNG initialized successfully (Sample Rate: %d)"), SampleRate);
    
    return true;
}

void UEspeakNGWrapper::Shutdown()
{
    FScopeLock Lock(&EspeakCriticalSection);
    
    if (!bIsInitialized)
    {
        return;
    }

    // EspeakNG 종료
    espeak_Terminate();
    
    // 캐시 정리
    {
        FScopeLock CacheLock(&CacheCriticalSection);
        PhonemeCache.Reset();
    }

    bIsInitialized = false;
    UE_LOG(LogEspeakNGWrapper, Log, TEXT("EspeakNG shutdown completed"));
}

FEspeakNGPhonemeResult UEspeakNGWrapper::TextToPhonemes(const FString& Text, EEspeakNGPhonemeMode PhonemeMode)
{
    FEspeakNGPhonemeResult Result;
    
    // 입력 검증
    if (Text.IsEmpty())
    {
        Result.Status = EEspeakNGStatus::InvalidInput;
        Result.ErrorMessage = TEXT("Empty text provided");
        return Result;
    }

    // 텍스트 정규화
    FString NormalizedText = NormalizeTextForPhonemes(Text);
    
    // 캐시 확인
    FString CacheKey = GetCacheKey(NormalizedText, PhonemeMode);
    {
        FScopeLock CacheLock(&CacheCriticalSection);
        if (FString* CachedResult = PhonemeCache.Find(CacheKey))
        {
            Result.Phonemes = *CachedResult;
            Result.Status = EEspeakNGStatus::Success;
            return Result;
        }
    }

    // 실제 변환
    Result = InternalTextToPhonemes(NormalizedText, PhonemeMode);
    
    // 성공 시 캐시 저장
    if (Result.Status == EEspeakNGStatus::Success)
    {
        FScopeLock CacheLock(&CacheCriticalSection);
        PhonemeCache.Add(CacheKey, Result.Phonemes);
        
        // 캐시 크기 제한
        if (PhonemeCache.Num() > 500)
        {
            PhonemeCache.Reset();
        }
    }

    return Result;
}

void UEspeakNGWrapper::TextToPhonemesAsync(const FString& Text, const FOnPhonemesReady& OnComplete, EEspeakNGPhonemeMode PhonemeMode)
{
    // 입력 검증
    if (Text.IsEmpty())
    {
        FEspeakNGPhonemeResult ErrorResult;
        ErrorResult.Status = EEspeakNGStatus::InvalidInput;
        ErrorResult.ErrorMessage = TEXT("Empty text provided");
        OnComplete.ExecuteIfBound(ErrorResult);
        return;
    }

    // 스레드 안전을 위해 값 복사
    FString TextCopy = Text;

    // UE5.5 Tasks 시스템 사용
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [this, TextCopy, PhonemeMode, OnComplete]()
    {
        // 백그라운드에서 변환
        FEspeakNGPhonemeResult Result = TextToPhonemes(TextCopy, PhonemeMode);
        
        // 게임 스레드에서 콜백 실행
        AsyncTask(ENamedThreads::GameThread, [OnComplete, Result]()
        {
            OnComplete.ExecuteIfBound(Result);
        });
    });
}

bool UEspeakNGWrapper::SetVoiceByName(const FString& VoiceName)
{
    FScopeLock Lock(&EspeakCriticalSection);
    
    if (!bIsInitialized)
    {
        UE_LOG(LogEspeakNGWrapper, Warning, TEXT("EspeakNG not initialized"));
        return false;
    }

    espeak_ERROR Result = espeak_SetVoiceByName(TCHAR_TO_UTF8(*VoiceName));
    
    if (Result != EE_OK)
    {
        UE_LOG(LogEspeakNGWrapper, Warning, TEXT("Failed to set voice: %s"), *VoiceName);
        return false;
    }

    return true;
}

bool UEspeakNGWrapper::SetLanguage(EEspeakNGLanguage Language)
{
    FString LanguageCode;
    
    switch (Language)
    {
        case EEspeakNGLanguage::English_US:
            LanguageCode = TEXT("en-us");
            break;
        case EEspeakNGLanguage::English_GB:
            LanguageCode = TEXT("en-gb");
            break;
        case EEspeakNGLanguage::Korean:
            LanguageCode = TEXT("ko");
            break;
        case EEspeakNGLanguage::Japanese:
            LanguageCode = TEXT("ja");
            break;
        case EEspeakNGLanguage::Chinese:
            LanguageCode = TEXT("cmn");
            break;
        default:
            LanguageCode = TEXT("en-us");
            break;
    }

    return SetVoiceByName(LanguageCode);
}

TArray<FString> UEspeakNGWrapper::GetAvailableVoices() const
{
    TArray<FString> Voices;
    
    if (!bIsInitialized)
    {
        return Voices;
    }

    // 기본 지원 음성들
    Voices.Add(TEXT("en-us"));
    Voices.Add(TEXT("en-gb"));
    Voices.Add(TEXT("ko"));
    Voices.Add(TEXT("ja"));
    Voices.Add(TEXT("cmn"));
    Voices.Add(TEXT("fr"));
    Voices.Add(TEXT("de"));
    Voices.Add(TEXT("es"));
    
    return Voices;
}

void UEspeakNGWrapper::ClearCache()
{
    FScopeLock Lock(&CacheCriticalSection);
    PhonemeCache.Reset();
    UE_LOG(LogEspeakNGWrapper, Log, TEXT("Phoneme cache cleared"));
}

FString UEspeakNGWrapper::GetDefaultDataPath() const
{
    // 플러그인 내 데이터 경로
    FString PluginDir = FPaths::ProjectPluginsDir() / TEXT("TTSxA2F");
    FString DataPath = PluginDir / TEXT("Source/ThirdParty/EspeakNG/Data");
    
    return FPaths::ConvertRelativePathToFull(DataPath);
}

FString UEspeakNGWrapper::NormalizeTextForPhonemes(const FString& InputText) const
{
    if (InputText.IsEmpty())
    {
        return InputText;
    }

    FString ProcessedText = InputText;
    
    // 앞뒤 공백 제거
    ProcessedText = ProcessedText.TrimStartAndEnd();
    
    // 다양한 공백 문자를 표준 공백으로 변환
    ProcessedText = ProcessedText.Replace(TEXT("\t"), TEXT(" "));
    ProcessedText = ProcessedText.Replace(TEXT("\n"), TEXT(" "));
    ProcessedText = ProcessedText.Replace(TEXT("\r"), TEXT(""));
    
    // 연속된 공백을 단일 공백으로 변환
    while (ProcessedText.Contains(TEXT("  ")))
    {
        ProcessedText = ProcessedText.Replace(TEXT("  "), TEXT(" "));
    }
    
    return ProcessedText;
}

FString UEspeakNGWrapper::GetCacheKey(const FString& Text, EEspeakNGPhonemeMode PhonemeMode) const
{
    return FString::Printf(TEXT("%s_%d"), *Text, (int32)PhonemeMode);
}

FEspeakNGPhonemeResult UEspeakNGWrapper::InternalTextToPhonemes(const FString& Text, EEspeakNGPhonemeMode PhonemeMode)
{
    FEspeakNGPhonemeResult Result;
    
    FScopeLock Lock(&EspeakCriticalSection);
    
    if (!bIsInitialized)
    {
        Result.Status = EEspeakNGStatus::NotInitialized;
        Result.ErrorMessage = TEXT("EspeakNG not initialized");
        return Result;
    }

    // 텍스트를 음소로 변환
    const void* TextPtr = TCHAR_TO_UTF8(*Text);
    int TextMode = espeakCHARS_UTF8;
    int PhonemeFlags = (PhonemeMode == EEspeakNGPhonemeMode::IPA) ? espeakPHONEMES_IPA : espeakPHONEMES_SHOW;
    
    const char* PhonemeResult = espeak_TextToPhonemes(&TextPtr, TextMode, PhonemeFlags);
    
    if (PhonemeResult)
    {
        Result.Phonemes = FString(UTF8_TO_TCHAR(PhonemeResult));
        Result.Status = EEspeakNGStatus::Success;
        UE_LOG(LogEspeakNGWrapper, VeryVerbose, TEXT("Converted '%s' to phonemes: '%s'"), *Text, *Result.Phonemes);
    }
    else
    {
        Result.Status = EEspeakNGStatus::ConversionFailed;
        Result.ErrorMessage = TEXT("Failed to convert text to phonemes");
        UE_LOG(LogEspeakNGWrapper, Warning, TEXT("Failed to convert text to phonemes: %s"), *Text);
    }

    return Result;
}