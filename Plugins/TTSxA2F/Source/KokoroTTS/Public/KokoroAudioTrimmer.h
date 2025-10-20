#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Templates/Function.h"
#include "KokoroAudioTrimmer.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogKokoroAudioTrimmer, Log, All);

/**
 * Python trim.py의 ParameterError 예외 클래스 동등 구현
 */
UENUM(BlueprintType)
enum class EKokoroAudioTrimmerError : uint8
{
    None            UMETA(DisplayName = "No Error"),
    InvalidParameter UMETA(DisplayName = "Invalid Parameter"),
    InputTooShort   UMETA(DisplayName = "Input Too Short"),
    InvalidHopLength UMETA(DisplayName = "Invalid Hop Length"),
    InvalidAmin     UMETA(DisplayName = "Invalid Amin"),
    InvalidTopDb    UMETA(DisplayName = "Invalid Top dB"),
    NoInputProvided UMETA(DisplayName = "No Input Provided")
};

/**
 * Python trim.py의 trim() 함수 결과 구조체
 */
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroAudioTrimResult
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trim Result")
    TArray<float> TrimmedAudio;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trim Result")
    TArray<int32> TrimIndices; // [start, end]

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trim Result")
    EKokoroAudioTrimmerError Error = EKokoroAudioTrimmerError::None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trim Result")
    FString ErrorMessage;

    FKokoroAudioTrimResult()
    {
        TrimmedAudio.Empty();
        TrimIndices = {0, 0};
        Error = EKokoroAudioTrimmerError::None;
        ErrorMessage = TEXT("");
    }
};

/**
 * 2차원 배열 데이터를 위한 헬퍼 구조체
 * TArray<TArray<float>> 대신 사용하여 UE5 리플렉션 시스템과 호환
 */
struct KOKOROTTS_API FKokoroFrameData
{
    TArray<float> FlattenedData;
    int32 NumFrames;
    int32 FrameLength;

    FKokoroFrameData()
        : NumFrames(0)
        , FrameLength(0)
    {
    }

    FKokoroFrameData(int32 InNumFrames, int32 InFrameLength)
        : NumFrames(InNumFrames)
        , FrameLength(InFrameLength)
    {
        FlattenedData.Reserve(NumFrames * FrameLength);
    }

    // 특정 프레임의 데이터 가져오기
    TArray<float> GetFrame(int32 FrameIndex) const
    {
        if (FrameIndex >= 0 && FrameIndex < NumFrames)
        {
            TArray<float> Frame;
            Frame.Reserve(FrameLength);
            int32 StartIndex = FrameIndex * FrameLength;
            for (int32 i = 0; i < FrameLength; ++i)
            {
                Frame.Add(FlattenedData[StartIndex + i]);
            }
            return Frame;
        }
        return TArray<float>();
    }

    // 프레임 추가
    void AddFrame(const TArray<float>& Frame)
    {
        if (Frame.Num() == FrameLength || (NumFrames == 0 && FrameLength == 0))
        {
            if (NumFrames == 0)
            {
                FrameLength = Frame.Num();
            }
            FlattenedData.Append(Frame);
            NumFrames++;
        }
    }

    // 프레임 개수 반환
    int32 Num() const
    {
        return NumFrames;
    }

    // 비어있는지 확인
    bool IsEmpty() const
    {
        return NumFrames == 0;
    }

    // 초기화
    void Reset()
    {
        FlattenedData.Reset();
        NumFrames = 0;
        FrameLength = 0;
    }
};

/**
 * Python trim.py의 rms() 함수 결과 구조체
 */
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroRMSResult
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RMS Result")
    TArray<float> RMSValues; // 단일 1차원 배열로 변경

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RMS Result")
    EKokoroAudioTrimmerError Error = EKokoroAudioTrimmerError::None;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RMS Result")
    FString ErrorMessage;

    FKokoroRMSResult()
    {
        RMSValues.Empty();
        Error = EKokoroAudioTrimmerError::None;
        ErrorMessage = TEXT("");
    }
};

/**
 * Kokoro 오디오 트리밍 클래스 (Python trim.py 완전 동등)
 * librosa의 trim() 함수와 관련 유틸리티 함수들을 UE5로 포팅
 * UHT 호환성을 위해 UObject 상속, 모든 메서드는 static
 */
UCLASS()
class KOKOROTTS_API UKokoroAudioTrimmer : public UObject
{
    GENERATED_BODY()

public:
    /**
     * Python abs2() 함수 완전 동등 구현
     * 복소수 또는 실수 배열의 제곱 크기 계산
     */
    static TArray<float> Abs2(const TArray<float>& InputArray);
    static TArray<float> Abs2Complex(const TArray<FVector2D>& ComplexArray);

