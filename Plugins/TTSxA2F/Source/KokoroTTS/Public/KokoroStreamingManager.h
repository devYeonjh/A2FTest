#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Templates/SharedPointer.h"
#include "Templates/UniquePtr.h"
#include "Containers/Queue.h"
#include "HAL/CriticalSection.h"
#include <atomic>
#include "Tasks/Task.h"

#include "KokoroStreamingManager.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogKokoroStreaming, Log, All);

// Forward declarations
class UKokoro;
class UKokoroNNEInterface;
class UKokoroTokenizer;
class UKokoroAudioPlayer;
struct FKokoroInferenceRequest;
struct FKokoroInferenceResult;

// 스트리밍 상태 열거형 (상태 머신)
UENUM(BlueprintType)
enum class EKokoroStreamingState : uint8
{
    Idle            UMETA(DisplayName = "Idle"),
    Preprocessing   UMETA(DisplayName = "Preprocessing"),
    Processing      UMETA(DisplayName = "Processing"), 
    Buffering       UMETA(DisplayName = "Buffering"),
    Playing         UMETA(DisplayName = "Playing"),
    Cancelling      UMETA(DisplayName = "Cancelling"),
    Error           UMETA(DisplayName = "Error")
};

// 청크 처리 상태
UENUM(BlueprintType)
enum class EChunkProcessingState : uint8
{
    Queued          UMETA(DisplayName = "Queued"),
    Processing      UMETA(DisplayName = "Processing"),
    Completed       UMETA(DisplayName = "Completed"),
    Failed          UMETA(DisplayName = "Failed"),
    Cancelled       UMETA(DisplayName = "Cancelled")
};

// 스트리밍 설정 구조체
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroStreamingConfig
{
    GENERATED_BODY()

    FKokoroStreamingConfig()
        : MaxConcurrentChunks(3)
        , ChunkOverlapSamples(1024)
        , MinBufferSize(8192)
        , MaxBufferSize(65536)
        , BufferThresholdPercent(0.3f)
        , MaxRetryAttempts(3)
        , ChunkTimeoutSeconds(30.0f)
    {
    }

    // 동시 처리할 최대 청크 수
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Performance")
    int32 MaxConcurrentChunks;

    // 청크 간 오버랩 샘플 수 (부드러운 연결)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
    int32 ChunkOverlapSamples;

    // 최소/최대 버퍼 크기
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
    int32 MinBufferSize;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
    int32 MaxBufferSize;

    // 버퍼 임계값 (%)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
    float BufferThresholdPercent;

    // 재시도 설정
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Error Handling")
    int32 MaxRetryAttempts;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Error Handling")
    float ChunkTimeoutSeconds;
};

// 텍스트 청크 구조체
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroTextChunk
{
    GENERATED_BODY()

    FKokoroTextChunk()
        : ChunkIndex(0)
        , Priority(0)
        , ProcessingState(EChunkProcessingState::Queued)
        , RetryCount(0)
    {
    }

    // 청크 식별자
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chunk")
    int32 ChunkIndex;

    // 텍스트 내용
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chunk")
    FString Text;

    // 처리 우선순위
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chunk")
    int32 Priority;

    // 처리 상태
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chunk")
    EChunkProcessingState ProcessingState;

    // 재시도 횟수
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chunk")
    int32 RetryCount;

    // 오디오 데이터 (처리 완료 후)
    TArray<float> AudioSamples;
    int32 SampleRate = 24000;

    // 처리 시간 통계
    double ProcessingStartTime = 0.0;
    double ProcessingEndTime = 0.0;
};

// 오디오 버퍼 관리
class KOKOROTTS_API FKokoroAudioBuffer
{
public:
    FKokoroAudioBuffer();
    ~FKokoroAudioBuffer();

    // 버퍼 관리
    void Initialize(int32 InitialCapacity);
    void Reset();
    
    // 데이터 추가/소비
    bool EnqueueAudio(const TArray<float>& AudioData, int32 ChunkIndex);
    bool DequeueAudio(TArray<float>& OutAudioData, int32 RequestedSamples);
    
    // 상태 확인
    int32 GetAvailableSamples() const;
    float GetBufferFillPercent() const;
    bool IsEmpty() const;
    bool IsFull() const;
    
    // 버퍼 조정
    void AdjustBufferSize(int32 NewCapacity);

private:
    mutable FCriticalSection BufferCriticalSection;
    TArray<float> CircularBuffer;
    std::atomic<int32> ReadPosition;
    std::atomic<int32> WritePosition;
    std::atomic<int32> BufferCapacity;
    std::atomic<int32> AvailableSamples;
};

// 스트리밍 세션 관리
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroStreamingSession
{
    GENERATED_BODY()

    FKokoroStreamingSession()
        : SessionId(FGuid::NewGuid())
        , State(EKokoroStreamingState::Idle)
        , TotalChunks(0)
        , ProcessedChunks(0)
        , Speed(1.0f)
        , bCancellationRequested(false)
    {
    }

    // 세션 식별자
    FGuid SessionId;

    // 스트리밍 상태
    EKokoroStreamingState State;

    // 요청 정보
    FString OriginalText;
    FString VoiceName;
    float Speed;

    // 청크 관리
    TArray<FKokoroTextChunk> TextChunks;
    int32 TotalChunks;
    std::atomic<int32> ProcessedChunks;

    // 취소 플래그
    std::atomic<bool> bCancellationRequested;

    // Task 관리 (UE5.5 Tasks System)
    TArray<UE::Tasks::TTask<void>> ActiveTasks;
    UE::Tasks::FPipe ProcessingPipe; // 순차 처리용
    UE::Tasks::FTaskEvent PreprocessingCompleteEvent;
    UE::Tasks::FTaskEvent AllChunksProcessedEvent;

    // 성능 통계
    double SessionStartTime = 0.0;
    double FirstAudioTime = 0.0;
    double SessionEndTime = 0.0;
};

