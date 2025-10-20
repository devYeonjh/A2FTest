#include "KokoroAudioTrimmer.h"
#include "Engine/Engine.h"
#include "Math/UnrealMathUtility.h"

DEFINE_LOG_CATEGORY(LogKokoroAudioTrimmer);

// =============================================================================
// Python abs2() 함수 완전 동등 구현
// =============================================================================

TArray<float> UKokoroAudioTrimmer::Abs2(const TArray<float>& InputArray)
{
    // Python: return np.square(x, dtype=dtype)
    TArray<float> Result;
    Result.Reserve(InputArray.Num());
    
    for (float Value : InputArray)
    {
        Result.Add(Value * Value);
    }
    
    return Result;
}

TArray<float> UKokoroAudioTrimmer::Abs2Complex(const TArray<FVector2D>& ComplexArray)
{
    // Python: return x.real**2 + x.imag**2
    TArray<float> Result;
    Result.Reserve(ComplexArray.Num());
    
    for (const FVector2D& Complex : ComplexArray)
    {
        float Real = Complex.X;
        float Imag = Complex.Y;
        Result.Add(Real * Real + Imag * Imag);
    }
    
    return Result;
}

// =============================================================================
// Python frames_to_samples() 함수 완전 동등 구현
// =============================================================================

TArray<int32> UKokoroAudioTrimmer::FramesToSamples(const TArray<int32>& Frames, int32 HopLength, int32 NFft)
{
    // Python: offset = 0 if n_fft is None else int(n_fft // 2)
    int32 Offset = (NFft == -1) ? 0 : (NFft / 2);
    
    // Python: return (np.asanyarray(frames) * hop_length + offset).astype(int)
    TArray<int32> Result;
    Result.Reserve(Frames.Num());
    
    for (int32 Frame : Frames)
    {
        Result.Add(Frame * HopLength + Offset);
    }
    
    return Result;
}

int32 UKokoroAudioTrimmer::FramesToSamples(int32 Frame, int32 HopLength, int32 NFft)
{
    // Python: offset = 0 if n_fft is None else int(n_fft // 2)
    int32 Offset = (NFft == -1) ? 0 : (NFft / 2);
    
    // Python: return (frames * hop_length + offset).astype(int)
    return Frame * HopLength + Offset;
}

// =============================================================================
// Python power_to_db() 함수 완전 동등 구현
// =============================================================================

TArray<float> UKokoroAudioTrimmer::PowerToDb(
    const TArray<float>& PowerSpectrum,
    float RefValue,
    TFunction<float(const TArray<float>&)> RefFunction,
    float Amin,
    float TopDb
)
{
    // Python: S = np.asarray(S)
    TArray<float> S = PowerSpectrum;
    
    // Python: if amin <= 0: raise ParameterError("amin must be strictly positive")
    if (Amin <= 0.0f)
    {
        UE_LOG(LogKokoroAudioTrimmer, Warning, TEXT("amin must be strictly positive, using 1e-10"));
        Amin = 1e-10f;
    }
    
    // Python: magnitude = S (since we assume real input)
    TArray<float> Magnitude = S;
    
    // Python: if callable(ref): ref_value = ref(magnitude) else: ref_value = np.abs(ref)
    float RefValueFinal;
    if (RefFunction)
    {
        RefValueFinal = RefFunction(Magnitude);
    }
    else
    {
        RefValueFinal = FMath::Abs(RefValue);
    }
    
    // Python: log_spec = 10.0 * np.log10(np.maximum(amin, magnitude))
    TArray<float> LogSpec;
    LogSpec.Reserve(Magnitude.Num());
    
    for (float Mag : Magnitude)
    {
        float ClampedMag = FMath::Max(Amin, Mag);
        LogSpec.Add(10.0f * FMath::LogX(10.0f, ClampedMag));
    }
    
    // Python: log_spec -= 10.0 * np.log10(np.maximum(amin, ref_value))
    float ClampedRef = FMath::Max(Amin, RefValueFinal);
    float RefLogTerm = 10.0f * FMath::LogX(10.0f, ClampedRef);
    
    for (float& LogValue : LogSpec)
    {
        LogValue -= RefLogTerm;
    }
    
    // Python: if top_db is not None: log_spec = np.maximum(log_spec, log_spec.max() - top_db)
    if (TopDb > 0.0f)
    {
        float MaxLogSpec = ArrayMax(LogSpec);
        float MinLogSpec = MaxLogSpec - TopDb;
        
        for (float& LogValue : LogSpec)
        {
            LogValue = FMath::Max(LogValue, MinLogSpec);
        }
    }
    
    return LogSpec;
}

