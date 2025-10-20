#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Misc/Paths.h"
#include "Templates/SharedPointer.h"
#include "EspeakNGWrapper.h"
#include "KokoroConfig.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogKokoroConfig, Log, All);

// 통합된 Kokoro 상수들
namespace KokoroConstants
{
    inline constexpr int32 MAX_PHONEME_LENGTH = 510;
    inline constexpr int32 SAMPLE_RATE = 24000;
    inline constexpr int32 STYLE_EMBEDDING_SIZE = 256;
}

// 하위 호환성을 위한 별칭
namespace KokoroConfigConstants = KokoroConstants;

// NNE 전방 선언
class UNNEModelData;

/**
 * 통합된 Kokoro Config 구조체
 * 기존 파일 경로 방식과 새로운 UE5 NNE 방식을 모두 지원
 */
USTRUCT(BlueprintType)
struct KOKOROTTS_API FKokoroConfig
{
    GENERATED_BODY()

    FKokoroConfig()
        : ModelPath(TEXT(""))
        , VoicesPath(TEXT("Models/voices-v1.0.bin"))
        , bUseEspeak(true)
        , ModelData(nullptr)
        , EspeakDataPath(TEXT(""))
        , SampleRate(KokoroConstants::SAMPLE_RATE)
    {
    }

    // 기존 Python 스타일 생성자 (하위 호환성)
    FKokoroConfig(const FString& InModelPath, const FString& InVoicesPath, bool bInUseEspeak = true)
        : ModelPath(InModelPath)
        , VoicesPath(InVoicesPath)
        , bUseEspeak(bInUseEspeak)
        , ModelData(nullptr)
        , EspeakDataPath(TEXT(""))
        , SampleRate(KokoroConstants::SAMPLE_RATE)
    {
    }

    // === 기존 파일 경로 기반 방식 (하위 호환성) ===
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kokoro Config|Legacy")
    FString ModelPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kokoro Config")
    FString VoicesPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kokoro Config")
    bool bUseEspeak;

    // === 새로운 UE5 NNE 방식 ===
    
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kokoro Config|NNE")
    TObjectPtr<UNNEModelData> ModelData;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kokoro Config")
    FString EspeakDataPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kokoro Config")
    int32 SampleRate;

    // === 검증 메서드들 ===
    
    // 기존 Python 스타일 검증 (하위 호환성)
    bool Validate(FString& OutErrorMessage) const;
    
    // 새로운 UE5 스타일 검증
    bool Validate() const;
    
    // 파일 경로 해결
    FString ResolveFilePath(const FString& RelativePath) const;
    
    // NNE 모드 확인
    bool IsNNEMode() const { return ModelData != nullptr; }
};

/**
 * Python의 get_vocab() 함수 구현
 * config.json에서 vocab 딕셔너리를 로드
 * 스마트 포인터로 캐시된 vocab 반환
 */
KOKOROTTS_API TSharedPtr<TMap<FString, int32>> GetVocab();

/**
 * Python의 DEFAULT_VOCAB 상수 구현
 * 정적으로 로드된 vocab 딕셔너리 반환
 * 약한 참조로 캐시 관리
 */
KOKOROTTS_API TSharedPtr<const TMap<FString, int32>> GetDefaultVocab();
