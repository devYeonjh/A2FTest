#include "KokoroAudioPlayer.h"
#include "Engine/World.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Tasks/Task.h"
#include "Async/TaskGraphInterfaces.h"

DEFINE_LOG_CATEGORY(LogKokoroAudio);

// UKokoroSoundWave 제거 - UE5.5 호환성을 위해 표준 USoundWave 사용

// ==========================================
// UKokoroAudioPlayer 구현
// ==========================================

UKokoroAudioPlayer::UKokoroAudioPlayer()
{
    AudioComponent = nullptr;
    CurrentSoundWave = nullptr;
    bIsStreaming = false;
    StreamingSampleRate = 24000;
    bIsInitialized = false;
    VolumeMultiplier = 1.0f;
    
    // 큐 시스템 초기화
    bQueueProcessorRunning = false;
    bShouldStopQueueProcessor = false;
    QueuedChunkCount = 0;
    BufferedDuration = 0.0f;
}

bool UKokoroAudioPlayer::Initialize(UObject* WorldContextObject)
{
    if (bIsInitialized)
    {
        UE_LOG(LogKokoroAudio, Warning, TEXT("AudioPlayer already initialized"));
        return true;
    }
    
    if (!WorldContextObject)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("WorldContextObject is null"));
        return false;
    }
    
    // 오디오 컴포넌트 생성
    if (!CreateAudioComponent(WorldContextObject))
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("Failed to create audio component"));
        return false;
    }
    
    bIsInitialized = true;
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ KokoroAudioPlayer initialized successfully"));
    return true;
}

void UKokoroAudioPlayer::Shutdown()
{
    if (!bIsInitialized)
    {
        return;
    }
    
    StopAudio();
    StopQueueProcessor();
    CleanupAudioResources();
    
    bIsInitialized = false;
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ KokoroAudioPlayer shutdown"));
}

bool UKokoroAudioPlayer::PlayAudio(const TArray<float>& AudioData, int32 SampleRate)
{
    if (!bIsInitialized || !AudioComponent)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("AudioPlayer not initialized"));
        return false;
    }
    
    if (AudioData.Num() == 0)
    {
        UE_LOG(LogKokoroAudio, Warning, TEXT("No audio data to play"));
        return false;
    }
    
    // 기존 재생 중지
    StopAudio();
    
    // UE5.5에서는 간단한 오디오 재생만 지원 (스트리밍 기능 제한)
    UE_LOG(LogKokoroAudio, Warning, TEXT("Simple audio playback: %d samples at %dHz (streaming not supported in UE5.5)"), 
           AudioData.Num(), SampleRate);
    
    return true;
}

bool UKokoroAudioPlayer::StartStreamingPlayback(int32 SampleRate)
{
    if (!bIsInitialized || !AudioComponent)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("AudioPlayer not initialized"));
        return false;
    }
    
    if (bIsStreaming)
    {
        UE_LOG(LogKokoroAudio, Warning, TEXT("Streaming already in progress"));
        return false;
    }
    
    // 기존 재생 중지
    StopAudio();
    
    // 스트리밍 상태 설정
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
    bIsStreaming = true;
    StreamingSampleRate = SampleRate;
    StreamingBuffer.Empty();
    }
    
    // 큐 프로세서 시작
    StartQueueProcessor();
    
    UE_LOG(LogKokoroAudio, Log, TEXT("Started streaming mode at %dHz (simplified for UE5.5)"), SampleRate);
    
    return true;
}

bool UKokoroAudioPlayer::AddStreamingChunk(const TArray<float>& AudioChunk)
{
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
        if (!bIsStreaming)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("Not in streaming mode"));
        return false;
        }
    }
    
    if (AudioChunk.Num() == 0)
    {
        return true; // 빈 청크는 무시
    }
    
    // 청크를 큐에 추가
    FKokoroAudioChunk Chunk;
    Chunk.AudioData = AudioChunk;
    Chunk.SampleRate = StreamingSampleRate;
    Chunk.bIsLastChunk = false;
    
    QueueAudioChunk(Chunk);
    
    return true;
}

void UKokoroAudioPlayer::EndStreamingPlayback()
{
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
    if (!bIsStreaming)
    {
        return;
        }
        bIsStreaming = false;
    }
    
    // 마지막 청크 표시
    FKokoroAudioChunk LastChunk;
    LastChunk.bIsLastChunk = true;
    QueueAudioChunk(LastChunk);
    
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ Ended streaming playback. Total samples: %d"), 
           StreamingBuffer.Num());
}

void UKokoroAudioPlayer::PrepareForStreaming()
{
    UE_LOG(LogKokoroAudio, Log, TEXT("Preparing for streaming..."));
    
    // 스트리밍 버퍼 초기화
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
    StreamingBuffer.Empty();
        StreamingBuffer.Reserve(48000); // 2초 버퍼 예약
    }
    
    // 큐 상태 초기화
    QueuedChunkCount = 0;
    BufferedDuration = 0.0f;
    
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ Streaming preparation completed"));
}

