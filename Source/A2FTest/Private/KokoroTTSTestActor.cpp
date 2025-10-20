#include "KokoroTTSTestActor.h"
#include "Engine/Engine.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "KokoroTTS.h"

DEFINE_LOG_CATEGORY_STATIC(LogKokoroTTSTest, Log, All);

// ==========================================
// UKokoroTestSoundWave 구현 (간단한 UE 5.5 호환 - 테스트 전용)
// ==========================================

UKokoroTestSoundWave::UKokoroTestSoundWave(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    Duration = INDEFINITELY_LOOPING_DURATION;
    bLooping = false;
    bProcedural = true;
    CurrentPlaybackPosition = 0;
    AudioSampleRate = 24000;
    AudioChannels = 1;
    bHasAudioData = false;
}

int32 UKokoroTestSoundWave::GeneratePCMData(uint8* PCMData, const int32 SamplesNeeded)
{
    FScopeLock Lock(&AudioDataCriticalSection);
    
    if (!bHasAudioData || PCMData16.Num() == 0)
    {
        FMemory::Memset(PCMData, 0, SamplesNeeded * sizeof(int16));
        return SamplesNeeded;
    }
    
    int32 SamplesToCopy = FMath::Min(SamplesNeeded, PCMData16.Num() - CurrentPlaybackPosition);
    
    if (SamplesToCopy > 0)
    {
        FMemory::Memcpy(PCMData, &PCMData16[CurrentPlaybackPosition], SamplesToCopy * sizeof(int16));
        CurrentPlaybackPosition += SamplesToCopy;
    }
    
    if (SamplesToCopy < SamplesNeeded)
    {
        FMemory::Memset(PCMData + (SamplesToCopy * sizeof(int16)), 0, 
                        (SamplesNeeded - SamplesToCopy) * sizeof(int16));
    }
    
    return SamplesNeeded;
}

void UKokoroTestSoundWave::SetAudioData(const TArray<float>& InAudioData, int32 InSampleRate, int32 InNumChannels)
{
    FScopeLock Lock(&AudioDataCriticalSection);
    
    AudioSampleRate = InSampleRate;
    AudioChannels = InNumChannels;
    CurrentPlaybackPosition = 0;
    
    ConvertFloatToPCM16(InAudioData, PCMData16);
    
    SetSampleRate(AudioSampleRate);
    NumChannels = AudioChannels;
    Duration = (float)InAudioData.Num() / (AudioSampleRate * AudioChannels);
    
    bHasAudioData = true;
}

bool UKokoroTestSoundWave::IsPlaybackComplete() const
{
    FScopeLock Lock(&AudioDataCriticalSection);
    return CurrentPlaybackPosition >= PCMData16.Num();
}

void UKokoroTestSoundWave::ResetAudioData()
{
    FScopeLock Lock(&AudioDataCriticalSection);
    PCMData16.Empty();
    CurrentPlaybackPosition = 0;
    bHasAudioData = false;
    Duration = 0.0f;
}

void UKokoroTestSoundWave::ConvertFloatToPCM16(const TArray<float>& FloatData, TArray<int16>& OutPCMData)
{
    OutPCMData.SetNumUninitialized(FloatData.Num());
    
    for (int32 i = 0; i < FloatData.Num(); ++i)
    {
        float ClampedSample = FMath::Clamp(FloatData[i], -1.0f, 1.0f);
        OutPCMData[i] = (int16)(ClampedSample * 32767.0f);
    }
}

// ==========================================
// AKokoroTTSTestActor 구현 (Python 수준 간소화)
// ==========================================

AKokoroTTSTestActor::AKokoroTTSTestActor()
{
    PrimaryActorTick.bCanEverTick = false;

    // 새로운 Python 스타일 Kokoro API 생성
    KokoroInstance = CreateDefaultSubobject<UKokoro>(TEXT("KokoroInstance"));

    // 오디오 컴포넌트 생성 및 설정
    AudioComponent = CreateDefaultSubobject<UAudioComponent>(TEXT("AudioComponent"));
    AudioComponent->bAutoActivate = false;
    AudioComponent->SetVolumeMultiplier(1.0f);
    AudioComponent->bAllowSpatialization = false;
    AudioComponent->bOverrideAttenuation = true;
    
    // 오디오 재생 완료 델리게이트 바인딩
    AudioComponent->OnAudioFinished.AddDynamic(this, &AKokoroTTSTestActor::OnAudioPlaybackFinished);

    // 기본 설정 초기화 (간소화)
    bAutoPlayGeneratedAudio = true;
    AudioVolume = 1.0f;
    DefaultTestText = TEXT("Hello World, this is a test of the new Kokoro API.");
    DefaultLanguage = TEXT("en-us");
}

