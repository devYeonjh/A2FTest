#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Templates/SharedPointer.h"
#include <atomic>

#if WITH_NNE
#include "NNE.h"
#include "NNETypes.h"
#include "NNERuntimeCPU.h"
#include "NNERuntimeRunSync.h"
#include "NNEModelData.h"

using namespace UE::NNE;
#endif

#include "KokoroNNEInterface.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogKokoroNNE, Log, All);


/**
 * ONNX 추론 입력 구조체 (Python ONNX inputs 동등)
 */
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroInferenceRequest
{
    GENERATED_BODY()

    FKokoroInferenceRequest()
        : Speed(1.0f)
    {
    }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inference")
    TArray<int64> InputTokens; // Python: input_ids or tokens

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inference")
    TArray<float> VoiceEmbedding; // Python: style

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inference")
    float Speed; // Python: speed
};

/**
 * ONNX 추론 결과 구조체 (Python ONNX outputs 동등)
 */
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroInferenceResult
{
    GENERATED_BODY()

    FKokoroInferenceResult()
        : bSuccess(false)
        , SampleRate(24000)
        , InferenceTime(0.0f)
    {
    }

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Result")
    bool bSuccess;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Result")
    TArray<float> AudioSamples; // Python: audio output

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Result")
    int32 SampleRate;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Result")
    FString ErrorMessage;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Result")
    float InferenceTime; // RTF 계산용 (Python: create_duration)
};

/**
 * Kokoro ONNX 모델 NNE 인터페이스 (Python onnxruntime.InferenceSession 동등)
 * UE5 NNE API를 사용한 ONNX 추론 구현
 */
UCLASS()
class KOKOROTTS_API UKokoroNNEInterface : public UObject
{
    GENERATED_BODY()

public:
    UKokoroNNEInterface();

    /**
     * NNE 모델 초기화 (Python: rt.InferenceSession(model_path, providers=providers))
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro NNE")
    bool Initialize(UNNEModelData* InModelData);

    /**
     * 모델 정리
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro NNE")
    void Shutdown();

    /**
     * 초기화 상태 확인
     */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro NNE")
    bool IsInitialized() const { return bIsInitialized; }

    /**
     * 단일 추론 실행 (Python: sess.run(None, inputs)[0])
     */
    UFUNCTION(BlueprintCallable, Category = "Kokoro NNE")
    FKokoroInferenceResult RunInference(const FKokoroInferenceRequest& Request);

    /**
     * 비동기 추론 델리게이트 정의
     */
    DECLARE_DELEGATE_ThreeParams(FOnInferenceComplete, const TArray<float>&, bool, const FString&);

    /**
     * 비동기 추론 실행
     */
    void RunInferenceAsync(const FKokoroInferenceRequest& Request, const FOnInferenceComplete& OnComplete);

    /**
     * 비동기 추론 취소
     */
    void CancelAsyncInference();

    /**
     * 모델 입력 형식 확인 (Python: "input_ids" in [i.name for i in self.sess.get_inputs()])
     */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro NNE")
    bool IsNewInputFormat() const { return bIsNewInputFormat; }

    /**
     * 모델 정보 가져오기
     */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro NNE")
    TArray<FString> GetInputNames() const;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro NNE")
    TArray<FString> GetOutputNames() const;

    /**
     * 성능 통계
     */
    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro NNE")
    float GetAverageInferenceTime() const;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Kokoro NNE")
    int32 GetInferenceCount() const { return InferenceCount; }

private:
    /**
     * NNE 런타임 초기화
     */
    bool InitializeNNERuntime();

    /**
     * 모델 로드
     */
    bool LoadModelFromNNEData(UNNEModelData* ModelData);

    /**
     * 입력 텐서 준비 (Python: inputs = {...})
     */
    bool PrepareInputTensors(const FKokoroInferenceRequest& Request,
                            TArray<FTensorBindingCPU>& InputBindings,
                            TArray<TArray<uint8>>& InputBuffers);

    /**
     * 출력 텐서 준비
     */
    bool PrepareOutputTensors(TArray<FTensorBindingCPU>& OutputBindings,
                             TArray<TArray<uint8>>& OutputBuffers);

    /**
     * 결과 추출 (Python: audio = self.sess.run(None, inputs)[0])
     */
    bool ExtractResults(const TArray<FTensorBindingCPU>& OutputBindings,
                       const TArray<TArray<uint8>>& OutputBuffers,
                       FKokoroInferenceResult& Result);

    /**
     * 입력 형식 감지 (신버전: input_ids, 구버전: tokens)
     */
    void DetectInputFormat();

    /**
     * 텐서 형태 유효성 검사
     */
    bool ValidateInputShapes(const FKokoroInferenceRequest& Request) const;

    /**
     * 에러 메시지 생성
     */
    FString CreateErrorMessage(const FString& Context, const FString& Details) const;

    /**
     * 성능 통계 업데이트
     */
    void UpdatePerformanceStats(float InferenceTime);

    /**
     * 실제 추론 실행 (동기/비동기 공통)
     */
    bool ExecuteInference(const FKokoroInferenceRequest& Request, TArray<float>& OutAudioSamples);

    /**
     * 비동기 추론 워커 함수
     */
    void InferenceWorker(FKokoroInferenceRequest Request, FOnInferenceComplete OnComplete);

private:
    // 초기화 상태
    bool bIsInitialized;

    // 입력 형식 플래그 (신버전: input_ids, 구버전: tokens)
    bool bIsNewInputFormat;

    // NNE 컴포넌트들
#if WITH_NNE
    TWeakInterfacePtr<INNERuntimeCPU> NNERuntime;
    TSharedPtr<IModelCPU> NNEModel;
    TSharedPtr<IModelInstanceCPU> NNEModelInstance;
#endif

    // 모델 정보
    UPROPERTY()
    TObjectPtr<UNNEModelData> ModelData;

    // 텐서 정보 캐시
    TArray<FString> InputNames;
    TArray<FString> OutputNames;

    // 성능 모니터링
    float TotalInferenceTime;
    int32 InferenceCount;

    // 스레드 안전성
    mutable FCriticalSection InferenceCriticalSection;

    // 비동기 추론 상태
    std::atomic<bool> bAsyncInferenceRunning;
    std::atomic<bool> bShouldCancelInference;
};