#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Templates/SharedPointer.h"

#include "KokoroTokenizer.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogKokoroTokenizer, Log, All);

// 전방 선언
class UEspeakNGWrapper;

/**
 * Kokoro 토크나이저 클래스 (Python tokenizer.py 완전 동등)
 * UHT 호환성을 위해 UObject 상속, 모든 메서드는 static
 * Blueprint 노출하지 않는 내부 유틸리티 클래스
 */
UCLASS()
class KOKOROTTS_API UKokoroTokenizer : public UObject
{
    GENERATED_BODY()

public:
    /**
     * Python normalize_text() 정적 메서드 완전 동등
     * 단순히 text.strip() 구현
     */
    static FString NormalizeText(const FString& Text);

    /**
     * Python tokenize() 메서드 완전 동등
     * 음소를 vocab 기반으로 토큰 ID 배열로 변환
     */
    static TArray<int32> Tokenize(const FString& Phonemes, const TMap<FString, int32>& Vocab);

    /**
     * Python phonemize() 메서드 완전 동등
     * 텍스트를 음소로 변환하고 vocab 필터링 적용
     */
    static FString Phonemize(const FString& Text, const FString& Lang = TEXT("en-us"), bool bNorm = true);

private:
    /**
     * Python의 vocab 필터링 로직
     * phonemes에서 vocab에 있는 문자만 유지
     */
    static FString FilterPhonemesWithVocab(const FString& Phonemes, const TMap<FString, int32>& Vocab);
}; 