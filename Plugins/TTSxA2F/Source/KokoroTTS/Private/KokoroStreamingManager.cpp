#include "KokoroStreamingManager.h"
#include "KokoroTTS.h"
#include "KokoroNNEInterface.h"
#include "KokoroTokenizer.h"
#include "KokoroAudioPlayer.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Async/TaskGraphInterfaces.h"

// UE5.5 Tasks System (가이드라인 준수)
using namespace UE::Tasks;

DEFINE_LOG_CATEGORY(LogKokoroStreaming);

// =============================================================================
// FKokoroAudioBuffer 구현 (고성능 Circular Buffer)
// =============================================================================

FKokoroAudioBuffer::FKokoroAudioBuffer()
    : ReadPosition(0)
    , WritePosition(0)
    , BufferCapacity(0)
    , AvailableSamples(0)
{
}

FKokoroAudioBuffer::~FKokoroAudioBuffer()
{
    Reset();
}

void FKokoroAudioBuffer::Initialize(int32 InitialCapacity)
{
    FScopeLock Lock(&BufferCriticalSection);
    
    BufferCapacity = FMath::Max(InitialCapacity, 1024);
    CircularBuffer.SetNumUninitialized(BufferCapacity.load());
    
    ReadPosition = 0;
    WritePosition = 0;
    AvailableSamples = 0;
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("AudioBuffer initialized with capacity: %d"), BufferCapacity.load());
}

void FKokoroAudioBuffer::Reset()
{
    FScopeLock Lock(&BufferCriticalSection);
    
    CircularBuffer.Empty();
    ReadPosition = 0;
    WritePosition = 0;
    AvailableSamples = 0;
    BufferCapacity = 0;
}

bool FKokoroAudioBuffer::EnqueueAudio(const TArray<float>& AudioData, int32 ChunkIndex)
{
    if (AudioData.Num() == 0)
    {
        return false;
    }
    
    FScopeLock Lock(&BufferCriticalSection);
    
    int32 CurrentCapacity = BufferCapacity.load();
    int32 CurrentAvailable = AvailableSamples.load();
    int32 SpaceAvailable = CurrentCapacity - CurrentAvailable;
    
    if (AudioData.Num() > SpaceAvailable)
    {
        UE_LOG(LogKokoroStreaming, Warning, TEXT("Audio buffer overflow: need %d, available %d"), 
               AudioData.Num(), SpaceAvailable);
        return false;
    }
    
    // Circular buffer에 데이터 복사
    int32 CurrentWritePos = WritePosition.load();
    
    for (int32 i = 0; i < AudioData.Num(); ++i)
    {
        CircularBuffer[CurrentWritePos] = AudioData[i];
        CurrentWritePos = (CurrentWritePos + 1) % CurrentCapacity;
    }
    
    WritePosition = CurrentWritePos;
    AvailableSamples += AudioData.Num();
    
    UE_LOG(LogKokoroStreaming, VeryVerbose, TEXT("Enqueued %d samples from chunk %d, buffer: %d/%d"), 
           AudioData.Num(), ChunkIndex, AvailableSamples.load(), CurrentCapacity);
    
    return true;
}

bool FKokoroAudioBuffer::DequeueAudio(TArray<float>& OutAudioData, int32 RequestedSamples)
{
    FScopeLock Lock(&BufferCriticalSection);
    
    int32 CurrentAvailable = AvailableSamples.load();
    int32 SamplesToRead = FMath::Min(RequestedSamples, CurrentAvailable);
    
    if (SamplesToRead <= 0)
    {
        OutAudioData.Empty();
        return false;
    }
    
    OutAudioData.SetNumUninitialized(SamplesToRead);
    
    int32 CurrentReadPos = ReadPosition.load();
    int32 CurrentCapacity = BufferCapacity.load();
    
    for (int32 i = 0; i < SamplesToRead; ++i)
    {
        OutAudioData[i] = CircularBuffer[CurrentReadPos];
        CurrentReadPos = (CurrentReadPos + 1) % CurrentCapacity;
    }
    
    ReadPosition = CurrentReadPos;
    AvailableSamples -= SamplesToRead;
    
    UE_LOG(LogKokoroStreaming, VeryVerbose, TEXT("Dequeued %d samples, buffer: %d/%d"), 
           SamplesToRead, AvailableSamples.load(), CurrentCapacity);
    
    return true;
}

