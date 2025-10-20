#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"
#include "NNEModelData.h"
#include "KokoroTTS.h"
#include "HAL/CriticalSection.h"
#include "KokoroTTSTestActor.generated.h"

// 전방 선언
class UKokoro;

/**
 * UE 5.5 호환 간단한 사운드웨이브 (테스트 전용)
 */
UCLASS()
class A2FTEST_API UKokoroTestSoundWave : public USoundWaveProcedural
{
    GENERATED_BODY()

public:
    UKokoroTestSoundWave(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual int32 GeneratePCMData(uint8* PCMData, const int32 SamplesNeeded) override;

    void SetAudioData(const TArray<float>& InAudioData, int32 InSampleRate, int32 InNumChannels = 1);
    bool IsPlaybackComplete() const;
    void ResetAudioData();

private:
    TArray<int16> PCMData16;
    int32 CurrentPlaybackPosition;
    int32 AudioSampleRate;
    int32 AudioChannels;
    bool bHasAudioData;
    mutable FCriticalSection AudioDataCriticalSection;
    
    void ConvertFloatToPCM16(const TArray<float>& FloatData, TArray<int16>& OutPCMData);
};

/**
 * Python 스타일 Kokoro TTS 테스트 액터 (간소화)
 * 새로운 UKokoro API만 사용
 */
UCLASS(BlueprintType, Blueprintable)
class A2FTEST_API AKokoroTTSTestActor : public AActor
{
    GENERATED_BODY()

public:
    AKokoroTTSTestActor();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
    // === 새로운 Python 스타일 API 테스트 함수들 ===
    
    /**
     * 새로운 UKokoro API로 간단한 TTS 테스트 (Python 스타일)
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS | New API")
    void TestNewKokoroAPI(const FString& Text = TEXT("Hello World"), 
                         const FString& VoiceName = TEXT("af_sarah"), 
                         float Speed = 1.0f);

    /**
     * 새로운 UKokoro API로 스트리밍 TTS 테스트
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS | New API")
    void TestNewKokoroStreaming(const FString& Text = TEXT("This is a streaming test"), 
                               const FString& VoiceName = TEXT("af_sarah"), 
                               float Speed = 1.0f);

    /**
     * 새로운 UKokoro API 초기화 테스트
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS | New API")
    bool TestNewKokoroInitialization();

    // === 간단한 오디오 재생 함수들 ===

    /**
     * 오디오 재생
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS Audio")
    void PlayGeneratedAudio(const TArray<float>& AudioData, int32 SampleRate = 24000);

    /**
     * 오디오 정지
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro TTS Audio")
    void StopAudio();

    /**
     * 재생 상태 확인
     */
    UFUNCTION(BlueprintPure, Category = "Kokoro TTS Audio")
    bool IsAudioPlaying() const;

protected:
    // 새로운 Python 스타일 Kokoro API
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UKokoro> KokoroInstance;

    // 오디오 재생 컴포넌트
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UAudioComponent> AudioComponent;

    // 기본 설정 (간소화)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
    bool bAutoPlayGeneratedAudio = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
    float AudioVolume = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
    FString DefaultTestText = TEXT("Hello World, this is a test of the new Kokoro API.");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
    FString DefaultLanguage = TEXT("en-us");
    
    // === NNE Model Data 바인딩 영역 ===
    
    /**
     * Kokoro ONNX 모델 데이터 (Content Browser에서 설정)
     * NNE ModelData 에셋을 여기에 할당하세요
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Settings", 
              meta = (DisplayName = "Kokoro Model Data"))
    TObjectPtr<UNNEModelData> KokoroModelData;
    
    /**
     * Voices 바이너리 파일 경로
     * 예: Models/voices_converted.bin (권장) 또는 Models/voices-v1.0.bin
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Model Settings",
              meta = (DisplayName = "Voices File Path"))
    FString VoicesFilePath = TEXT("Models/voices_converted.bin");
    

    // 현재 사용 중인 사운드웨이브
    UPROPERTY()
    TObjectPtr<UKokoroTestSoundWave> CurrentKokoroTestSoundWave = nullptr;

private:
    // 이벤트 핸들러들
    UFUNCTION()
    void OnAudioPlaybackFinished();

    // 🔥 스트리밍 콜백들을 UFUNCTION으로 선언
    UFUNCTION()
    void OnNewKokoroAudioChunk(const TArray<float>& AudioChunk);
    
    UFUNCTION()
    void OnNewKokoroStreamComplete(bool bSuccess);
}; 