// =============================================================================
// Python amplitude_to_db() 함수 완전 동등 구현
// =============================================================================

TArray<float> UKokoroAudioTrimmer::AmplitudeToDb(
    const TArray<float>& AmplitudeSpectrum,
    float RefValue,
    TFunction<float(const TArray<float>&)> RefFunction,
    float Amin,
    float TopDb
)
{
    // Python: S = np.asarray(S)
    TArray<float> S = AmplitudeSpectrum;
    
    // Python: magnitude = np.abs(S)
    TArray<float> Magnitude = ArrayAbs(S);
    
    // Python: if callable(ref): ref_value = ref(magnitude) else: ref_value = np.abs(ref)
    float RefValueFinal;
    if (RefFunction)
    {
        RefValueFinal = RefFunction(Magnitude);
    }
    else
    {
        RefValueFinal = FMath::Abs(RefValue);
    }
    
    // Python: power = np.square(magnitude, out=out_array)
    TArray<float> Power = ArraySquare(Magnitude);
    
    // Python: db = power_to_db(power, ref=ref_value**2, amin=amin**2, top_db=top_db)
    float RefPower = RefValueFinal * RefValueFinal;
    float AminPower = Amin * Amin;
    
    return PowerToDb(Power, RefPower, nullptr, AminPower, TopDb);
}

// =============================================================================
// Python frame() 함수 완전 동등 구현
// =============================================================================

FKokoroFrameData UKokoroAudioTrimmer::Frame(
    const TArray<float>& InputArray,
    int32 FrameLength,
    int32 HopLength,
    int32 Axis
)
{
    FKokoroFrameData Result;
    
    // Python: if x.shape[axis] < frame_length: raise ParameterError(...)
    if (InputArray.Num() < FrameLength)
    {
        UE_LOG(LogKokoroAudioTrimmer, Error, 
            TEXT("Input is too short (n=%d) for frame_length=%d"), 
            InputArray.Num(), FrameLength);
        return Result;
    }
    
    // Python: if hop_length < 1: raise ParameterError(...)
    if (HopLength < 1)
    {
        UE_LOG(LogKokoroAudioTrimmer, Error, TEXT("Invalid hop_length: %d"), HopLength);
        return Result;
    }
    
    // Python: stride_tricks.sliding_window_view 구현
    int32 NumFrames = (InputArray.Num() - FrameLength) / HopLength + 1;
    
    // UE 컨테이너 API 가이드라인에 따라 미리 메모리 할당
    Result = FKokoroFrameData(NumFrames, FrameLength);
    
    for (int32 FrameIdx = 0; FrameIdx < NumFrames; ++FrameIdx)
    {
        int32 StartIdx = FrameIdx * HopLength;
        TArray<float> Frame;
        Frame.Reserve(FrameLength); // 메모리 미리 할당
        
        for (int32 SampleIdx = 0; SampleIdx < FrameLength; ++SampleIdx)
        {
            Frame.Add(InputArray[StartIdx + SampleIdx]);
        }
        
        Result.AddFrame(Frame);
    }
    
    return Result;
}

// =============================================================================
// Python rms() 함수 완전 동등 구현
// =============================================================================

FKokoroRMSResult UKokoroAudioTrimmer::RMS(
    const TArray<float>& AudioData,
    int32 FrameLength,
    int32 HopLength,
    bool bCenter,
    float DefaultValue
)
{
    FKokoroRMSResult Result;
    
    // Python: if y is not None:
    if (AudioData.Num() == 0)
    {
        Result.Error = EKokoroAudioTrimmerError::NoInputProvided;
        Result.ErrorMessage = GetErrorMessage(Result.Error);
        return Result;
    }
    
    TArray<float> ProcessedAudio = AudioData;
    
    // Python: if center: ... y = np.pad(y, padding, mode=pad_mode)
    if (bCenter)
    {
        int32 PadSize = FrameLength / 2;
        ProcessedAudio = ArrayPad(AudioData, PadSize, PadSize, DefaultValue);
    }
    
    // Python: x = frame(y, frame_length=frame_length, hop_length=hop_length)
    FKokoroFrameData Frames = Frame(ProcessedAudio, FrameLength, HopLength);
    
    if (Frames.Num() == 0)
    {
        Result.Error = EKokoroAudioTrimmerError::InputTooShort;
        Result.ErrorMessage = GetErrorMessage(Result.Error);
        return Result;
    }
    
    // Python: power = np.mean(abs2(x, dtype=dtype), axis=-2, keepdims=True)
    TArray<float> RMSValues;
    RMSValues.Reserve(Frames.Num());
    
    for (int32 FrameIdx = 0; FrameIdx < Frames.Num(); ++FrameIdx)
    {
        TArray<float> Frame = Frames.GetFrame(FrameIdx);
        TArray<float> PowerFrame = Abs2(Frame);
        float MeanPower = ArrayMean(PowerFrame);
        RMSValues.Add(FMath::Sqrt(MeanPower));
    }
    
    // Python: return np.sqrt(power) -> shape=(..., 1, t)
    Result.RMSValues = MoveTemp(RMSValues); // 단일 배열로 직접 할당
    Result.Error = EKokoroAudioTrimmerError::None;
    
    return Result;
}

