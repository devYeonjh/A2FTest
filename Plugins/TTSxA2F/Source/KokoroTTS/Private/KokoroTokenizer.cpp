#include "KokoroTokenizer.h"
#include "EspeakNGWrapper.h"
#include "KokoroConfig.h"

DEFINE_LOG_CATEGORY(LogKokoroTokenizer);

// Python normalize_text() 완전 동등 구현
// Python: return text.strip()
FString UKokoroTokenizer::NormalizeText(const FString& Text)
{
    if (Text.IsEmpty())
    {
        return Text;
    }
    
    // 앞쪽 공백 제거
    int32 StartIndex = 0;
    while (StartIndex < Text.Len() && FChar::IsWhitespace(Text[StartIndex]))
    {
        StartIndex++;
    }
    
    // 뒤쪽 공백 제거
    int32 EndIndex = Text.Len() - 1;
    while (EndIndex >= StartIndex && FChar::IsWhitespace(Text[EndIndex]))
    {
        EndIndex--;
    }
    
    // 공백만 있는 경우
    if (StartIndex > EndIndex)
    {
        return FString();
    }
    
    // 중간 부분 추출
    return Text.Mid(StartIndex, EndIndex - StartIndex + 1);
}

// Python tokenize() 완전 동등 구현
// Python: if len(phonemes) > MAX_PHONEME_LENGTH: raise ValueError(...)
// Python: return [i for i in map(self.vocab.get, phonemes) if i is not None]
TArray<int32> UKokoroTokenizer::Tokenize(const FString& Phonemes, const TMap<FString, int32>& Vocab)
{
    // Python 길이 검증
    if (Phonemes.Len() > KokoroConfigConstants::MAX_PHONEME_LENGTH)
    {
        UE_LOG(LogKokoroTokenizer, Error, 
            TEXT("Text is too long, must be less than %d phonemes (current: %d)"), 
            KokoroConfigConstants::MAX_PHONEME_LENGTH, Phonemes.Len());
        return TArray<int32>();
    }
    
    TArray<int32> TokenIds;
    
    // 문자별로 vocab에서 토큰 ID 찾기
    for (int32 i = 0; i < Phonemes.Len(); ++i)
    {
        FString Char = Phonemes.Mid(i, 1);
        if (const int32* TokenId = Vocab.Find(Char))
        {
            TokenIds.Add(*TokenId);
        }
    }
    
    return TokenIds;
}

// Python phonemize() 완전 동등 구현
// Python: phonemizer.phonemize() + vocab 필터링
FString UKokoroTokenizer::Phonemize(const FString& Text, const FString& Lang, bool bNorm)
{
    // 1. 텍스트 정규화 (Python: if norm: text = Tokenizer.normalize_text(text))
    FString ProcessedText = bNorm ? NormalizeText(Text) : Text;
    
    // 2. EspeakNG 싱글톤 인스턴스 가져오기
    UEspeakNGWrapper* EspeakWrapper = UEspeakNGWrapper::GetInstance();
    if (!EspeakWrapper)
    {
        UE_LOG(LogKokoroTokenizer, Error, TEXT("EspeakNG wrapper not available"));
        return FString();
    }
    
    // 3. EspeakNG로 음소 변환 (phonemizer.phonemize 동등)
    FEspeakNGPhonemeResult Result = EspeakWrapper->TextToPhonemes(ProcessedText, EEspeakNGPhonemeMode::IPA);
    
    if (Result.Status != EEspeakNGStatus::Success)
    {
        UE_LOG(LogKokoroTokenizer, Error, TEXT("Phonemization failed for text: %s"), *ProcessedText);
        return FString();
    }
    
    // 4. Vocab 가져오기
    TSharedPtr<const TMap<FString, int32>> VocabPtr = GetDefaultVocab();
    if (!VocabPtr.IsValid())
    {
        UE_LOG(LogKokoroTokenizer, Error, TEXT("Failed to load vocabulary"));
        return FString();
    }
    
    // 5. Python의 vocab 필터링 적용
    // Python: phonemes = "".join(filter(lambda p: p in self.vocab, phonemes))
    FString FilteredPhonemes = FilterPhonemesWithVocab(Result.Phonemes, *VocabPtr);
    
    return NormalizeText(FilteredPhonemes);
}

// Python의 vocab 필터링 로직 구현
// Python: "".join(filter(lambda p: p in self.vocab, phonemes))
FString UKokoroTokenizer::FilterPhonemesWithVocab(const FString& Phonemes, const TMap<FString, int32>& Vocab)
{
    FString FilteredResult;
    
    // 각 문자가 vocab에 있는지 확인하고 있으면 추가
    for (int32 i = 0; i < Phonemes.Len(); ++i)
    {
        FString Char = Phonemes.Mid(i, 1);
        if (Vocab.Contains(Char))
        {
            FilteredResult.AppendChar(Phonemes[i]);
        }
    }
    
    return FilteredResult;
} 