#include "KokoroNNEInterface.h"
#include "Tasks/Task.h"
#include "Async/TaskGraphInterfaces.h"
#include "HAL/PlatformFilemanager.h"

DEFINE_LOG_CATEGORY(LogKokoroNNE);

UKokoroNNEInterface::UKokoroNNEInterface()
    : bIsInitialized(false)
    , bIsNewInputFormat(false)
    , ModelData(nullptr)
    , TotalInferenceTime(0.0f)
    , InferenceCount(0)
    , bAsyncInferenceRunning(false)
    , bShouldCancelInference(false)
{
}

bool UKokoroNNEInterface::Initialize(UNNEModelData* InModelData)
{
    UE_LOG(LogKokoroNNE, Log, TEXT("Initializing Kokoro NNE Interface..."));

    if (bIsInitialized)
    {
        UE_LOG(LogKokoroNNE, Warning, TEXT("Already initialized"));
        return true;
    }

    if (!InModelData || !IsValid(InModelData))
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Invalid ModelData provided"));
        return false;
    }

    ModelData = InModelData;

    // NNE Runtime 초기화
    if (!InitializeNNERuntime())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Failed to initialize NNE Runtime"));
        return false;
    }

    // 모델 로딩
    if (!LoadModelFromNNEData(InModelData))
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Failed to load model from NNE ModelData"));
        return false;
    }

    bIsInitialized = true;
    UE_LOG(LogKokoroNNE, Log, TEXT("✅ Kokoro NNE Interface initialized successfully"));
    return true;
}

void UKokoroNNEInterface::Shutdown()
{
    UE_LOG(LogKokoroNNE, Log, TEXT("Shutting down Kokoro NNE Interface..."));

    // 진행 중인 비동기 추론 취소
    CancelAsyncInference();

    // NNE 리소스 정리
#if WITH_NNE
    NNEModelInstance.Reset();
    NNEModel.Reset();
    NNERuntime.Reset();
#endif

    ModelData = nullptr;
    bIsInitialized = false;

    UE_LOG(LogKokoroNNE, Log, TEXT("✅ Kokoro NNE Interface shutdown completed"));
}

FKokoroInferenceResult UKokoroNNEInterface::RunInference(const FKokoroInferenceRequest& Request)
{
    FKokoroInferenceResult Result;

    if (!bIsInitialized)
    {
        Result.ErrorMessage = TEXT("NNE Interface not initialized");
        return Result;
    }

    // 요청 검증
    if (Request.InputTokens.Num() == 0)
    {
        Result.ErrorMessage = TEXT("Empty input tokens");
        return Result;
    }

    if (Request.VoiceEmbedding.Num() == 0)
    {
        Result.ErrorMessage = TEXT("Empty voice embedding");
        return Result;
    }

    if (Request.Speed < 0.5f || Request.Speed > 2.0f)
    {
        Result.ErrorMessage = TEXT("Speed should be between 0.5 and 2.0");
        return Result;
    }

    // 추론 실행
    TArray<float> AudioSamples;
    bool bSuccess = ExecuteInference(Request, AudioSamples);

    if (bSuccess)
    {
        Result.bSuccess = true;
        Result.AudioSamples = MoveTemp(AudioSamples);
        Result.SampleRate = 24000; // Kokoro 표준 샘플레이트
    }
    else
    {
        Result.ErrorMessage = TEXT("Inference execution failed");
    }

    return Result;
}

void UKokoroNNEInterface::RunInferenceAsync(const FKokoroInferenceRequest& Request, const FOnInferenceComplete& OnComplete)
{
    if (!bIsInitialized)
    {
        if (OnComplete.IsBound())
        {
            // 메인 스레드에서 에러 콜백 실행
            AsyncTask(ENamedThreads::GameThread, [OnComplete]()
            {
                OnComplete.ExecuteIfBound(TArray<float>(), false, TEXT("NNE Interface not initialized"));
            });
        }
        return;
    }

    // 이미 비동기 추론이 진행 중인지 확인
    bool Expected = false;
    if (!bAsyncInferenceRunning.compare_exchange_strong(Expected, true))
    {
        if (OnComplete.IsBound())
        {
            AsyncTask(ENamedThreads::GameThread, [OnComplete]()
            {
                OnComplete.ExecuteIfBound(TArray<float>(), false, TEXT("Another async inference is already running"));
            });
        }
        return;
    }

    // 취소 플래그 초기화
    bShouldCancelInference = false;

    // 비동기 태스크 시작
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [this, Request, OnComplete]()
    {
        InferenceWorker(Request, OnComplete);
    });
}