int32 FKokoroAudioBuffer::GetAvailableSamples() const
{
    return AvailableSamples.load();
}

float FKokoroAudioBuffer::GetBufferFillPercent() const
{
    int32 CurrentCapacity = BufferCapacity.load();
    if (CurrentCapacity == 0)
    {
        return 0.0f;
    }
    
    return static_cast<float>(AvailableSamples.load()) / static_cast<float>(CurrentCapacity);
}

bool FKokoroAudioBuffer::IsEmpty() const
{
    return AvailableSamples.load() == 0;
}

bool FKokoroAudioBuffer::IsFull() const
{
    return AvailableSamples.load() >= BufferCapacity.load();
}

void FKokoroAudioBuffer::AdjustBufferSize(int32 NewCapacity)
{
    FScopeLock Lock(&BufferCriticalSection);
    
    if (NewCapacity <= BufferCapacity.load())
    {
        return; // 축소는 지원하지 않음 (데이터 손실 방지)
    }
    
    TArray<float> NewBuffer;
    NewBuffer.SetNumUninitialized(NewCapacity);
    
    // 기존 데이터 복사
    int32 CurrentAvailable = AvailableSamples.load();
    int32 CurrentReadPos = ReadPosition.load();
    int32 CurrentCapacity = BufferCapacity.load();
    
    for (int32 i = 0; i < CurrentAvailable; ++i)
    {
        NewBuffer[i] = CircularBuffer[CurrentReadPos];
        CurrentReadPos = (CurrentReadPos + 1) % CurrentCapacity;
    }
    
    // 버퍼 교체
    CircularBuffer = MoveTemp(NewBuffer);
    BufferCapacity = NewCapacity;
    ReadPosition = 0;
    WritePosition = CurrentAvailable;
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Buffer resized from %d to %d"), CurrentCapacity, NewCapacity);
}

// =============================================================================
// UKokoroStreamingManager 구현
// =============================================================================

UKokoroStreamingManager::UKokoroStreamingManager()
    : bIsInitialized(false)
    , TotalChunksProcessed(0)
    , TotalRetryAttempts(0)
    , AverageProcessingTime(0.0)
{
    // Tasks System 초기화 (가이드라인 준수)
    // Pipes는 생성자에서 초기화됨
}

bool UKokoroStreamingManager::Initialize(UKokoro* InOwner, const FKokoroStreamingConfig& InConfig)
{
    if (bIsInitialized)
    {
        UE_LOG(LogKokoroStreaming, Warning, TEXT("StreamingManager already initialized"));
        return true;
    }
    
    if (!InOwner || !IsValid(InOwner))
    {
        UE_LOG(LogKokoroStreaming, Error, TEXT("Invalid owner provided to StreamingManager"));
        return false;
    }
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Initializing KokoroStreamingManager..."));
    
    // 소유자 설정 (WeakPtr로 안전성 보장)
    OwnerRef = InOwner;
    Config = InConfig;
    
    // 오디오 버퍼 초기화
    AudioBuffer = MakeUnique<FKokoroAudioBuffer>();
    AudioBuffer->Initialize(Config.MaxBufferSize);
    
    // 활성 세션 컨테이너 초기화
    ActiveSessions.Empty();
    
    // 성능 카운터 초기화
    TotalChunksProcessed = 0;
    TotalRetryAttempts = 0;
    AverageProcessingTime = 0.0;
    
    // 정리 타이머 설정 (5초마다 세션 정리)
    if (UWorld* World = InOwner->GetWorld())
    {
        World->GetTimerManager().SetTimer(
            CleanupTimerHandle,
            FTimerDelegate::CreateUObject(this, &UKokoroStreamingManager::LogPerformanceStats),
            5.0f,
            true // 반복
        );
    }
    
    bIsInitialized = true;
    UE_LOG(LogKokoroStreaming, Log, TEXT("✅ KokoroStreamingManager initialized successfully"));
    return true;
}