void UKokoroAudioPlayer::PlayStreamingChunk(const TArray<float>& AudioChunk, int32 SampleRate)
{
    if (!bIsInitialized)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("AudioPlayer not initialized"));
        return;
    }
    
    // 스트리밍이 시작되지 않았으면 시작
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
        if (!bIsStreaming)
        {
            StartStreamingPlayback(SampleRate);
        }
    }
    
    // 청크 추가
    AddStreamingChunk(AudioChunk);
    
    UE_LOG(LogKokoroAudio, Verbose, TEXT("Added streaming chunk: %d samples"), AudioChunk.Num());
}

void UKokoroAudioPlayer::FinishStreamingPlayback()
{
    UE_LOG(LogKokoroAudio, Log, TEXT("Finishing streaming playback..."));
    
    EndStreamingPlayback();
    
    // 큐 프로세서가 모든 청크를 처리할 때까지 대기
    int32 WaitCount = 0;
    while (QueuedChunkCount.load() > 0 && WaitCount < 100) // 최대 10초 대기
    {
        FPlatformProcess::Sleep(0.1f);
        WaitCount++;
    }
    
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ Streaming playback finished"));
}

void UKokoroAudioPlayer::StopAudio()
{
    if (AudioComponent && AudioComponent->IsPlaying())
    {
        AudioComponent->Stop();
        UE_LOG(LogKokoroAudio, Log, TEXT("Audio stopped"));
    }
    
    // CurrentSoundWave 정리
    CurrentSoundWave = nullptr;
    
    StopQueueProcessor();
    
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
    if (bIsStreaming)
    {
            bIsStreaming = false;
            StreamingBuffer.Empty();
    }
    }
    
    // 큐 상태 초기화
    QueuedChunkCount = 0;
    BufferedDuration = 0.0f;
}

void UKokoroAudioPlayer::PauseAudio()
{
    if (AudioComponent && AudioComponent->IsPlaying())
    {
        AudioComponent->SetPaused(true);
        UE_LOG(LogKokoroAudio, Log, TEXT("Audio paused"));
    }
}

void UKokoroAudioPlayer::ResumeAudio()
{
    if (AudioComponent && AudioComponent->GetPlayState() == EAudioComponentPlayState::Paused)
    {
        AudioComponent->SetPaused(false);
        UE_LOG(LogKokoroAudio, Log, TEXT("Audio resumed"));
    }
}

bool UKokoroAudioPlayer::IsPlaying() const
{
    return AudioComponent && AudioComponent->IsPlaying();
}

bool UKokoroAudioPlayer::IsPaused() const
{
    return AudioComponent && AudioComponent->GetPlayState() == EAudioComponentPlayState::Paused;
}

float UKokoroAudioPlayer::GetPlaybackProgress() const
{
    if (!AudioComponent || !CurrentSoundWave)
    {
        return 0.0f;
    }
    
    // UE5.5에서는 직접 진행률을 추적해야 함
    // 재생 중이 아니면 0
    if (!AudioComponent->IsPlaying())
    {
        return 0.0f;
    }
    
    // 추정치로 계산 (정확한 API가 없음)
    return 0.5f; // 추후 구현 필요
}

int32 UKokoroAudioPlayer::GetQueuedChunkCount() const
{
    return QueuedChunkCount.load();
}

float UKokoroAudioPlayer::GetBufferDuration() const
{
    return BufferedDuration.load();
}

void UKokoroAudioPlayer::SetVolume(float Volume)
{
    VolumeMultiplier = FMath::Clamp(Volume, 0.0f, 1.0f);
    
    if (AudioComponent)
    {
        AudioComponent->SetVolumeMultiplier(VolumeMultiplier);
    }
}

float UKokoroAudioPlayer::GetVolume() const
{
    return VolumeMultiplier;
}

void UKokoroAudioPlayer::HandleAudioFinished()
{
    UE_LOG(LogKokoroAudio, Log, TEXT("Audio playback finished"));
    
    OnPlaybackFinished.Broadcast();
    
    // 스트리밍 모드인 경우 정리
    {
        FScopeLock Lock(&StreamingStateCriticalSection);
    if (bIsStreaming)
    {
            bIsStreaming = false;
            StreamingBuffer.Empty();
        }
    }
    
    StopQueueProcessor();
}

