#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "EspeakNGTypes.h"
#include "EspeakNGWrapper.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogEspeakNGWrapper, Log, All);

// 음소 변환 완료 델리게이트
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPhonemesReady, const FEspeakNGPhonemeResult&, Result);

/**
 * EspeakNG 라이브러리 래퍼 클래스
 * 텍스트를 IPA 음소로 변환하는 핵심 기능 제공
 */
UCLASS(BlueprintType, Blueprintable)
class KOKOROTTS_API UEspeakNGWrapper : public UObject
{
    GENERATED_BODY()

public:
    UEspeakNGWrapper();

    // 초기화 및 정리
    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    bool Initialize(const FString& DataPath = TEXT(""));

    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    void Shutdown();

    UFUNCTION(BlueprintPure, Category = "EspeakNG")
    bool IsInitialized() const { return bIsInitialized; }

    // 핵심 음소 변환 기능
    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    FEspeakNGPhonemeResult TextToPhonemes(const FString& Text, 
                                         EEspeakNGPhonemeMode PhonemeMode = EEspeakNGPhonemeMode::IPA);

    // 비동기 음소 변환
    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    void TextToPhonemesAsync(const FString& Text, 
                            const FOnPhonemesReady& OnComplete,
                            EEspeakNGPhonemeMode PhonemeMode = EEspeakNGPhonemeMode::IPA);

    // 음성 설정
    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    bool SetVoiceByName(const FString& VoiceName);

    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    bool SetLanguage(EEspeakNGLanguage Language);

    // 유틸리티
    UFUNCTION(BlueprintPure, Category = "EspeakNG")
    TArray<FString> GetAvailableVoices() const;

    UFUNCTION(BlueprintCallable, Category = "EspeakNG")
    void ClearCache();

protected:
    virtual void BeginDestroy() override;

private:
    // 상태
    bool bIsInitialized;

    // 스레드 안전성
    mutable FCriticalSection EspeakCriticalSection;

    // 성능 최적화를 위한 캐시
    TMap<FString, FString> PhonemeCache;
    mutable FCriticalSection CacheCriticalSection;

    // 내부 헬퍼 함수들
    FString GetDefaultDataPath() const;
    FString NormalizeTextForPhonemes(const FString& InputText) const;
    FString GetCacheKey(const FString& Text, EEspeakNGPhonemeMode PhonemeMode) const;
    
    // 내부 음소 변환 (스레드 안전 보장됨)
    FEspeakNGPhonemeResult InternalTextToPhonemes(const FString& Text, EEspeakNGPhonemeMode PhonemeMode);
};