void AKokoroTTSTestActor::BeginPlay()
{
    Super::BeginPlay();

    UE_LOG(LogKokoroTTSTest, Log, TEXT("Kokoro TTS Test Actor initialized"));

    // 새로운 UKokoro API 초기화 (UE5 NNE ModelData 방식)
    if (KokoroInstance)
    {
        UE_LOG(LogKokoroTTSTest, Log, TEXT("Initializing Kokoro with NNE ModelData approach:"));
        UE_LOG(LogKokoroTTSTest, Log, TEXT("  ModelData: %s"), KokoroModelData ? *KokoroModelData->GetName() : TEXT("NULL"));
        UE_LOG(LogKokoroTTSTest, Log, TEXT("  Voices: %s"), *VoicesFilePath);
        
        bool bInitialized = KokoroInstance->Initialize(KokoroModelData, VoicesFilePath);
        if (bInitialized)
        {
            UE_LOG(LogKokoroTTSTest, Log, TEXT("✅ New Kokoro API initialized successfully"));
            
            // 🔥 스트리밍 콜백 바인딩 추가
            KokoroInstance->OnAudioChunk.AddUObject(this, &AKokoroTTSTestActor::OnNewKokoroAudioChunk);
            KokoroInstance->OnStreamComplete.AddUObject(this, &AKokoroTTSTestActor::OnNewKokoroStreamComplete);
            UE_LOG(LogKokoroTTSTest, Log, TEXT("✅ Streaming callbacks bound successfully"));
            
            // 사용 가능한 음성 목록 출력
            TArray<FString> AvailableVoices = KokoroInstance->GetVoices();
            UE_LOG(LogKokoroTTSTest, Log, TEXT("Available voices: %d"), AvailableVoices.Num());
            for (const FString& Voice : AvailableVoices)
            {
                UE_LOG(LogKokoroTTSTest, Log, TEXT("  - %s"), *Voice);
            }
        }
        else
        {
            UE_LOG(LogKokoroTTSTest, Error, TEXT("❌ Failed to initialize new Kokoro API"));
            if (!KokoroModelData)
            {
                UE_LOG(LogKokoroTTSTest, Error, TEXT("💡 ModelData is null - please set KokoroModelData in Blueprint"));
                UE_LOG(LogKokoroTTSTest, Error, TEXT("  1. Import kokoro-v0_19.onnx to Content Browser"));
                UE_LOG(LogKokoroTTSTest, Error, TEXT("  2. Right-click → NNE → Create NNE Model Data"));
                UE_LOG(LogKokoroTTSTest, Error, TEXT("  3. Assign to KokoroModelData property"));
            }
        }
    }
    else
    {
        UE_LOG(LogKokoroTTSTest, Error, TEXT("❌ KokoroInstance not created"));
    }
}

void AKokoroTTSTestActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // 오디오 재생 정리
    StopAudio();

    // 🔥 Kokoro 스트리밍 콜백 정리
    if (KokoroInstance)
    {
        KokoroInstance->OnAudioChunk.RemoveAll(this);
        KokoroInstance->OnStreamComplete.RemoveAll(this);
    }

    // 오디오 컴포넌트 델리게이트 정리
    if (AudioComponent)
    {
        AudioComponent->OnAudioFinished.RemoveAll(this);
    }

    // 사운드웨이브 정리
    if (CurrentKokoroTestSoundWave)
    {
        CurrentKokoroTestSoundWave->ResetAudioData();
        CurrentKokoroTestSoundWave = nullptr;
    }

    Super::EndPlay(EndPlayReason);
}

// ==========================================
// 새로운 Python 스타일 API 테스트 함수들
// ==========================================

void AKokoroTTSTestActor::TestNewKokoroAPI(const FString& Text, const FString& VoiceName, float Speed)
{
    if (!KokoroInstance)
    {
        UE_LOG(LogKokoroTTSTest, Error, TEXT("KokoroInstance not available"));
        return;
    }

    UE_LOG(LogKokoroTTSTest, Log, TEXT("Testing Kokoro.Create() - Python style"));

    // Python: audio_data = kokoro.create(text, voice, speed)
    FKokoroAudioResult AudioResult = KokoroInstance->Create(Text, VoiceName, Speed);

    if (AudioResult.bSuccess)
    {
        UE_LOG(LogKokoroTTSTest, Log, TEXT("✅ Create() successful: %d samples"), AudioResult.AudioSamples.Num());
        
        if (bAutoPlayGeneratedAudio)
        {
            PlayGeneratedAudio(AudioResult.AudioSamples, AudioResult.SampleRate);
        }
    }
    else
    {
        UE_LOG(LogKokoroTTSTest, Error, TEXT("❌ Create() failed: %s"), *AudioResult.ErrorMessage);
    }
}