void UKokoroStreamingManager::Shutdown()
{
    if (!bIsInitialized)
    {
        return;
    }
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Shutting down KokoroStreamingManager..."));
    
    // 모든 활성 스트리밍 취소
    CancelAllStreaming();
    
    // 타이머 정리
    if (UKokoro* Owner = OwnerRef.Get())
    {
        if (UWorld* World = Owner->GetWorld())
        {
            World->GetTimerManager().ClearTimer(CleanupTimerHandle);
        }
    }
    
    // 버퍼 정리
    if (AudioBuffer.IsValid())
    {
        AudioBuffer->Reset();
        AudioBuffer.Reset();
    }
    
    // 세션 정리
    {
        FScopeLock Lock(&SessionsCriticalSection);
        ActiveSessions.Empty();
    }
    
    bIsInitialized = false;
    UE_LOG(LogKokoroStreaming, Log, TEXT("✅ KokoroStreamingManager shutdown completed"));
}

FGuid UKokoroStreamingManager::StartStreaming(const FString& Text, const FString& Voice, float Speed)
{
    if (!bIsInitialized)
    {
        UE_LOG(LogKokoroStreaming, Error, TEXT("StreamingManager not initialized"));
        return FGuid();
    }
    
    if (Text.IsEmpty())
    {
        UE_LOG(LogKokoroStreaming, Error, TEXT("Empty text provided for streaming"));
        return FGuid();
    }
    
    UKokoro* Owner = OwnerRef.Get();
    if (!Owner)
    {
        UE_LOG(LogKokoroStreaming, Error, TEXT("Owner reference is invalid"));
        return FGuid();
    }
    
    // 새 스트리밍 세션 생성
    TUniquePtr<FKokoroStreamingSession> NewSession = MakeUnique<FKokoroStreamingSession>();
    NewSession->OriginalText = Text;
    NewSession->VoiceName = Voice;
    NewSession->Speed = Speed;
    NewSession->SessionStartTime = FPlatformTime::Seconds();
    
    FGuid SessionId = NewSession->SessionId;
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Starting streaming session %s: text='%s', voice='%s', speed=%.2f"), 
           *SessionId.ToString(), *Text.Left(50), *Voice, Speed);
    
    // 세션 등록
    {
        FScopeLock Lock(&SessionsCriticalSection);
        ActiveSessions.Add(SessionId, MoveTemp(NewSession));
    }
    
    // 상태 전환
    FKokoroStreamingSession* Session = FindSession(SessionId);
    if (!Session)
    {
        UE_LOG(LogKokoroStreaming, Error, TEXT("Failed to find session after creation"));
        return FGuid();
    }
    
    TransitionState(*Session, EKokoroStreamingState::Preprocessing);
    
    // 비동기 전처리 시작 (UE5.5 Tasks System 사용)
    TTask<bool> PreprocessTask = PreprocessTextAsync(*Session);
    
    // 전처리 완료 후 처리 시작하는 연결 태스크
    TWeakObjectPtr<UKokoroStreamingManager> WeakThis = this;
    TTask<void> ProcessingTask = Launch(UE_SOURCE_LOCATION, [WeakThis, SessionId]()
    {
        if (UKokoroStreamingManager* Manager = WeakThis.Get())
        {
            if (FKokoroStreamingSession* SessionPtr = Manager->FindSession(SessionId))
            {
                Manager->ProcessChunksAsync(*SessionPtr);
            }
        }
    }, ETaskPriority::Normal, PreprocessTask); // Prerequisites 사용
    
    // 활성 태스크 추가
    Session->ActiveTasks.Add(MoveTemp(ProcessingTask));
    
    return SessionId;
}

bool UKokoroStreamingManager::CancelStreaming(const FGuid& SessionId)
{
    FKokoroStreamingSession* Session = FindSession(SessionId);
    if (!Session)
    {
        UE_LOG(LogKokoroStreaming, Warning, TEXT("Session %s not found for cancellation"), *SessionId.ToString());
        return false;
    }
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Cancelling streaming session %s"), *SessionId.ToString());
    
    // 취소 플래그 설정
    Session->bCancellationRequested = true;
    
    // 상태 전환
    TransitionState(*Session, EKokoroStreamingState::Cancelling);
    
    // 세션 정리는 태스크들이 완료되면 자동으로 처리됨
    return true;
}

void UKokoroStreamingManager::CancelAllStreaming()
{
    UE_LOG(LogKokoroStreaming, Log, TEXT("Cancelling all streaming sessions"));
    
    TArray<FGuid> SessionIds;
    {
        FScopeLock Lock(&SessionsCriticalSection);
        ActiveSessions.GetKeys(SessionIds);
    }
    
    for (const FGuid& SessionId : SessionIds)
    {
        CancelStreaming(SessionId);
    }
}

