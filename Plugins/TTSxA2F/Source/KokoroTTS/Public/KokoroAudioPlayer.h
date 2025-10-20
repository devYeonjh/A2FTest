#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Tasks/Task.h"
#include "HAL/ThreadSafeBool.h"
#include "KokoroAudioPlayer.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogKokoroAudio, Log, All);

// 오디오 재생 완료 델리게이트 (Regular delegate - DYNAMIC 사용 금지)
DECLARE_MULTICAST_DELEGATE(FOnKokoroAudioPlaybackFinished);

// 스트리밍 청크 준비 델리게이트  
DECLARE_MULTICAST_DELEGATE_OneParam(FOnKokoroStreamingChunkReady, const TArray<float>&);

// 스트리밍 청크 버퍼링 델리게이트
DECLARE_MULTICAST_DELEGATE_OneParam(FOnKokoroStreamingBufferStatus, float);

// 스트리밍 오디오 청크 구조체
USTRUCT()
struct KOKOROTTS_API FKokoroAudioChunk
{
    GENERATED_BODY()

    FKokoroAudioChunk()
        : SampleRate(24000)
        , bIsLastChunk(false)
    {
    }

    UPROPERTY()
    TArray<float> AudioData;

    UPROPERTY()
    int32 SampleRate;

    UPROPERTY()
    bool bIsLastChunk;
};

// UKokoroSoundWave 제거 - UE5.5 호환성 문제로 인해 표준 USoundWave 사용

/**
 * Kokoro 오디오 플레이어 - TTS 오디오 재생 관리
 * 스트리밍 큐 시스템과 비동기 처리 지원
 */
UCLASS(BlueprintType)
class KOKOROTTS_API UKokoroAudioPlayer : public UObject
{
    GENERATED_BODY()

public:
    UKokoroAudioPlayer();

    // 초기화/정리
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    bool Initialize(UObject* WorldContextObject);
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    void Shutdown();
    
    bool IsInitialized() const { return bIsInitialized; }

    // 오디오 재생
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    bool PlayAudio(const TArray<float>& AudioData, int32 SampleRate = 24000);
    
    // 스트리밍 재생 (개선된 버전)
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    bool StartStreamingPlayback(int32 SampleRate = 24000);
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    bool AddStreamingChunk(const TArray<float>& AudioChunk);
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    void EndStreamingPlayback();

    // 비동기 스트리밍 큐 시스템
    void PrepareForStreaming();
    void PlayStreamingChunk(const TArray<float>& AudioChunk, int32 SampleRate);
    void FinishStreamingPlayback();

    // 재생 제어
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    void StopAudio();
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    void PauseAudio();
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    void ResumeAudio();

    // 상태 확인
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    bool IsPlaying() const;
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    bool IsPaused() const;
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    bool IsStreaming() const { return bIsStreaming; }
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    float GetPlaybackProgress() const;

    // 큐 상태 확인
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    int32 GetQueuedChunkCount() const;
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    float GetBufferDuration() const;

    // 볼륨 제어
    UFUNCTION(BlueprintCallable, Category = "Kokoro|Audio")
    void SetVolume(float Volume);
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro|Audio")
    float GetVolume() const;

    // 델리게이트 (Regular delegates - DYNAMIC 금지)
    FOnKokoroAudioPlaybackFinished OnPlaybackFinished;
    FOnKokoroStreamingChunkReady OnStreamingChunkReady;
    FOnKokoroStreamingBufferStatus OnBufferStatusChanged;

protected:
    // 오디오 컴포넌트 콜백
    UFUNCTION()
    void HandleAudioFinished();

    // 비동기 큐 처리
    void ProcessAudioQueue();
    void QueueAudioChunk(const FKokoroAudioChunk& Chunk);

private:
    // 내부 헬퍼 함수
    bool CreateAudioComponent(UObject* WorldContextObject);
    void CleanupAudioResources();
    void StartQueueProcessor();
    void StopQueueProcessor();

    // 오디오 컴포넌트
    UPROPERTY()
    TObjectPtr<UAudioComponent> AudioComponent;
    
    // 사운드웨이브 (표준 USoundWave 사용)
    UPROPERTY()
    TObjectPtr<USoundWave> CurrentSoundWave;
    
    // 스트리밍 상태
    bool bIsStreaming;
    int32 StreamingSampleRate;
    TArray<float> StreamingBuffer;
    
    // 재생 상태
    bool bIsInitialized;
    float VolumeMultiplier;

    // 비동기 큐 시스템
    TQueue<FKokoroAudioChunk, EQueueMode::Mpsc> AudioChunkQueue;
    FThreadSafeBool bQueueProcessorRunning;
    std::atomic<bool> bShouldStopQueueProcessor;
    
    // 큐 상태 추적
    std::atomic<int32> QueuedChunkCount;
    std::atomic<float> BufferedDuration;
    
    // 스레드 안전성
    mutable FCriticalSection StreamingStateCriticalSection;
}; 