void UKokoroNNEInterface::CancelAsyncInference()
{
    if (bAsyncInferenceRunning.load())
    {
        UE_LOG(LogKokoroNNE, Log, TEXT("Cancelling async inference..."));
        bShouldCancelInference = true;

        // 추론이 완료될 때까지 대기 (최대 5초)
        int32 WaitCount = 0;
        while (bAsyncInferenceRunning.load() && WaitCount < 50)
        {
            FPlatformProcess::Sleep(0.1f);
            WaitCount++;
        }

        if (bAsyncInferenceRunning.load())
        {
            UE_LOG(LogKokoroNNE, Warning, TEXT("Async inference cancellation timed out"));
        }
        else
        {
            UE_LOG(LogKokoroNNE, Log, TEXT("✅ Async inference cancelled successfully"));
        }
    }
}

bool UKokoroNNEInterface::InitializeNNERuntime()
{
    UE_LOG(LogKokoroNNE, Log, TEXT("Initializing NNE Runtime..."));

#if WITH_NNE
    // UE5.5 NNE API: TWeakInterfacePtr 사용
    TArray<FString> RuntimeNames = GetAllRuntimeNames();
    for (const FString& Name : RuntimeNames)
    {
        if (Name.Contains(TEXT("CPU")) || Name.Contains(TEXT("Cpu")))
        {
            NNERuntime = GetRuntime<INNERuntimeCPU>(Name);
            if (NNERuntime.IsValid())
            {
                UE_LOG(LogKokoroNNE, Log, TEXT("Using NNE Runtime: %s"), *Name);
                break;
            }
        }
    }

    if (!NNERuntime.IsValid())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Failed to get NNE CPU Runtime"));
        return false;
    }

    UE_LOG(LogKokoroNNE, Log, TEXT("✅ NNE Runtime initialized successfully"));
    return true;
#else
    UE_LOG(LogKokoroNNE, Warning, TEXT("NNE not available in this build"));
    return false;
#endif
}

bool UKokoroNNEInterface::LoadModelFromNNEData(UNNEModelData* InModelData)
{
    UE_LOG(LogKokoroNNE, Log, TEXT("Loading model from NNE ModelData..."));

#if WITH_NNE
    if (!NNERuntime.IsValid())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("NNE Runtime not initialized"));
        return false;
    }

    if (!InModelData)
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("ModelData is null"));
        return false;
    }

    // UE5.5 NNE API: TWeakInterfacePtr 사용
    if (!NNERuntime.IsValid())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Runtime is not valid"));
        return false;
    }

    // TWeakInterfacePtr에서 직접 메서드 호출
    if (INNERuntimeCPU* Runtime = NNERuntime.Get())
    {
        NNEModel = Runtime->CreateModelCPU(InModelData);
    }
    else
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Failed to get runtime pointer"));
        return false;
    }

    if (!NNEModel.IsValid())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Failed to create model from ModelData"));
        return false;
    }

    // 공식 API 가이드: CPU 모델 인스턴스 생성
    NNEModelInstance = NNEModel->CreateModelInstanceCPU();

    if (!NNEModelInstance.IsValid())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Failed to create model instance"));
        return false;
    }

    // 입력 형식 감지 (input_ids vs tokens)
    DetectInputFormat();
    
    UE_LOG(LogKokoroNNE, Log, TEXT("✅ Model loaded from NNE ModelData successfully"));
    return true;
#else
    UE_LOG(LogKokoroNNE, Error, TEXT("NNE not available"));
    return false;
#endif
}

