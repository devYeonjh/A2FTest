#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Templates/SharedPointer.h"
#include "KokoroConfig.h"

#include "KokoroTTS.generated.h"

class UKokoroTokenizer;
class UKokoroAudioPlayer;
class UKokoroNNEInterface;
class UKokoroStreamingManager;

// 로깅 카테고리
DECLARE_LOG_CATEGORY_EXTERN(LogKokoro, Log, All);
DECLARE_LOG_CATEGORY_EXTERN(LogKokoroTTS, Log, All);

DECLARE_MULTICAST_DELEGATE_OneParam(FOnKokoroAudioChunk, const TArray<float>&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnKokoroStreamComplete, bool);

// 에러 타입 정의
UENUM(BlueprintType)
enum class EKokoroError : uint8
{
    None            UMETA(DisplayName = "No Error"),
    ModelLoadFailed UMETA(DisplayName = "Model Load Failed"),
    VoiceNotFound   UMETA(DisplayName = "Voice Not Found"),
    InferenceFailed UMETA(DisplayName = "Inference Failed"),
    InvalidInput    UMETA(DisplayName = "Invalid Input"),
    TokenizeFailed  UMETA(DisplayName = "Tokenize Failed"),
    NotInitialized  UMETA(DisplayName = "Not Initialized")
};

// 오디오 결과 구조체
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroAudioResult
{
    GENERATED_BODY()

    FKokoroAudioResult()
        : bSuccess(false)
        , SampleRate(KokoroConstants::SAMPLE_RATE)
        , Error(EKokoroError::None)
    {
    }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Result")
    bool bSuccess;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Result")
    TArray<float> AudioSamples;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Result")
    int32 SampleRate;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Result")
    EKokoroError Error;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio Result")
    FString ErrorMessage;
};

/**
 * Kokoro TTS 메인 클래스
 * UE5.5 Tasks System 기반 비동기 TTS 시스템
 */
UCLASS(BlueprintType, Blueprintable)
class KOKOROTTS_API UKokoro : public UObject
{
    GENERATED_BODY()

public:
    UKokoro();

    // 초기화 및 정리
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    bool Initialize(UNNEModelData* InModelData, const FString& InVoicesPath = TEXT("Models/voices-v1.0.bin"));

    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    void Shutdown();

    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    bool IsInitialized() const { return bIsInitialized; }

    // 오디오 플레이어 초기화 (월드 컨텍스트 필요)
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    bool InitializeAudioPlayer(UObject* WorldContextObject);

    // 메인 API (Python create() 메서드 동일)
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    FKokoroAudioResult Create(const FString& Text, const FString& Voice = TEXT("af_sarah"), float Speed = 1.0f);

    // 스트리밍 API (UE5.5 Tasks System 기반)
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    FGuid CreateStream(const FString& Text, const FString& Voice = TEXT("af_sarah"), float Speed = 1.0f);

    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    bool CancelStream(const FGuid& StreamId);

    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    void CancelAllStreams();

    // 스트리밍 상태 조회
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    bool IsStreaming() const;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    int32 GetActiveStreamCount() const;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    TArray<FGuid> GetActiveStreamIds() const;

    // 음성 관리 (Python get_voices() 메서드 동일)
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    TArray<FString> GetVoices() const;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    TArray<float> GetVoiceStyle(const FString& Voice, int32 TokenLength) const;

    // 오디오 재생 제어
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    bool PlayAudio(const TArray<float>& AudioData, int32 SampleRate = 24000);

    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    void StopAudio();

    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS")
    void SetVolume(float Volume);

    // 상태 확인
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro TTS")
    bool IsPlaying() const;

    // 델리게이트 (Regular delegates - DYNAMIC 금지)
    FOnKokoroAudioChunk OnAudioChunk;
    FOnKokoroStreamComplete OnStreamComplete;

protected:
    // 내부 헬퍼 메서드들
    FKokoroAudioResult CreateAudio(const TArray<FString>& Tokens, const FString& Voice, float Speed);
    TArray<FString> SplitPhonemes(const FString& Text, const FString& Language = TEXT("en-us"));

    // 파일 로딩 메서드들
    bool LoadVoices();
    bool LoadVoicesFromKOKTFormat(const TArray<uint8>& BinaryData);

    // 컴포넌트 초기화
    bool InitializeComponents();
    
    // 스트리밍 델리게이트 설정
    void SetupStreamingDelegates();

    // 구현 노트: 비동기 스트리밍은 UKokoroStreamingManager로 이동됨

    // 유틸리티 함수들
    static FString TrimWhitespace(const FString& Text);

private:
    // 초기화 상태
    bool bIsInitialized;

    // 설정
    UPROPERTY()
    FKokoroConfig Config;
    
    // 컴포넌트들 (TObjectPtr 사용)
    UPROPERTY()
    TObjectPtr<UKokoroTokenizer> Tokenizer;

    UPROPERTY()
    TObjectPtr<UKokoroAudioPlayer> AudioPlayer;

    UPROPERTY()
    TObjectPtr<UKokoroNNEInterface> NNEInterface;

    UPROPERTY()
    TObjectPtr<UKokoroStreamingManager> StreamingManager;

    // 음성 데이터
    TMap<FString, TArray<float>> VoicesData;
    
    // 스레드 안전성
    mutable FCriticalSection VoicesDataCriticalSection;
}; 