void AKokoroTTSTestActor::TestNewKokoroStreaming(const FString& Text, const FString& VoiceName, float Speed)
{
    if (!KokoroInstance)
    {
        UE_LOG(LogKokoroTTSTest, Error, TEXT("KokoroInstance not available"));
        return;
    }

    UE_LOG(LogKokoroTTSTest, Log, TEXT("Testing Kokoro.CreateStream() - Python style"));

    // Python: for chunk in kokoro.create_stream(text, voice, speed):
    KokoroInstance->CreateStream(Text, VoiceName, Speed);
}

bool AKokoroTTSTestActor::TestNewKokoroInitialization()
{
    if (!KokoroInstance)
    {
        UE_LOG(LogKokoroTTSTest, Error, TEXT("KokoroInstance not created"));
        return false;
    }

    UE_LOG(LogKokoroTTSTest, Log, TEXT("Testing NNE ModelData initialization..."));
    UE_LOG(LogKokoroTTSTest, Log, TEXT("  ModelData: %s"), KokoroModelData ? *KokoroModelData->GetName() : TEXT("NULL"));
    UE_LOG(LogKokoroTTSTest, Log, TEXT("  VoicesPath: %s"), *VoicesFilePath);
    
    if (!KokoroModelData)
    {
        UE_LOG(LogKokoroTTSTest, Warning, TEXT("⚠️ ModelData is null - please set KokoroModelData in Blueprint"));
        UE_LOG(LogKokoroTTSTest, Warning, TEXT("💡 Setup instructions:"));
        UE_LOG(LogKokoroTTSTest, Warning, TEXT("  1. Import kokoro-v0_19.onnx to Content Browser"));
        UE_LOG(LogKokoroTTSTest, Warning, TEXT("  2. Right-click → NNE → Create NNE Model Data"));
        UE_LOG(LogKokoroTTSTest, Warning, TEXT("  3. Set KokoroModelData property in Blueprint"));
        return false;
    }

    bool bResult = KokoroInstance->Initialize(KokoroModelData, VoicesFilePath);
    
    UE_LOG(LogKokoroTTSTest, Log, TEXT("Kokoro NNE initialization: %s"), 
           bResult ? TEXT("✅ Success") : TEXT("❌ Failed"));

    return bResult;
}

// ==========================================
// 간단한 오디오 재생 함수들
// ==========================================

void AKokoroTTSTestActor::PlayGeneratedAudio(const TArray<float>& AudioData, int32 SampleRate)
{
    if (AudioData.Num() == 0)
    {
        UE_LOG(LogKokoroTTSTest, Warning, TEXT("No audio data to play"));
        return;
    }

    // 기존 재생 중인 오디오 정지
    StopAudio();

    // 새로운 사운드웨이브 생성
    CurrentKokoroTestSoundWave = NewObject<UKokoroTestSoundWave>(this);
    CurrentKokoroTestSoundWave->SetAudioData(AudioData, SampleRate, 1);

    // 오디오 재생
    if (AudioComponent && CurrentKokoroTestSoundWave)
    {
        AudioComponent->SetSound(CurrentKokoroTestSoundWave);
        AudioComponent->SetVolumeMultiplier(AudioVolume);
        AudioComponent->Play();
        
        UE_LOG(LogKokoroTTSTest, Log, TEXT("🔊 Playing audio: %d samples at %dHz"), 
               AudioData.Num(), SampleRate);
    }
}

void AKokoroTTSTestActor::StopAudio()
{
    if (AudioComponent && AudioComponent->IsPlaying())
    {
        AudioComponent->Stop();
        UE_LOG(LogKokoroTTSTest, Log, TEXT("🔇 Audio stopped"));
    }
}

bool AKokoroTTSTestActor::IsAudioPlaying() const
{
    return AudioComponent && AudioComponent->IsPlaying();
}

void AKokoroTTSTestActor::OnAudioPlaybackFinished()
{
    UE_LOG(LogKokoroTTSTest, Log, TEXT("🎵 Audio playback finished"));
}

// ==========================================
// 스트리밍 이벤트 핸들러들
// ==========================================

void AKokoroTTSTestActor::OnNewKokoroAudioChunk(const TArray<float>& AudioChunk)
{
    UE_LOG(LogKokoroTTSTest, Log, TEXT("📦 Received audio chunk: %d samples"), AudioChunk.Num());
    
    if (bAutoPlayGeneratedAudio && AudioChunk.Num() > 0)
    {
        PlayGeneratedAudio(AudioChunk, 24000); // Kokoro 기본 샘플레이트 사용
    }
}

void AKokoroTTSTestActor::OnNewKokoroStreamComplete(bool bSuccess)
{
    UE_LOG(LogKokoroTTSTest, Log, TEXT("🏁 Streaming complete: %s"), 
           bSuccess ? TEXT("✅ Success") : TEXT("❌ Failed"));
} 