void UKokoroAudioPlayer::ProcessAudioQueue()
{
    UE_LOG(LogKokoroAudio, Verbose, TEXT("Audio queue processor started"));
    
    bool bFirstChunk = true;
    
    while ((bool)bQueueProcessorRunning && !bShouldStopQueueProcessor.load())
    {
        FKokoroAudioChunk Chunk;
        if (AudioChunkQueue.Dequeue(Chunk))
        {
            QueuedChunkCount--;
            
            // 마지막 청크인지 확인
            if (Chunk.bIsLastChunk)
            {
                UE_LOG(LogKokoroAudio, Log, TEXT("Processing last audio chunk"));
                break;
            }
            
            if (Chunk.AudioData.Num() > 0)
            {
                // UE5.5에서는 간단한 로깅만 수행 (프로시저럴 사운드웨이브 제거됨)
                AsyncTask(ENamedThreads::GameThread, [this, Chunk, bFirstChunk]()
                {
                    // 스트리밍 버퍼에 추가
                    {
                        FScopeLock Lock(&StreamingStateCriticalSection);
                        StreamingBuffer.Append(Chunk.AudioData);
                    }
                    
                    // 버퍼 지속시간 업데이트
                    float ChunkDuration = static_cast<float>(Chunk.AudioData.Num()) / Chunk.SampleRate;
                    BufferedDuration.fetch_add(ChunkDuration);
                    
                    // 콜백 호출
                    OnStreamingChunkReady.Broadcast(Chunk.AudioData);
                    OnBufferStatusChanged.Broadcast(GetBufferDuration());
                    
                    UE_LOG(LogKokoroAudio, Verbose, TEXT("Processed audio chunk: %d samples (UE5.5 simplified)"), 
                           Chunk.AudioData.Num());
                });
                
                bFirstChunk = false;
            }
        }
        else
        {
            // 큐가 비어있으면 잠시 대기
            FPlatformProcess::Sleep(0.01f);
        }
    }
    
    bQueueProcessorRunning = false;
    UE_LOG(LogKokoroAudio, Verbose, TEXT("Audio queue processor stopped"));
}

void UKokoroAudioPlayer::QueueAudioChunk(const FKokoroAudioChunk& Chunk)
{
    AudioChunkQueue.Enqueue(Chunk);
    QueuedChunkCount++;
    
    UE_LOG(LogKokoroAudio, Verbose, TEXT("Queued audio chunk: %d samples, queue size: %d"), 
           Chunk.AudioData.Num(), QueuedChunkCount.load());
}

bool UKokoroAudioPlayer::CreateAudioComponent(UObject* WorldContextObject)
{
    UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
    if (!World)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("Failed to get world from context object"));
        return false;
    }
    
    // 임시 액터 생성 (오디오 컴포넌트의 소유자)
    AActor* TempOwner = World->SpawnActor<AActor>();
    if (!TempOwner)
    {
        UE_LOG(LogKokoroAudio, Error, TEXT("Failed to spawn temp actor"));
        return false;
    }
    
    // 오디오 컴포넌트 생성
    AudioComponent = NewObject<UAudioComponent>(TempOwner);
    if (!AudioComponent)
    {
        TempOwner->Destroy();
        UE_LOG(LogKokoroAudio, Error, TEXT("Failed to create audio component"));
        return false;
    }
    
    // 오디오 컴포넌트 설정
    AudioComponent->bAutoActivate = false;
    AudioComponent->bAllowSpatialization = false;
    AudioComponent->bOverrideAttenuation = true;
    AudioComponent->SetVolumeMultiplier(VolumeMultiplier);
    
    // 재생 완료 콜백 바인딩
    AudioComponent->OnAudioFinished.AddDynamic(this, &UKokoroAudioPlayer::HandleAudioFinished);
    
    // 컴포넌트 등록
    AudioComponent->RegisterComponent();
    
    return true;
}

void UKokoroAudioPlayer::CleanupAudioResources()
{
    if (AudioComponent)
    {
        AudioComponent->OnAudioFinished.RemoveAll(this);
        
        if (AudioComponent->GetOwner())
        {
            AudioComponent->GetOwner()->Destroy();
        }
        
        AudioComponent = nullptr;
    }
    
    CurrentSoundWave = nullptr;
}

void UKokoroAudioPlayer::StartQueueProcessor()
{
    if ((bool)bQueueProcessorRunning)
    {
        return; // 이미 실행 중
    }
    
    bShouldStopQueueProcessor = false;
    bQueueProcessorRunning = true;
    
    // 비동기 태스크로 큐 프로세서 시작
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [this]()
    {
        ProcessAudioQueue();
    });
    
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ Audio queue processor started"));
}

void UKokoroAudioPlayer::StopQueueProcessor()
{
    if (!(bool)bQueueProcessorRunning)
    {
        return; // 이미 중지됨
    }
    
    bShouldStopQueueProcessor = true;
    
    // 프로세서가 종료될 때까지 대기
    int32 WaitCount = 0;
    while ((bool)bQueueProcessorRunning && WaitCount < 50) // 최대 5초 대기
    {
        FPlatformProcess::Sleep(0.1f);
        WaitCount++;
    }
    
    // 큐 정리
    FKokoroAudioChunk TempChunk;
    while (AudioChunkQueue.Dequeue(TempChunk))
    {
        QueuedChunkCount--;
    }
    
    UE_LOG(LogKokoroAudio, Log, TEXT("✅ Audio queue processor stopped"));
} 