EKokoroStreamingState UKokoroStreamingManager::GetStreamingState(const FGuid& SessionId) const
{
    if (const FKokoroStreamingSession* Session = FindSession(SessionId))
    {
        return Session->State;
    }
    return EKokoroStreamingState::Error;
}

TArray<FGuid> UKokoroStreamingManager::GetActiveSessionIds() const
{
    FScopeLock Lock(&SessionsCriticalSection);
    
    TArray<FGuid> SessionIds;
    ActiveSessions.GetKeys(SessionIds);
    return SessionIds;
}

void UKokoroStreamingManager::UpdateConfig(const FKokoroStreamingConfig& NewConfig)
{
    UE_LOG(LogKokoroStreaming, Log, TEXT("Updating streaming configuration"));
    
    Config = NewConfig;
    
    // 버퍼 크기 조정
    if (AudioBuffer.IsValid())
    {
        AudioBuffer->AdjustBufferSize(Config.MaxBufferSize);
    }
}

float UKokoroStreamingManager::GetBufferFillPercent() const
{
    if (AudioBuffer.IsValid())
    {
        return AudioBuffer->GetBufferFillPercent();
    }
    return 0.0f;
}

int32 UKokoroStreamingManager::GetQueuedChunkCount() const
{
    FScopeLock Lock(&QueueCriticalSection);
    return ChunkProcessingQueue.Num();
}

// =============================================================================
// Protected 메서드들 (비동기 처리 핵심)
// =============================================================================

TTask<bool> UKokoroStreamingManager::PreprocessTextAsync(FKokoroStreamingSession& Session)
{
    TWeakObjectPtr<UKokoroStreamingManager> WeakThis = this;
    FGuid SessionId = Session.SessionId;
    FString TextCopy = Session.OriginalText;
    
    return Launch(UE_SOURCE_LOCATION, [WeakThis, SessionId, TextCopy]() -> bool
    {
        UKokoroStreamingManager* Manager = WeakThis.Get();
        if (!Manager)
        {
            return false;
        }
        
        FKokoroStreamingSession* SessionPtr = Manager->FindSession(SessionId);
        if (!SessionPtr || SessionPtr->bCancellationRequested.load())
        {
            return false;
        }
        
        UE_LOG(LogKokoroStreaming, Log, TEXT("Preprocessing text for session %s"), *SessionId.ToString());
        
        // 텍스트를 청크로 분할
        TArray<FString> ChunkTexts = Manager->SplitTextIntoChunks(TextCopy);
        
        // 청크 객체 생성
        SessionPtr->TextChunks.Empty();
        SessionPtr->TotalChunks = ChunkTexts.Num();
        SessionPtr->ProcessedChunks = 0;
        
        for (int32 i = 0; i < ChunkTexts.Num(); ++i)
        {
            FKokoroTextChunk NewChunk;
            NewChunk.ChunkIndex = i;
            NewChunk.Text = ChunkTexts[i];
            NewChunk.Priority = Manager->CalculateChunkPriority(i, ChunkTexts.Num());
            NewChunk.ProcessingState = EChunkProcessingState::Queued;
            
            SessionPtr->TextChunks.Add(NewChunk);
        }
        
        UE_LOG(LogKokoroStreaming, Log, TEXT("✅ Preprocessing completed: %d chunks created"), ChunkTexts.Num());
        
        // 전처리 완료 이벤트 트리거
        SessionPtr->PreprocessingCompleteEvent.Trigger();
        
        return true;
        
    }, ETaskPriority::Normal);
}