bool UKokoroNNEInterface::ExecuteInference(const FKokoroInferenceRequest& Request, TArray<float>& OutAudioSamples)
{
#if WITH_NNE
    if (!NNEModelInstance.IsValid())
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("NNE Model Instance not initialized"));
        return false;
    }

    try
    {
        // 성능 측정 시작
        double StartTime = FPlatformTime::Seconds();
        
        UE_LOG(LogKokoroNNE, Log, TEXT("Executing NNE inference: %d tokens, style_dim=%d, speed=%.2f"), 
               Request.InputTokens.Num(), Request.VoiceEmbedding.Num(), Request.Speed);

        // 1. 입력 텐서 모양 동적 설정
        uint32 SequenceLength = static_cast<uint32>(Request.InputTokens.Num());
        uint32 StyleDim = static_cast<uint32>(Request.VoiceEmbedding.Num());
        
        // 입력 텐서 모양 정의
        TArray<FTensorShape> InputShapes;
        
        // tokens: [batch_size=1, sequence_length]
        InputShapes.Add(FTensorShape::Make({1u, SequenceLength}));
        
        // style: [batch_size=1, style_embedding_size]
        InputShapes.Add(FTensorShape::Make({1u, StyleDim}));
        
        // speed: [batch_size=1] (스칼라)
        InputShapes.Add(FTensorShape::Make({1u}));

        // 입력 텐서 모양 설정 (필수!)
        IModelInstanceRunSync::ESetInputTensorShapesStatus ShapeStatus = NNEModelInstance->SetInputTensorShapes(InputShapes);
        if (ShapeStatus != IModelInstanceRunSync::ESetInputTensorShapesStatus::Ok)
        {
            UE_LOG(LogKokoroNNE, Error, TEXT("Failed to set input tensor shapes, status: %d"), (int32)ShapeStatus);
            return false;
        }

        UE_LOG(LogKokoroNNE, Log, TEXT("Set input tensor shapes: tokens[1,%u], style[1,%u], speed[1]"), 
               SequenceLength, StyleDim);

        // 2. 입력 텐서 데이터 준비
        // tokens: [batch_size=1, sequence_length]
        TArray<uint8> TokensBuffer;
        TokensBuffer.SetNumUninitialized(static_cast<int32>(SequenceLength * sizeof(int64)));
        FMemory::Memcpy(TokensBuffer.GetData(), Request.InputTokens.GetData(), TokensBuffer.Num());

        // style: [batch_size=1, style_embedding_size]
        TArray<uint8> StyleBuffer;
        StyleBuffer.SetNumUninitialized(static_cast<int32>(StyleDim * sizeof(float)));
        FMemory::Memcpy(StyleBuffer.GetData(), Request.VoiceEmbedding.GetData(), StyleBuffer.Num());

        // speed: 스칼라 float
        TArray<uint8> SpeedBuffer;
        SpeedBuffer.SetNumUninitialized(sizeof(float));
        FMemory::Memcpy(SpeedBuffer.GetData(), &Request.Speed, sizeof(float));

        // 3. 출력 텐서 모양 가져오기
        TConstArrayView<FTensorShape> OutputShapes = NNEModelInstance->GetOutputTensorShapes();
        if (OutputShapes.Num() == 0)
        {
            UE_LOG(LogKokoroNNE, Error, TEXT("No output tensor shapes available"));
            return false;
        }

        // 출력 버퍼 크기 계산 (첫 번째 출력 텐서 기준)
        int32 OutputSize = OutputShapes[0].Volume();
        TArray<uint8> OutputBuffer;
        OutputBuffer.SetNumUninitialized(OutputSize * sizeof(float));

        UE_LOG(LogKokoroNNE, Log, TEXT("Output tensor shape volume: %d elements"), OutputSize);

        // 4. 텐서 바인딩 설정
        FTensorBindingCPU InputBinding[3];
        InputBinding[0].Data = TokensBuffer.GetData();
        InputBinding[0].SizeInBytes = TokensBuffer.Num();

        InputBinding[1].Data = StyleBuffer.GetData();
        InputBinding[1].SizeInBytes = StyleBuffer.Num();

        InputBinding[2].Data = SpeedBuffer.GetData();
        InputBinding[2].SizeInBytes = SpeedBuffer.Num();

        FTensorBindingCPU OutputBinding;
        OutputBinding.Data = OutputBuffer.GetData();
        OutputBinding.SizeInBytes = OutputBuffer.Num();

        TConstArrayView<FTensorBindingCPU> InputBindings(InputBinding, 3);
        TConstArrayView<FTensorBindingCPU> OutputBindings(&OutputBinding, 1);

        // 5. 추론 실행
        IModelInstanceRunSync::ERunSyncStatus Status = NNEModelInstance->RunSync(InputBindings, OutputBindings);
        if (Status != IModelInstanceRunSync::ERunSyncStatus::Ok)
        {
            UE_LOG(LogKokoroNNE, Error, TEXT("NNE inference failed with status: %d"), (int32)Status);
            return false;
        }

        // 6. 출력 데이터 추출
        int32 OutputSamples = OutputBinding.SizeInBytes / sizeof(float);
        OutAudioSamples.SetNumUninitialized(OutputSamples);
        FMemory::Memcpy(OutAudioSamples.GetData(), OutputBinding.Data, OutputBinding.SizeInBytes);

        // 성능 측정 완료
        double EndTime = FPlatformTime::Seconds();
        float InferenceTime = static_cast<float>(EndTime - StartTime);
        UpdatePerformanceStats(InferenceTime);
        
        UE_LOG(LogKokoroNNE, Log, TEXT("✅ NNE inference completed: generated %d audio samples"), OutputSamples);
        return true;
    }
    catch (...)
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Exception during NNE inference"));
    }

    // 실패 시 폴백: 더미 오디오 생성
    UE_LOG(LogKokoroNNE, Warning, TEXT("Falling back to dummy audio generation"));
    OutAudioSamples.Empty();
    int32 DummyLength = FMath::RandRange(8000, 16000); // 0.3~0.7초
    for (int32 i = 0; i < DummyLength; ++i)
    {
        // 사인파 생성 (깨끗한 톤)
        float Sample = FMath::Sin(2.0f * PI * 880.0f * i / 24000.0f) * 0.3f;
        OutAudioSamples.Add(Sample);
    }

    return false;