// =============================================================================
// Python _signal_to_frame_nonsilent() 함수 완전 동등 구현
// =============================================================================

TArray<bool> UKokoroAudioTrimmer::SignalToFrameNonsilent(
    const TArray<float>& AudioData,
    int32 FrameLength,
    int32 HopLength,
    float TopDb,
    TFunction<float(const TArray<float>&)> RefFunction,
    TFunction<float(const TArray<float>&)> AggregateFunction
)
{
    TArray<bool> Result;
    
    // Python: mse = rms(y=y, frame_length=frame_length, hop_length=hop_length)
    FKokoroRMSResult RMSResult = RMS(AudioData, FrameLength, HopLength, true, 0.0f);
    
    if (RMSResult.Error != EKokoroAudioTrimmerError::None || RMSResult.RMSValues.Num() == 0)
    {
        return Result;
    }
    
    // Python: db = amplitude_to_db(mse[..., 0, :], ref=ref, top_db=None)
    const TArray<float>& RMSValues = RMSResult.RMSValues; // 직접 참조 사용
    
    // 기본 RefFunction 설정 (Python: ref=np.max)
    TFunction<float(const TArray<float>&)> FinalRefFunction = RefFunction;
    if (!FinalRefFunction)
    {
        FinalRefFunction = [](const TArray<float>& Array) -> float
        {
            return ArrayMax(Array);
        };
    }
    
    TArray<float> DbValues = AmplitudeToDb(RMSValues, 1.0f, FinalRefFunction, 1e-5f, -1.0f);
    
    // Python: if db.ndim > 1: ... (다차원 처리, 여기서는 1차원이므로 생략)
    
    // Python: return db > -top_db
    Result.Reserve(DbValues.Num());
    for (float DbValue : DbValues)
    {
        Result.Add(DbValue > -TopDb);
    }
    
    return Result;
}

// =============================================================================
// Python trim() 함수 완전 동등 구현
// =============================================================================

FKokoroAudioTrimResult UKokoroAudioTrimmer::Trim(
    const TArray<float>& AudioData,
    float TopDb,
    TFunction<float(const TArray<float>&)> RefFunction,
    int32 FrameLength,
    int32 HopLength,
    TFunction<float(const TArray<float>&)> AggregateFunction
)
{
    FKokoroAudioTrimResult Result;
    
    // Python: non_silent = _signal_to_frame_nonsilent(...)
    TArray<bool> NonSilent = SignalToFrameNonsilent(
        AudioData, FrameLength, HopLength, TopDb, RefFunction, AggregateFunction);
    
    // Python: nonzero = np.flatnonzero(non_silent)
    TArray<int32> NonZero = ArrayFlatNonzero(NonSilent);
    
    int32 Start, End;
    
    if (NonZero.Num() > 0)
    {
        // Python: start = int(frames_to_samples(nonzero[0], hop_length=hop_length))
        Start = FramesToSamples(NonZero[0], HopLength);
        
        // Python: end = min(y.shape[-1], int(frames_to_samples(nonzero[-1] + 1, hop_length=hop_length)))
        End = FMath::Min(AudioData.Num(), FramesToSamples(NonZero.Last() + 1, HopLength));
    }
    else
    {
        // Python: start, end = 0, 0
        Start = 0;
        End = 0;
    }
    
    // Python: return y[..., start:end], np.asarray([start, end])
    Result.TrimmedAudio.Empty();
    if (End > Start)
    {
        Result.TrimmedAudio.Reserve(End - Start);
        for (int32 i = Start; i < End; ++i)
        {
            Result.TrimmedAudio.Add(AudioData[i]);
        }
    }
    
    Result.TrimIndices = {Start, End};
    Result.Error = EKokoroAudioTrimmerError::None;
    
    UE_LOG(LogKokoroAudioTrimmer, Log, 
        TEXT("Trimmed audio from %d to %d samples [%d, %d]"), 
        AudioData.Num(), Result.TrimmedAudio.Num(), Start, End);
    
    return Result;
}

// =============================================================================
// Private 헬퍼 함수들 (NumPy 동등 구현)
// =============================================================================