void UKokoroStreamingManager::ProcessChunksAsync(FKokoroStreamingSession& Session)
{
    if (Session.bCancellationRequested.load())
    {
        return;
    }
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Starting chunk processing for session %s"), *Session.SessionId.ToString());
    
    TransitionState(Session, EKokoroStreamingState::Processing);
    
    // 오디오 재생 시작
    StartAudioPlayback(Session);
    
    TWeakObjectPtr<UKokoroStreamingManager> WeakThis = this;
    FString VoiceCopy = Session.VoiceName;
    float SpeedCopy = Session.Speed;
    
    // 동시 처리할 청크 수 제한
    int32 MaxConcurrent = Config.MaxConcurrentChunks;
    int32 ActiveChunkTasks = 0;
    
    // 청크를 병렬로 처리 (제한된 동시성)
    for (int32 i = 0; i < Session.TextChunks.Num() && !Session.bCancellationRequested.load(); ++i)
    {
        // 동시 처리 제한 확인
        while (ActiveChunkTasks >= MaxConcurrent && !Session.bCancellationRequested.load())
        {
            FPlatformProcess::Sleep(0.01f); // 짧은 대기
        }
        
        if (Session.bCancellationRequested.load())
        {
            break;
        }
        
        // 개별 청크 처리 태스크 시작
        TTask<bool> ChunkTask = ProcessSingleChunkAsync(WeakThis, Session.TextChunks[i], VoiceCopy, SpeedCopy);
        
        // 완료 콜백 설정
        TTask<void> CompletionTask = Launch(UE_SOURCE_LOCATION, [WeakThis, SessionId = Session.SessionId, ChunkIndex = i]()
        {
            if (UKokoroStreamingManager* Manager = WeakThis.Get())
            {
                if (FKokoroStreamingSession* SessionPtr = Manager->FindSession(SessionId))
                {
                    int32 Completed = SessionPtr->ProcessedChunks.fetch_add(1) + 1;
                    
                    // 진행률 브로드캐스트
                    float Progress = static_cast<float>(Completed) / static_cast<float>(SessionPtr->TotalChunks);
                    AsyncTask(ENamedThreads::GameThread, [Manager, Completed, Total = SessionPtr->TotalChunks, Progress]()
                    {
                        Manager->OnStreamingProgress.Broadcast(Completed, Total, Progress);
                    });
                    
                    // 모든 청크 완료 확인
                    if (Completed >= SessionPtr->TotalChunks)
                    {
                        SessionPtr->AllChunksProcessedEvent.Trigger();
                    }
                }
            }
        }, ETaskPriority::Normal, ChunkTask);
        
        Session.ActiveTasks.Add(MoveTemp(CompletionTask));
        ActiveChunkTasks++;
    }
    
    // 모든 청크 완료 대기
    TTask<void> FinalTask = Launch(UE_SOURCE_LOCATION, [WeakThis, SessionId = Session.SessionId]()
    {
        if (UKokoroStreamingManager* Manager = WeakThis.Get())
        {
            if (FKokoroStreamingSession* SessionPtr = Manager->FindSession(SessionId))
            {
                SessionPtr->SessionEndTime = FPlatformTime::Seconds();
                
                // 최종 상태 전환
                if (SessionPtr->bCancellationRequested.load())
                {
                    Manager->TransitionState(*SessionPtr, EKokoroStreamingState::Idle);
                }
                else
                {
                    Manager->TransitionState(*SessionPtr, EKokoroStreamingState::Playing);
                }
                
                // 완료 이벤트 브로드캐스트
                AsyncTask(ENamedThreads::GameThread, [Manager, bSuccess = !SessionPtr->bCancellationRequested.load()]()
                {
                    Manager->OnStreamingComplete.Broadcast(bSuccess);
                });
                
                UE_LOG(LogKokoroStreaming, Log, TEXT("✅ All chunks processed for session %s"), *SessionId.ToString());
                
                // 세션 정리 (약간의 지연 후)
                FTimerHandle DelayHandle;
                if (UKokoro* Owner = Manager->OwnerRef.Get())
                {
                    if (UWorld* World = Owner->GetWorld())
                    {
                        World->GetTimerManager().SetTimer(DelayHandle, [Manager, SessionId]()
                        {
                            Manager->RemoveSession(SessionId);
                        }, 2.0f, false);
                    }
                }
            }
        }
    }, ETaskPriority::Normal, Session.AllChunksProcessedEvent);
    
    Session.ActiveTasks.Add(MoveTemp(FinalTask));
}