    /**
     * Python frames_to_samples() 함수 완전 동등 구현
     * 프레임 인덱스를 오디오 샘플 인덱스로 변환
     */
    static TArray<int32> FramesToSamples(const TArray<int32>& Frames, int32 HopLength = 512, int32 NFft = -1);
    static int32 FramesToSamples(int32 Frame, int32 HopLength = 512, int32 NFft = -1);

    /**
     * Python power_to_db() 함수 완전 동등 구현
     * 파워 스펙트로그램을 데시벨(dB) 단위로 변환
     */
    static TArray<float> PowerToDb(
        const TArray<float>& PowerSpectrum,
        float RefValue = 1.0f,
        TFunction<float(const TArray<float>&)> RefFunction = nullptr,
        float Amin = 1e-10f,
        float TopDb = 80.0f
    );

    /**
     * Python amplitude_to_db() 함수 완전 동등 구현
     * 진폭 스펙트로그램을 데시벨(dB) 단위로 변환
     */
    static TArray<float> AmplitudeToDb(
        const TArray<float>& AmplitudeSpectrum,
        float RefValue = 1.0f,
        TFunction<float(const TArray<float>&)> RefFunction = nullptr,
        float Amin = 1e-5f,
        float TopDb = 80.0f
    );

    /**
     * Python frame() 함수 완전 동등 구현
     * 1D 배열을 겹치는 프레임으로 분할
     */
    static FKokoroFrameData Frame(
        const TArray<float>& InputArray,
        int32 FrameLength,
        int32 HopLength,
        int32 Axis = -1
    );

    /**
     * Python rms() 함수 완전 동등 구현
     * 각 프레임의 RMS (Root Mean Square) 값 계산
     */
    static FKokoroRMSResult RMS(
        const TArray<float>& AudioData,
        int32 FrameLength = 2048,
        int32 HopLength = 512,
        bool bCenter = true,
        float DefaultValue = 0.0f
    );

    /**
     * Python _signal_to_frame_nonsilent() 함수 완전 동등 구현
     * 각 프레임의 무음 여부 판정
     */
    static TArray<bool> SignalToFrameNonsilent(
        const TArray<float>& AudioData,
        int32 FrameLength = 2048,
        int32 HopLength = 512,
        float TopDb = 60.0f,
        TFunction<float(const TArray<float>&)> RefFunction = nullptr,
        TFunction<float(const TArray<float>&)> AggregateFunction = nullptr
    );

    /**
     * Python trim() 함수 완전 동등 구현
     * 오디오 신호의 앞뒤 무음 구간 제거
     */
    static FKokoroAudioTrimResult Trim(
        const TArray<float>& AudioData,
        float TopDb = 60.0f,
        TFunction<float(const TArray<float>&)> RefFunction = nullptr,
        int32 FrameLength = 2048,
        int32 HopLength = 512,
        TFunction<float(const TArray<float>&)> AggregateFunction = nullptr
    );

private:
    /**
     * 배열의 최대값 계산 (np.max 동등)
     */
    static float ArrayMax(const TArray<float>& Array);

    /**
     * 배열의 절댓값 계산 (np.abs 동등)
     */
    static TArray<float> ArrayAbs(const TArray<float>& Array);

    /**
     * 배열의 제곱 계산 (np.square 동등)
     */
    static TArray<float> ArraySquare(const TArray<float>& Array);

    /**
     * 배열의 제곱근 계산 (np.sqrt 동등)
     */
    static TArray<float> ArraySqrt(const TArray<float>& Array);

    /**
     * 배열의 log10 계산 (np.log10 동등)
     */
    static TArray<float> ArrayLog10(const TArray<float>& Array);

    /**
     * 배열의 평균값 계산 (np.mean 동등)
     */
    static float ArrayMean(const TArray<float>& Array);

    /**
     * 배열의 최대값과 최소값 중 큰 값 선택 (np.maximum 동등)
     */
    static TArray<float> ArrayMaximum(const TArray<float>& Array1, const TArray<float>& Array2);
    static TArray<float> ArrayMaximum(const TArray<float>& Array, float Value);

    /**
     * 배열에서 0이 아닌 인덱스 찾기 (np.flatnonzero 동등)
     */
    static TArray<int32> ArrayFlatNonzero(const TArray<bool>& BoolArray);

    /**
     * 배열 패딩 (np.pad 동등)
     */
    static TArray<float> ArrayPad(const TArray<float>& Array, int32 PadLeft, int32 PadRight, float PadValue = 0.0f);

    /**
     * 에러 메시지 생성 헬퍼
     */
    static FString GetErrorMessage(EKokoroAudioTrimmerError Error);
};