float UKokoroAudioTrimmer::ArrayMax(const TArray<float>& Array)
{
    if (Array.Num() == 0)
    {
        return 0.0f;
    }
    
    float MaxValue = Array[0];
    for (float Value : Array)
    {
        MaxValue = FMath::Max(MaxValue, Value);
    }
    
    return MaxValue;
}

TArray<float> UKokoroAudioTrimmer::ArrayAbs(const TArray<float>& Array)
{
    TArray<float> Result;
    Result.Reserve(Array.Num());
    
    for (float Value : Array)
    {
        Result.Add(FMath::Abs(Value));
    }
    
    return Result;
}

TArray<float> UKokoroAudioTrimmer::ArraySquare(const TArray<float>& Array)
{
    TArray<float> Result;
    Result.Reserve(Array.Num());
    
    for (float Value : Array)
    {
        Result.Add(Value * Value);
    }
    
    return Result;
}

TArray<float> UKokoroAudioTrimmer::ArraySqrt(const TArray<float>& Array)
{
    TArray<float> Result;
    Result.Reserve(Array.Num());
    
    for (float Value : Array)
    {
        Result.Add(FMath::Sqrt(FMath::Max(0.0f, Value)));
    }
    
    return Result;
}

TArray<float> UKokoroAudioTrimmer::ArrayLog10(const TArray<float>& Array)
{
    TArray<float> Result;
    Result.Reserve(Array.Num());
    
    for (float Value : Array)
    {
        Result.Add(FMath::LogX(10.0f, FMath::Max(1e-10f, Value)));
    }
    
    return Result;
}

float UKokoroAudioTrimmer::ArrayMean(const TArray<float>& Array)
{
    if (Array.Num() == 0)
    {
        return 0.0f;
    }
    
    float Sum = 0.0f;
    for (float Value : Array)
    {
        Sum += Value;
    }
    
    return Sum / static_cast<float>(Array.Num());
}

TArray<float> UKokoroAudioTrimmer::ArrayMaximum(const TArray<float>& Array1, const TArray<float>& Array2)
{
    TArray<float> Result;
    int32 MinNum = FMath::Min(Array1.Num(), Array2.Num());
    Result.Reserve(MinNum);
    
    for (int32 i = 0; i < MinNum; ++i)
    {
        Result.Add(FMath::Max(Array1[i], Array2[i]));
    }
    
    return Result;
}

TArray<float> UKokoroAudioTrimmer::ArrayMaximum(const TArray<float>& Array, float Value)
{
    TArray<float> Result;
    Result.Reserve(Array.Num());
    
    for (float ArrayValue : Array)
    {
        Result.Add(FMath::Max(ArrayValue, Value));
    }
    
    return Result;
}

TArray<int32> UKokoroAudioTrimmer::ArrayFlatNonzero(const TArray<bool>& BoolArray)
{
    TArray<int32> Result;
    
    for (int32 i = 0; i < BoolArray.Num(); ++i)
    {
        if (BoolArray[i])
        {
            Result.Add(i);
        }
    }
    
    return Result;
}

TArray<float> UKokoroAudioTrimmer::ArrayPad(const TArray<float>& Array, int32 PadLeft, int32 PadRight, float PadValue)
{
    TArray<float> Result;
    Result.Reserve(Array.Num() + PadLeft + PadRight);
    
    // 왼쪽 패딩
    for (int32 i = 0; i < PadLeft; ++i)
    {
        Result.Add(PadValue);
    }
    
    // 원본 배열
    for (float Value : Array)
    {
        Result.Add(Value);
    }
    
    // 오른쪽 패딩
    for (int32 i = 0; i < PadRight; ++i)
    {
        Result.Add(PadValue);
    }
    
    return Result;
}

FString UKokoroAudioTrimmer::GetErrorMessage(EKokoroAudioTrimmerError Error)
{
    switch (Error)
    {
        case EKokoroAudioTrimmerError::None:
            return TEXT("No error");
        case EKokoroAudioTrimmerError::InvalidParameter:
            return TEXT("Invalid parameter provided");
        case EKokoroAudioTrimmerError::InputTooShort:
            return TEXT("Input is too short for the given frame length");
        case EKokoroAudioTrimmerError::InvalidHopLength:
            return TEXT("Invalid hop length (must be >= 1)");
        case EKokoroAudioTrimmerError::InvalidAmin:
            return TEXT("Invalid amin (must be > 0)");
        case EKokoroAudioTrimmerError::InvalidTopDb:
            return TEXT("Invalid top_db (must be >= 0)");
        case EKokoroAudioTrimmerError::NoInputProvided:
            return TEXT("No input data provided");
        default:
            return TEXT("Unknown error");
    }
}