TTask<bool> UKokoroStreamingManager::ProcessSingleChunkAsync(
    TWeakObjectPtr<UKokoroStreamingManager> WeakThis,
    FKokoroTextChunk& Chunk,
    const FString& VoiceName,
    float Speed)
{
    return Launch(UE_SOURCE_LOCATION, [WeakThis, &Chunk, VoiceName, Speed]() -> bool
    {
        UKokoroStreamingManager* Manager = WeakThis.Get();
        if (!Manager)
        {
            return false;
        }
        
        UKokoro* Owner = Manager->OwnerRef.Get();
        if (!Owner)
        {
            UE_LOG(LogKokoroStreaming, Error, TEXT("Owner reference is invalid in chunk processing"));
            return false;
        }
        
        Chunk.ProcessingStartTime = FPlatformTime::Seconds();
        Chunk.ProcessingState = EChunkProcessingState::Processing;
        
        UE_LOG(LogKokoroStreaming, VeryVerbose, TEXT("Processing chunk %d: '%s'"), 
               Chunk.ChunkIndex, *Chunk.Text.Left(30));
        
        // 실제 TTS 처리 (동기적 Create 사용)
        FKokoroAudioResult Result = Owner->Create(Chunk.Text, VoiceName, Speed);
        
        Chunk.ProcessingEndTime = FPlatformTime::Seconds();
        
        if (Result.bSuccess && Result.AudioSamples.Num() > 0)
        {
            Chunk.AudioSamples = Result.AudioSamples;
            Chunk.SampleRate = Result.SampleRate;
            Chunk.ProcessingState = EChunkProcessingState::Completed;
            
            // 오디오 버퍼에 추가
            if (Manager->AudioBuffer.IsValid())
            {
                Manager->AudioBuffer->EnqueueAudio(Chunk.AudioSamples, Chunk.ChunkIndex);
                
                // 청크 처리 완료 이벤트 (메인 스레드에서)
                AsyncTask(ENamedThreads::GameThread, [Manager, ChunkIndex = Chunk.ChunkIndex, AudioData = Chunk.AudioSamples]()
                {
                    Manager->OnChunkProcessed.Broadcast(ChunkIndex, AudioData);
                });
            }
            
            // 성능 통계 업데이트
            double ProcessingTime = Chunk.ProcessingEndTime - Chunk.ProcessingStartTime;
            Manager->TotalChunksProcessed.fetch_add(1);
            
            // 이동 평균 계산
            double CurrentAvg = Manager->AverageProcessingTime.load();
            double NewAvg = (CurrentAvg + ProcessingTime) / 2.0;
            Manager->AverageProcessingTime = NewAvg;
            
            UE_LOG(LogKokoroStreaming, VeryVerbose, TEXT("✅ Chunk %d completed in %.2fms"), 
                   Chunk.ChunkIndex, ProcessingTime * 1000.0);
            
            return true;
        }
        else
        {
            Chunk.ProcessingState = EChunkProcessingState::Failed;
            
            UE_LOG(LogKokoroStreaming, Warning, TEXT("❌ Chunk %d failed: %s"), 
                   Chunk.ChunkIndex, *Result.ErrorMessage);
            
            // 에러 이벤트 브로드캐스트 (메인 스레드에서)
            AsyncTask(ENamedThreads::GameThread, [Manager, ChunkIndex = Chunk.ChunkIndex, ErrorMsg = Result.ErrorMessage]()
            {
                Manager->OnStreamingError.Broadcast(ChunkIndex, ErrorMsg);
            });
            
            return false;
        }
        
    }, ETaskPriority::Normal);
}

void UKokoroStreamingManager::StartAudioPlayback(FKokoroStreamingSession& Session)
{
    UKokoro* Owner = OwnerRef.Get();
    if (!Owner)
    {
        return;
    }
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Starting audio playback for session %s"), *Session.SessionId.ToString());
    
    TransitionState(Session, EKokoroStreamingState::Buffering);
    
    // 별도 태스크로 오디오 버퍼 모니터링
    TWeakObjectPtr<UKokoroStreamingManager> WeakThis = this;
    FGuid SessionId = Session.SessionId;
    
    TTask<void> AudioMonitorTask = Launch(UE_SOURCE_LOCATION, [WeakThis, SessionId]()
    {
        UKokoroStreamingManager* Manager = WeakThis.Get();
        if (!Manager)
        {
            return;
        }
        
        FKokoroStreamingSession* SessionPtr = Manager->FindSession(SessionId);
        if (!SessionPtr)
        {
            return;
        }
        
        // 버퍼링 대기
        while (!SessionPtr->bCancellationRequested.load() && 
               Manager->AudioBuffer.IsValid() &&
               Manager->AudioBuffer->GetBufferFillPercent() < Manager->Config.BufferThresholdPercent)
        {
            FPlatformProcess::Sleep(0.1f);
        }
        
        if (!SessionPtr->bCancellationRequested.load())
        {
            Manager->TransitionState(*SessionPtr, EKokoroStreamingState::Playing);
            SessionPtr->FirstAudioTime = FPlatformTime::Seconds();
            
            UE_LOG(LogKokoroStreaming, Log, TEXT("✅ Audio playback started for session %s"), *SessionId.ToString());
        }
        
    }, ETaskPriority::BackgroundNormal);
    
    Session.ActiveTasks.Add(MoveTemp(AudioMonitorTask));
}