// Delegate 정의 (Regular delegates - DYNAMIC 금지, 가이드라인 준수)
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnStreamingStateChanged, EKokoroStreamingState, EKokoroStreamingState);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnChunkProcessed, int32, const TArray<float>&);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnStreamingProgress, int32, int32, float);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnStreamingError, int32, const FString&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnStreamingComplete, bool);

/**
 * Kokoro TTS 스트리밍 매니저
 * UE5.5 Tasks System과 Async Loading 패턴을 사용한 고성능 비동기 TTS 시스템
 */
UCLASS(BlueprintType)
class KOKOROTTS_API UKokoroStreamingManager : public UObject
{
    GENERATED_BODY()

public:
    UKokoroStreamingManager();
    
    // 초기화 및 정리
    UFUNCTION(BlueprintCallable, Category = "Kokoro Streaming")
    bool Initialize(UKokoro* InOwner, const FKokoroStreamingConfig& InConfig = FKokoroStreamingConfig());
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro Streaming")
    void Shutdown();

    // 스트리밍 제어
    UFUNCTION(BlueprintCallable, Category = "Kokoro Streaming")
    FGuid StartStreaming(const FString& Text, const FString& Voice, float Speed = 1.0f);
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro Streaming")
    bool CancelStreaming(const FGuid& SessionId);
    
    UFUNCTION(BlueprintCallable, Category = "Kokoro Streaming")
    void CancelAllStreaming();

    // 상태 확인
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    bool IsInitialized() const { return bIsInitialized; }
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    EKokoroStreamingState GetStreamingState(const FGuid& SessionId) const;
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    TArray<FGuid> GetActiveSessionIds() const;
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    int32 GetActiveSessionCount() const { return ActiveSessions.Num(); }

    // 설정 관리
    UFUNCTION(BlueprintCallable, Category = "Kokoro Streaming")
    void UpdateConfig(const FKokoroStreamingConfig& NewConfig);
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    FKokoroStreamingConfig GetConfig() const { return Config; }

    // 통계 정보
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    float GetBufferFillPercent() const;
    
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro Streaming")
    int32 GetQueuedChunkCount() const;

    // Delegates
    FOnStreamingStateChanged OnStreamingStateChanged;
    FOnChunkProcessed OnChunkProcessed;
    FOnStreamingProgress OnStreamingProgress;
    FOnStreamingError OnStreamingError;
    FOnStreamingComplete OnStreamingComplete;

protected:
    // 텍스트 전처리 (UE5.5 Tasks 사용)
    UE::Tasks::TTask<bool> PreprocessTextAsync(FKokoroStreamingSession& Session);
    
    // 청크 처리 (병렬 처리)
    void ProcessChunksAsync(FKokoroStreamingSession& Session);
    
    // 개별 청크 처리
    UE::Tasks::TTask<bool> ProcessSingleChunkAsync(
        TWeakObjectPtr<UKokoroStreamingManager> WeakThis,
        FKokoroTextChunk& Chunk,
        const FString& VoiceName,
        float Speed
    );
    
    // 오디오 버퍼 관리
    void StartAudioPlayback(FKokoroStreamingSession& Session);
    void UpdateAudioBuffer();
    
    // 상태 전환
    void TransitionState(FKokoroStreamingSession& Session, EKokoroStreamingState NewState);
    
    // 에러 처리
    void HandleChunkError(FKokoroStreamingSession& Session, int32 ChunkIndex, const FString& ErrorMessage);
    void RetryChunk(FKokoroStreamingSession& Session, int32 ChunkIndex);

    // 세션 관리
    FKokoroStreamingSession* FindSession(const FGuid& SessionId);
    void RemoveSession(const FGuid& SessionId);
    void CleanupSession(FKokoroStreamingSession& Session);

    // 텍스트 분할 (가이드라인의 최적화된 청킹)
    TArray<FString> SplitTextIntoChunks(const FString& Text) const;
    
    // 우선순위 계산
    int32 CalculateChunkPriority(int32 ChunkIndex, int32 TotalChunks) const;

private:
    // 초기화 상태
    bool bIsInitialized;
    
    // 구성 요소 참조 (WeakPtr로 안전성 보장)
    UPROPERTY()
    TWeakObjectPtr<UKokoro> OwnerRef;
    
    // 설정
    FKokoroStreamingConfig Config;
    
    // 활성 세션 관리
    TMap<FGuid, TUniquePtr<FKokoroStreamingSession>> ActiveSessions;
    mutable FCriticalSection SessionsCriticalSection;
    
    // 오디오 버퍼
    TUniquePtr<FKokoroAudioBuffer> AudioBuffer;
    
    // 청크 처리 큐 (우선순위 기반)
    TQueue<TPair<int32, FGuid>> ChunkProcessingQueue; // Priority, SessionId
    mutable FCriticalSection QueueCriticalSection;
    
    // 전역 스레드 풀 관리 (Tasks System으로 대체됨)
    UE::Tasks::FPipe MainProcessingPipe;
    UE::Tasks::FPipe AudioOutputPipe;
    
    // 성능 모니터링
    std::atomic<int32> TotalChunksProcessed;
    std::atomic<int32> TotalRetryAttempts;
    std::atomic<double> AverageProcessingTime;
    
    // 정리 타이머 (UE5 Timer 사용)
    FTimerHandle CleanupTimerHandle;
    
    // 디버깅 및 로깅
    void LogSessionState(const FKokoroStreamingSession& Session, const FString& Context) const;
    void LogPerformanceStats() const;
};