#else
    UE_LOG(LogKokoroNNE, Error, TEXT("NNE not available in this build"));
    return false;
#endif
}

TArray<FString> UKokoroNNEInterface::GetInputNames() const
{
    TArray<FString> Names;
    
#if WITH_NNE
    if (NNEModelInstance.IsValid())
    {
        // NNE API에서 입력 이름 가져오기
        TConstArrayView<FTensorDesc> InputDescs = NNEModelInstance->GetInputTensorDescs();
        for (const FTensorDesc& Desc : InputDescs)
        {
            Names.Add(Desc.GetName());
        }
    }
#endif
    
    return Names;
}

TArray<FString> UKokoroNNEInterface::GetOutputNames() const
{
    TArray<FString> Names;
    
#if WITH_NNE
    if (NNEModelInstance.IsValid())
    {
        // NNE API에서 출력 이름 가져오기
        TConstArrayView<FTensorDesc> OutputDescs = NNEModelInstance->GetOutputTensorDescs();
        for (const FTensorDesc& Desc : OutputDescs)
        {
            Names.Add(Desc.GetName());
        }
    }
#endif
    
    return Names;
}

float UKokoroNNEInterface::GetAverageInferenceTime() const
{
    FScopeLock Lock(&InferenceCriticalSection);
    
    if (InferenceCount == 0)
    {
        return 0.0f;
    }
    
    return TotalInferenceTime / static_cast<float>(InferenceCount);
}

void UKokoroNNEInterface::DetectInputFormat()
{
    bIsNewInputFormat = false;
    
#if WITH_NNE
    if (NNEModelInstance.IsValid())
    {
        TConstArrayView<FTensorDesc> InputDescs = NNEModelInstance->GetInputTensorDescs();
        for (const FTensorDesc& Desc : InputDescs)
        {
            if (Desc.GetName().Contains(TEXT("input_ids")))
            {
                bIsNewInputFormat = true;
                break;
            }
        }
    }
#endif
    
    UE_LOG(LogKokoroNNE, Log, TEXT("Detected input format: %s"), 
           bIsNewInputFormat ? TEXT("new (input_ids)") : TEXT("old (tokens)"));
}

bool UKokoroNNEInterface::ValidateInputShapes(const FKokoroInferenceRequest& Request) const
{
    if (Request.InputTokens.Num() == 0)
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Empty input tokens"));
        return false;
    }
    
    if (Request.VoiceEmbedding.Num() == 0)
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Empty voice embedding"));
        return false;
    }
    
    if (Request.Speed < 0.5f || Request.Speed > 2.0f)
    {
        UE_LOG(LogKokoroNNE, Error, TEXT("Speed should be between 0.5 and 2.0"));
        return false;
    }
    
    return true;
}

FString UKokoroNNEInterface::CreateErrorMessage(const FString& Context, const FString& Details) const
{
    return FString::Printf(TEXT("[%s] %s"), *Context, *Details);
}

void UKokoroNNEInterface::UpdatePerformanceStats(float InferenceTime)
{
    FScopeLock Lock(&InferenceCriticalSection);
    
    TotalInferenceTime += InferenceTime;
    InferenceCount++;
    
    UE_LOG(LogKokoroNNE, Log, TEXT("Inference #%d completed in %.2fms (avg: %.2fms)"), 
           InferenceCount, InferenceTime * 1000.0f, GetAverageInferenceTime() * 1000.0f);
}

void UKokoroNNEInterface::InferenceWorker(FKokoroInferenceRequest Request, FOnInferenceComplete OnComplete)
{
    UE_LOG(LogKokoroNNE, Log, TEXT("Starting async inference worker"));

    TArray<float> AudioSamples;
    bool bSuccess = false;
    FString ErrorMessage;

    // 취소 확인
    if (bShouldCancelInference.load())
    {
        ErrorMessage = TEXT("Inference cancelled");
    }
    else
    {
        // 실제 추론 실행
        bSuccess = ExecuteInference(Request, AudioSamples);
        if (!bSuccess)
        {
            ErrorMessage = TEXT("Inference execution failed");
        }
    }

    // 비동기 상태 정리
    bAsyncInferenceRunning = false;

    // 메인 스레드에서 콜백 실행
    AsyncTask(ENamedThreads::GameThread, [OnComplete, AudioSamples = MoveTemp(AudioSamples), bSuccess, ErrorMessage]()
    {
        if (OnComplete.IsBound())
        {
            OnComplete.ExecuteIfBound(AudioSamples, bSuccess, ErrorMessage);
        }
    });

    UE_LOG(LogKokoroNNE, Log, TEXT("Async inference worker completed: %s"), 
           bSuccess ? TEXT("Success") : *ErrorMessage);
} 