void UKokoroStreamingManager::UpdateAudioBuffer()
{
    // 이 메서드는 AudioPlayer에서 주기적으로 호출되어 버퍼에서 오디오 데이터를 가져옴
    // 실제 구현은 KokoroAudioPlayer와의 통합에서 처리
}

void UKokoroStreamingManager::TransitionState(FKokoroStreamingSession& Session, EKokoroStreamingState NewState)
{
    EKokoroStreamingState OldState = Session.State;
    Session.State = NewState;
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Session %s state: %s -> %s"), 
           *Session.SessionId.ToString(),
           *UEnum::GetValueAsString(OldState),
           *UEnum::GetValueAsString(NewState));
    
    // 상태 변경 이벤트 브로드캐스트 (메인 스레드에서)
    TWeakObjectPtr<UKokoroStreamingManager> WeakThis = this;
    AsyncTask(ENamedThreads::GameThread, [WeakThis, OldState, NewState]()
    {
        if (UKokoroStreamingManager* Manager = WeakThis.Get())
        {
            Manager->OnStreamingStateChanged.Broadcast(OldState, NewState);
        }
    });
}

void UKokoroStreamingManager::HandleChunkError(FKokoroStreamingSession& Session, int32 ChunkIndex, const FString& ErrorMessage)
{
    UE_LOG(LogKokoroStreaming, Warning, TEXT("Chunk %d error in session %s: %s"), 
           ChunkIndex, *Session.SessionId.ToString(), *ErrorMessage);
    
    if (ChunkIndex >= 0 && ChunkIndex < Session.TextChunks.Num())
    {
        FKokoroTextChunk& Chunk = Session.TextChunks[ChunkIndex];
        
        if (Chunk.RetryCount < Config.MaxRetryAttempts)
        {
            RetryChunk(Session, ChunkIndex);
        }
        else
        {
            Chunk.ProcessingState = EChunkProcessingState::Failed;
            UE_LOG(LogKokoroStreaming, Error, TEXT("Chunk %d failed permanently after %d retries"), 
                   ChunkIndex, Chunk.RetryCount);
        }
    }
}

void UKokoroStreamingManager::RetryChunk(FKokoroStreamingSession& Session, int32 ChunkIndex)
{
    if (ChunkIndex >= 0 && ChunkIndex < Session.TextChunks.Num())
    {
        FKokoroTextChunk& Chunk = Session.TextChunks[ChunkIndex];
        Chunk.RetryCount++;
        Chunk.ProcessingState = EChunkProcessingState::Queued;
        
        TotalRetryAttempts.fetch_add(1);
        
        UE_LOG(LogKokoroStreaming, Log, TEXT("Retrying chunk %d (attempt %d/%d)"), 
               ChunkIndex, Chunk.RetryCount, Config.MaxRetryAttempts);
        
        // 재시도 태스크 시작 (약간의 지연 후)
        TWeakObjectPtr<UKokoroStreamingManager> WeakThis = this;
        FString VoiceCopy = Session.VoiceName;
        float SpeedCopy = Session.Speed;
        
        TTask<void> RetryTask = Launch(UE_SOURCE_LOCATION, [WeakThis, &Chunk, VoiceCopy, SpeedCopy]()
        {
            FPlatformProcess::Sleep(1.0f); // 1초 지연
            
            if (UKokoroStreamingManager* Manager = WeakThis.Get())
            {
                Manager->ProcessSingleChunkAsync(WeakThis, Chunk, VoiceCopy, SpeedCopy);
            }
        }, ETaskPriority::BackgroundNormal);
        
        Session.ActiveTasks.Add(MoveTemp(RetryTask));
    }
}

FKokoroStreamingSession* UKokoroStreamingManager::FindSession(const FGuid& SessionId)
{
    FScopeLock Lock(&SessionsCriticalSection);
    
    if (TUniquePtr<FKokoroStreamingSession>* SessionPtr = ActiveSessions.Find(SessionId))
    {
        return SessionPtr->Get();
    }
    return nullptr;
}

void UKokoroStreamingManager::RemoveSession(const FGuid& SessionId)
{
    UE_LOG(LogKokoroStreaming, Log, TEXT("Removing session %s"), *SessionId.ToString());
    
    FScopeLock Lock(&SessionsCriticalSection);
    
    if (TUniquePtr<FKokoroStreamingSession>* SessionPtr = ActiveSessions.Find(SessionId))
    {
        CleanupSession(**SessionPtr);
        ActiveSessions.Remove(SessionId);
    }
}

void UKokoroStreamingManager::CleanupSession(FKokoroStreamingSession& Session)
{
    UE_LOG(LogKokoroStreaming, VeryVerbose, TEXT("Cleaning up session %s"), *Session.SessionId.ToString());
    
    // 취소 플래그 설정
    Session.bCancellationRequested = true;
    
    // 모든 활성 태스크 완료 대기 (Oversubscription으로 안전)
    for (auto& Task : Session.ActiveTasks)
    {
        if (Task.IsValid())
        {
            Task.Wait(); // UE5.5에서는 Oversubscription으로 안전
        }
    }
    
    Session.ActiveTasks.Empty();
}

TArray<FString> UKokoroStreamingManager::SplitTextIntoChunks(const FString& Text) const
{
    TArray<FString> Chunks;
    
    if (Text.IsEmpty())
    {
        return Chunks;
    }
    
    // 구두점 기반 분할 (Python 구현과 유사)
    const int32 MaxChunkLength = 200; // 적절한 청크 크기
    
    TArray<FString> Sentences;
    Text.ParseIntoArray(Sentences, TEXT("."), false);
    
    FString CurrentChunk;
    
    for (const FString& Sentence : Sentences)
    {
        FString CleanSentence = UKokoro::TrimWhitespace(Sentence);
        if (CleanSentence.IsEmpty())
        {
            continue;
        }
        
        // 현재 청크에 추가할 수 있는지 확인
        if (CurrentChunk.Len() + CleanSentence.Len() + 1 <= MaxChunkLength)
        {
            if (!CurrentChunk.IsEmpty())
            {
                CurrentChunk += TEXT(". ");
            }
            CurrentChunk += CleanSentence;
        }
        else
        {
            // 현재 청크 완료
            if (!CurrentChunk.IsEmpty())
            {
                Chunks.Add(CurrentChunk + TEXT("."));
                CurrentChunk.Empty();
            }
            
            // 새 청크 시작
            CurrentChunk = CleanSentence;
        }
    }
    
    // 마지막 청크 추가
    if (!CurrentChunk.IsEmpty())
    {
        Chunks.Add(CurrentChunk + TEXT("."));
    }
    
    // 빈 청크가 생성된 경우 전체 텍스트를 단일 청크로 처리
    if (Chunks.Num() == 0)
    {
        Chunks.Add(Text);
    }
    
    return Chunks;
}

int32 UKokoroStreamingManager::CalculateChunkPriority(int32 ChunkIndex, int32 TotalChunks) const
{
    // 초기 청크들에 높은 우선순위 (빠른 재생 시작)
    if (ChunkIndex < 3)
    {
        return 100 - ChunkIndex * 10; // 100, 90, 80
    }
    
    // 나머지 청크들은 순서대로
    return 50 - ChunkIndex;
}

void UKokoroStreamingManager::LogSessionState(const FKokoroStreamingSession& Session, const FString& Context) const
{
    UE_LOG(LogKokoroStreaming, VeryVerbose, TEXT("[%s] Session %s: State=%s, Chunks=%d/%d, Cancelled=%s"), 
           *Context,
           *Session.SessionId.ToString(),
           *UEnum::GetValueAsString(Session.State),
           Session.ProcessedChunks.load(),
           Session.TotalChunks,
           Session.bCancellationRequested.load() ? TEXT("Yes") : TEXT("No"));
}

void UKokoroStreamingManager::LogPerformanceStats() const
{
    if (!bIsInitialized)
    {
        return;
    }
    
    UE_LOG(LogKokoroStreaming, Log, TEXT("Performance Stats - Sessions: %d, Chunks: %d, Retries: %d, AvgTime: %.2fms, Buffer: %.1f%%"),
           GetActiveSessionCount(),
           TotalChunksProcessed.load(),
           TotalRetryAttempts.load(),
           AverageProcessingTime.load() * 1000.0,
           GetBufferFillPercent() * 100.0f);
}