#include "KokoroTTS.h"
#include "KokoroTokenizer.h"
#include "KokoroAudioPlayer.h"
#include "KokoroNNEInterface.h"
#include "KokoroStreamingManager.h"
#include "HAL/PlatformFilemanager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tasks/Task.h"
#include "Async/TaskGraphInterfaces.h"

// 로깅 카테고리 정의
DEFINE_LOG_CATEGORY(LogKokoro);


// =============================================================================
// 유틸리티 함수들
// =============================================================================

FString UKokoro::TrimWhitespace(const FString& Text)
{
    if (Text.IsEmpty()) return Text;
    
    int32 StartIndex = 0;
    while (StartIndex < Text.Len() && FChar::IsWhitespace(Text[StartIndex]))
        StartIndex++;
    
    int32 EndIndex = Text.Len() - 1;
    while (EndIndex >= StartIndex && FChar::IsWhitespace(Text[EndIndex]))
        EndIndex--;
    
    if (StartIndex > EndIndex) return FString();
    return Text.Mid(StartIndex, EndIndex - StartIndex + 1);
}

// =============================================================================
// FKokoroConfig 구현 (Python KoKoroConfig 동일)
// =============================================================================

bool FKokoroConfig::Validate() const
{
    // ModelData 검증
    if (!ModelData || !IsValid(ModelData.Get()))
    {
        UE_LOG(LogKokoro, Error, TEXT("ModelData is null or invalid"));
        return false;
    }
    
    UE_LOG(LogKokoro, Log, TEXT("ModelData validation successful"));
    
    // VoicesPath 검증
    FString ResolvedVoicesPath = ResolveFilePath(VoicesPath);
    if (ResolvedVoicesPath.IsEmpty())
    {
        UE_LOG(LogKokoro, Error, TEXT("Voices file not found. Tried: %s"), *VoicesPath);
        return false;
    }
    
    UE_LOG(LogKokoro, Log, TEXT("Files validated - ModelData: %s, Voices: %s"), 
           *ModelData.Get()->GetName(), *ResolvedVoicesPath);
    return true;
}

FString FKokoroConfig::ResolveFilePath(const FString& RelativePath) const
{
    IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
    
    // 1. 절대 경로인 경우 그대로 확인
    if (FPaths::IsRelative(RelativePath) == false)
    {
        if (PlatformFile.FileExists(*RelativePath))
        {
            return RelativePath;
        }
    }
    
    // 2. 프로젝트 Content 디렉토리 기준
    FString ContentPath = FPaths::Combine(FPaths::ProjectContentDir(), RelativePath);
    ContentPath = FPaths::ConvertRelativePathToFull(ContentPath);
    if (PlatformFile.FileExists(*ContentPath))
    {
        return ContentPath;
    }
    
    // 3. 플러그인 Content 디렉토리 기준  
    FString PluginContentPath = FPaths::Combine(FPaths::ProjectPluginsDir(), 
        TEXT("TTSxA2F/Content"), RelativePath);
    PluginContentPath = FPaths::ConvertRelativePathToFull(PluginContentPath);
    if (PlatformFile.FileExists(*PluginContentPath))
    {
        return PluginContentPath;
    }
    
    // 4. 플러그인 Resources 디렉토리 기준
    FString PluginResourcesPath = FPaths::Combine(FPaths::ProjectPluginsDir(), 
        TEXT("TTSxA2F/Resources"), RelativePath);
    PluginResourcesPath = FPaths::ConvertRelativePathToFull(PluginResourcesPath);
    if (PlatformFile.FileExists(*PluginResourcesPath))
    {
        return PluginResourcesPath;
    }
    
    // 5. 프로젝트 루트 기준
    FString ProjectRootPath = FPaths::Combine(FPaths::ProjectDir(), RelativePath);
    ProjectRootPath = FPaths::ConvertRelativePathToFull(ProjectRootPath);
    if (PlatformFile.FileExists(*ProjectRootPath))
    {
        return ProjectRootPath;
    }
    
    // 모든 위치에서 찾을 수 없음
    UE_LOG(LogKokoro, Warning, TEXT("File search failed in locations:"));
    UE_LOG(LogKokoro, Warning, TEXT("  - Content: %s"), *ContentPath);
    UE_LOG(LogKokoro, Warning, TEXT("  - Plugin Content: %s"), *PluginContentPath);
    UE_LOG(LogKokoro, Warning, TEXT("  - Plugin Resources: %s"), *PluginResourcesPath);
    UE_LOG(LogKokoro, Warning, TEXT("  - Project Root: %s"), *ProjectRootPath);
    
    return FString();
}

// =============================================================================
// UKokoro 구현 (컴포넌트 기반 아키텍처)
// =============================================================================

UKokoro::UKokoro()
{
    bIsInitialized = false;
    
    // 컴포넌트 초기화
    Tokenizer = nullptr;
    AudioPlayer = nullptr;
    NNEInterface = nullptr;
    StreamingManager = nullptr;
}

bool UKokoro::Initialize(UNNEModelData* InModelData, const FString& InVoicesPath)
{
    UE_LOG(LogKokoro, Log, TEXT("Initializing Kokoro TTS with component-based architecture..."));
    
    if (bIsInitialized)
    {
        UE_LOG(LogKokoro, Warning, TEXT("Already initialized"));
        return true;
    }
    
    // 설정 업데이트
    Config.ModelData = InModelData;
    Config.VoicesPath = InVoicesPath;
    
    // 1. 설정 검증
    if (!Config.Validate())
    {
        UE_LOG(LogKokoro, Error, TEXT("Configuration validation failed"));
        return false;
    }
    
    // 2. 컴포넌트 초기화
    if (!InitializeComponents())
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to initialize components"));
        return false;
    }
    
    // 3. Voices 로딩
    if (!LoadVoices())
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to load voices"));
        return false;
    }
    
    bIsInitialized = true;
    UE_LOG(LogKokoro, Log, TEXT("✅ Kokoro TTS initialization completed successfully"));
    return true;
}

void UKokoro::Shutdown()
{
    UE_LOG(LogKokoro, Log, TEXT("Shutting down Kokoro TTS..."));
    
    if (!bIsInitialized)
    {
        return;
    }
    
    // 스트리밍 취소
    CancelAllStreams();
    
    // 컴포넌트 정리
    if (StreamingManager)
    {
        StreamingManager->Shutdown();
        StreamingManager = nullptr;
    }
    
    if (NNEInterface)
    {
        NNEInterface->Shutdown();
        NNEInterface = nullptr;
    }
    
    if (AudioPlayer)
    {
        AudioPlayer->Shutdown();
        AudioPlayer = nullptr;
    }
    
    Tokenizer = nullptr;
    
    // 데이터 정리
    {
        FScopeLock Lock(&VoicesDataCriticalSection);
        VoicesData.Empty();
    }
    
    bIsInitialized = false;
    UE_LOG(LogKokoro, Log, TEXT("✅ Kokoro TTS shutdown completed"));
}

bool UKokoro::InitializeAudioPlayer(UObject* WorldContextObject)
{
    if (!bIsInitialized)
    {
        UE_LOG(LogKokoro, Error, TEXT("Kokoro TTS not initialized"));
        return false;
    }
    
    if (!AudioPlayer)
    {
        UE_LOG(LogKokoro, Error, TEXT("AudioPlayer component not available"));
        return false;
    }
    
    bool bSuccess = AudioPlayer->Initialize(WorldContextObject);
    if (bSuccess)
    {
        UE_LOG(LogKokoro, Log, TEXT("✅ AudioPlayer initialized with world context"));
    }
    else
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to initialize AudioPlayer with world context"));
    }
    
    return bSuccess;
}

FKokoroAudioResult UKokoro::Create(const FString& Text, const FString& Voice, float Speed)
{
    FKokoroAudioResult Result;
    
    if (!bIsInitialized)
    {
        Result.ErrorMessage = TEXT("Kokoro TTS not initialized");
        return Result;
    }
    
    // 입력 검증
    if (Speed < 0.5f || Speed > 2.0f)
    {
        Result.ErrorMessage = TEXT("Speed should be between 0.5 and 2.0");
        return Result;
    }
    
    // 음성 검증
    {
        FScopeLock Lock(&VoicesDataCriticalSection);
        if (!VoicesData.Contains(Voice))
        {
            UE_LOG(LogKokoro, Error, TEXT("Voice '%s' not found in available voices"), *Voice);
        Result.ErrorMessage = FString::Printf(TEXT("Voice %s not found in available voices"), *Voice);
        return Result;
    }
    }
    
    // 음소 변환
    FString Phonemes = Tokenizer->Phonemize(Text, TEXT("en-us"));
    
    // 음소 분할
    TArray<FString> BatchedPhonemes = SplitPhonemes(Phonemes, TEXT("en-us"));
    
    // 배치 처리
    TArray<TArray<float>> AudioParts;
    for (const FString& PhonemeChunk : BatchedPhonemes)
    {
        TArray<FString> PhonemeTokens;
        PhonemeTokens.Add(PhonemeChunk);
        
        FKokoroAudioResult ChunkResult = CreateAudio(PhonemeTokens, Voice, Speed);
        if (!ChunkResult.bSuccess)
        {
            Result.ErrorMessage = ChunkResult.ErrorMessage;
            return Result;
        }
        
        AudioParts.Add(ChunkResult.AudioSamples);
    }
    
    // 오디오 결합
    Result.AudioSamples.Empty();
    for (const TArray<float>& Part : AudioParts)
    {
        Result.AudioSamples.Append(Part);
    }
    
    Result.SampleRate = KokoroConstants::SAMPLE_RATE;
    Result.bSuccess = true;
    
    UE_LOG(LogKokoro, Log, TEXT("✅ Created audio with %d samples"), Result.AudioSamples.Num());
    return Result;
}

// =============================================================================
// 스트리밍 API (UE5.5 Tasks System 기반)
// =============================================================================

FGuid UKokoro::CreateStream(const FString& Text, const FString& Voice, float Speed)
{
    if (!bIsInitialized || !StreamingManager)
    {
        UE_LOG(LogKokoro, Error, TEXT("CreateStream failed: System not initialized"));
        return FGuid();
    }
    
    UE_LOG(LogKokoro, Log, TEXT("Starting stream: text='%s', voice='%s', speed=%.2f"), 
           *Text.Left(50), *Voice, Speed);
    
    return StreamingManager->StartStreaming(Text, Voice, Speed);
}

bool UKokoro::CancelStream(const FGuid& StreamId)
{
    if (!StreamingManager)
    {
        UE_LOG(LogKokoro, Error, TEXT("CancelStream failed: StreamingManager not available"));
        return false;
    }
    
    return StreamingManager->CancelStreaming(StreamId);
}

void UKokoro::CancelAllStreams()
{
    if (StreamingManager)
    {
        StreamingManager->CancelAllStreaming();
    }
}

// =============================================================================
// 스트리밍 상태 조회
// =============================================================================

bool UKokoro::IsStreaming() const
{
    return GetActiveStreamCount() > 0;
}

int32 UKokoro::GetActiveStreamCount() const
{
    if (StreamingManager)
    {
        return StreamingManager->GetActiveSessionCount();
    }
    return 0;
}

TArray<FGuid> UKokoro::GetActiveStreamIds() const
{
    if (StreamingManager)
    {
        return StreamingManager->GetActiveSessionIds();
    }
    return TArray<FGuid>();
}

TArray<FString> UKokoro::GetVoices() const
{
    FScopeLock Lock(&VoicesDataCriticalSection);
    
    TArray<FString> VoiceNames;
    VoicesData.GetKeys(VoiceNames);
    VoiceNames.Sort();
    
    UE_LOG(LogKokoro, Log, TEXT("GetVoices() returning %d voices"), VoiceNames.Num());
    return VoiceNames;
}

TArray<float> UKokoro::GetVoiceStyle(const FString& Voice, int32 TokenLength) const
{
    FScopeLock Lock(&VoicesDataCriticalSection);
    
    if (!VoicesData.Contains(Voice))
    {
        return TArray<float>();
    }
    
    const TArray<float>& VoiceData = VoicesData[Voice];
    
    // 토큰 길이에 따른 스타일 임베딩 추출
    int32 StartIndex = TokenLength * KokoroConstants::STYLE_EMBEDDING_SIZE;
    int32 EndIndex = StartIndex + KokoroConstants::STYLE_EMBEDDING_SIZE;
    
    TArray<float> Result;
    for (int32 i = StartIndex; i < EndIndex && i < VoiceData.Num(); ++i)
    {
        Result.Add(VoiceData[i]);
    }
    
    return Result;
}

bool UKokoro::PlayAudio(const TArray<float>& AudioData, int32 SampleRate)
{
    if (!AudioPlayer || !AudioPlayer->IsInitialized())
    {
        UE_LOG(LogKokoro, Error, TEXT("AudioPlayer not initialized"));
        return false;
    }
    
    return AudioPlayer->PlayAudio(AudioData, SampleRate);
}

void UKokoro::StopAudio()
{
    if (AudioPlayer)
    {
        AudioPlayer->StopAudio();
    }
}

void UKokoro::SetVolume(float Volume)
{
    if (AudioPlayer)
    {
        AudioPlayer->SetVolume(Volume);
    }
}

bool UKokoro::IsPlaying() const
{
    if (AudioPlayer)
    {
        return AudioPlayer->IsPlaying();
    }
    return false;
}

// =============================================================================
// Protected 메서드들 (내부 헬퍼)
// =============================================================================

bool UKokoro::InitializeComponents()
{
    UE_LOG(LogKokoro, Log, TEXT("Initializing components..."));
    
    // 1. Tokenizer 초기화
    if (!Tokenizer)
    {
        Tokenizer = NewObject<UKokoroTokenizer>(this);
    }
    
    bool bTokenizerInit = Tokenizer->Initialize(Config.EspeakDataPath);
    if (!bTokenizerInit)
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to initialize Tokenizer"));
        return false;
    }
    
    // 2. NNE Interface 초기화
    if (!NNEInterface)
    {
        NNEInterface = NewObject<UKokoroNNEInterface>(this);
    }
    
    bool bNNEInit = NNEInterface->Initialize(Config.ModelData);
    if (!bNNEInit)
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to initialize NNE Interface"));
        return false;
    }
    
    // 3. AudioPlayer 생성 (초기화는 나중에 월드 컨텍스트와 함께)
    if (!AudioPlayer)
    {
        AudioPlayer = NewObject<UKokoroAudioPlayer>(this);
        UE_LOG(LogKokoro, Log, TEXT("AudioPlayer created (initialize later with world context)"));
    }
    
    // 4. StreamingManager 초기화
    if (!StreamingManager)
    {
        StreamingManager = NewObject<UKokoroStreamingManager>(this);
    }
    
    bool bStreamingInit = StreamingManager->Initialize(this);
    if (!bStreamingInit)
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to initialize StreamingManager"));
        return false;
    }
    
    // 스트리밍 이벤트 델리게이트 연결
    SetupStreamingDelegates();
    
    UE_LOG(LogKokoro, Log, TEXT("✅ Components initialized successfully"));
    return true;
}

void UKokoro::SetupStreamingDelegates()
{
    if (!StreamingManager)
    {
        return;
    }
    
    UE_LOG(LogKokoro, Log, TEXT("Setting up streaming delegates..."));
    
    // 청크 처리 완료 이벤트
    StreamingManager->OnChunkProcessed.AddLambda([this](int32 ChunkIndex, const TArray<float>& AudioData)
    {
        UE_LOG(LogKokoro, VeryVerbose, TEXT("Chunk %d processed: %d samples"), ChunkIndex, AudioData.Num());
        
        // 델리게이트로 전달
        OnAudioChunk.Broadcast(AudioData);
        
        // AudioPlayer가 있으면 스트리밍 재생
        if (AudioPlayer && AudioPlayer->IsInitialized())
        {
            AudioPlayer->PlayStreamingChunk(AudioData, KokoroConstants::SAMPLE_RATE);
        }
    });
    
    // 스트리밍 진행률 이벤트
    StreamingManager->OnStreamingProgress.AddLambda([this](int32 ProcessedChunks, int32 TotalChunks, float Progress)
    {
        UE_LOG(LogKokoro, VeryVerbose, TEXT("Streaming progress: %d/%d (%.1f%%)"), 
               ProcessedChunks, TotalChunks, Progress * 100.0f);
    });
    
    // 스트리밍 에러 이벤트
    StreamingManager->OnStreamingError.AddLambda([this](int32 ChunkIndex, const FString& ErrorMessage)
    {
        UE_LOG(LogKokoro, Warning, TEXT("Streaming error at chunk %d: %s"), ChunkIndex, *ErrorMessage);
    });
    
    // 스트리밍 완료 이벤트
    StreamingManager->OnStreamingComplete.AddLambda([this](bool bSuccess)
    {
        UE_LOG(LogKokoro, Log, TEXT("Streaming completed: %s"), bSuccess ? TEXT("Success") : TEXT("Failed"));
        
        // 델리게이트로 전달
        OnStreamComplete.Broadcast(bSuccess);
        
        // AudioPlayer 스트리밍 종료
        if (AudioPlayer)
        {
            AudioPlayer->FinishStreamingPlayback();
        }
    });
    
    UE_LOG(LogKokoro, Log, TEXT("✅ Streaming delegates configured"));
}

FKokoroAudioResult UKokoro::CreateAudio(const TArray<FString>& Tokens, const FString& Voice, float Speed)
{
    FKokoroAudioResult Result;
    
    if (Tokens.Num() == 0)
    {
        Result.ErrorMessage = TEXT("No tokens provided");
        return Result;
    }
    
    // 토큰들을 하나의 문자열로 결합
    FString CombinedText = FString::Join(Tokens, TEXT(" "));
    
    // 길이 체크
    if (CombinedText.Len() > KokoroConstants::MAX_PHONEME_LENGTH)
    {
        UE_LOG(LogKokoro, Warning, TEXT("Combined text is too long, truncating to %d"), 
               KokoroConstants::MAX_PHONEME_LENGTH);
        CombinedText = CombinedText.Left(KokoroConstants::MAX_PHONEME_LENGTH);
    }
    
    // 토큰화 (KokoroConfig의 GetVocab 사용)
    TSharedPtr<TMap<FString, int32>> Vocab = GetVocab();
    if (!Vocab.IsValid())
    {
        Result.ErrorMessage = TEXT("Failed to load vocabulary");
        return Result;
    }
    
    TArray<int32> TokenizedText = Tokenizer->Tokenize(CombinedText, *Vocab);
    
    // 음성 임베딩 가져오기
    TArray<float> VoiceEmbedding = GetVoiceStyle(Voice, TokenizedText.Num());
    
    // 패딩 추가
    TArray<int64> PaddedTokens;
    PaddedTokens.Add(0); // start token
    for (int32 Token : TokenizedText)
    {
        PaddedTokens.Add(static_cast<int64>(Token));
    }
    PaddedTokens.Add(0); // end token
    
    // NNE 추론 요청 구성
    FKokoroInferenceRequest InferenceRequest;
    InferenceRequest.InputTokens = PaddedTokens;
    InferenceRequest.VoiceEmbedding = VoiceEmbedding;
    InferenceRequest.Speed = Speed;
    
    // NNE 인터페이스로 추론 실행
    if (NNEInterface && NNEInterface->IsInitialized())
    {
        FKokoroInferenceResult InferenceResult = NNEInterface->RunInference(InferenceRequest);
        
        if (InferenceResult.bSuccess)
        {
            Result.bSuccess = true;
            Result.AudioSamples = MoveTemp(InferenceResult.AudioSamples);
            Result.SampleRate = InferenceResult.SampleRate;
        }
        else
        {
            Result.ErrorMessage = InferenceResult.ErrorMessage;
        }
    }
    else
    {
        Result.ErrorMessage = TEXT("NNE Interface not available");
    }
    
    return Result;
}

TArray<FString> UKokoro::SplitPhonemes(const FString& Text, const FString& Language)
{
    TArray<FString> Result;
    
    // 정규표현식 분할 모방
    TArray<FString> Parts;
    FString CurrentPart = TEXT("");
    
    for (int32 i = 0; i < Text.Len(); ++i)
    {
        TCHAR Char = Text[i];
        
        if (Char == TEXT('.') || Char == TEXT(',') || Char == TEXT('!') || 
            Char == TEXT('?') || Char == TEXT(';'))
        {
            if (!CurrentPart.IsEmpty())
            {
                Parts.Add(TrimWhitespace(CurrentPart));
                CurrentPart = TEXT("");
            }
            Parts.Add(FString(1, &Char));
        }
        else
        {
            CurrentPart += Char;
        }
    }
    
    if (!CurrentPart.IsEmpty())
    {
        Parts.Add(TrimWhitespace(CurrentPart));
    }
    
    // 배치 로직
    TArray<FString> BatchedPhonemes;
    FString CurrentBatch = TEXT("");
    
    for (const FString& Part : Parts)
    {
        if (Part.IsEmpty()) continue;
        
        if (CurrentBatch.Len() + Part.Len() + 1 >= KokoroConstants::MAX_PHONEME_LENGTH)
        {
            if (!CurrentBatch.IsEmpty())
            {
                BatchedPhonemes.Add(TrimWhitespace(CurrentBatch));
                CurrentBatch = Part;
            }
        }
        else
        {
            if (Part == TEXT(".") || Part == TEXT(",") || Part == TEXT("!") || 
                Part == TEXT("?") || Part == TEXT(";"))
            {
                CurrentBatch += Part;
            }
            else
            {
                if (!CurrentBatch.IsEmpty())
                {
                    CurrentBatch += TEXT(" ");
                }
                CurrentBatch += Part;
            }
        }
    }
    
    if (!CurrentBatch.IsEmpty())
    {
        BatchedPhonemes.Add(TrimWhitespace(CurrentBatch));
    }
    
    return BatchedPhonemes;
}

// =============================================================================
// 구현 노트: CreateStreamAsync와 ProcessChunkAsync는 UKokoroStreamingManager로 이동됨
// 이제 모든 스트리밍 처리는 UE5.5 Tasks System 기반의 StreamingManager에서 처리됨
// =============================================================================

// =============================================================================
// 파일 로딩 메서드들 (기존 코드 유지)
// =============================================================================


bool UKokoro::LoadVoices()
{
    FScopeLock Lock(&VoicesDataCriticalSection);
    
    // 파일 경로 해결
    FString ConvertedVoicesPath = Config.ResolveFilePath(TEXT("Models/voices_converted.bin"));
    FString ResolvedVoicesPath;
    
    if (!ConvertedVoicesPath.IsEmpty())
    {
        ResolvedVoicesPath = ConvertedVoicesPath;
        UE_LOG(LogKokoro, Log, TEXT("Using converted voices file: %s"), *ResolvedVoicesPath);
    }
    else
    {
        ResolvedVoicesPath = Config.ResolveFilePath(Config.VoicesPath);
        if (ResolvedVoicesPath.IsEmpty())
        {
            UE_LOG(LogKokoro, Error, TEXT("Cannot resolve voices file path: %s"), *Config.VoicesPath);
            return false;
        }
        UE_LOG(LogKokoro, Warning, TEXT("Using original file: %s"), *ResolvedVoicesPath);
    }
    
    // 바이너리 파일 로딩
    TArray<uint8> BinaryData;
    if (!FFileHelper::LoadFileToArray(BinaryData, *ResolvedVoicesPath))
    {
        UE_LOG(LogKokoro, Error, TEXT("Failed to load voices file: %s"), *ResolvedVoicesPath);
        return false;
    }
    
    UE_LOG(LogKokoro, Log, TEXT("✅ Loaded voices file: %s (%d bytes)"), 
           *ResolvedVoicesPath, BinaryData.Num());
    
    // KOKT 포맷만 지원
    if (BinaryData.Num() >= 4 && 
        BinaryData[0] == 'K' && BinaryData[1] == 'O' && 
        BinaryData[2] == 'K' && BinaryData[3] == 'T')
    {
        return LoadVoicesFromKOKTFormat(BinaryData);
    }
    else
    {
        UE_LOG(LogKokoro, Error, TEXT("Only KOKT format is supported. Please convert your voices file to KOKT format."));
        return false;
    }
}

bool UKokoro::LoadVoicesFromKOKTFormat(const TArray<uint8>& BinaryData)
{
    // KOKT 포맷 파싱 (기존 구현 유지)
    if (BinaryData.Num() < 32)
    {
        UE_LOG(LogKokoro, Error, TEXT("KOKT file too small for header"));
        return false;
    }
    
    const uint8* DataPtr = BinaryData.GetData();
    int32 Offset = 4; // Skip magic
    
    const uint32* IntPtr = reinterpret_cast<const uint32*>(DataPtr + Offset);
    int32 Version = static_cast<int32>(*IntPtr++);
    int32 VoiceCount = static_cast<int32>(*IntPtr++);
    int32 MaxPhonemeLength = static_cast<int32>(*IntPtr++);
    int32 StyleEmbeddingSize = static_cast<int32>(*IntPtr++);
    Offset += 20;
    
    UE_LOG(LogKokoro, Log, TEXT("KOKT Header - Version: %d, Voices: %d, MaxPhoneme: %d, EmbeddingSize: %d"), 
           Version, VoiceCount, MaxPhonemeLength, StyleEmbeddingSize);
    
    if (Version != 1 || MaxPhonemeLength != KokoroConstants::MAX_PHONEME_LENGTH || 
        StyleEmbeddingSize != KokoroConstants::STYLE_EMBEDDING_SIZE)
    {
        UE_LOG(LogKokoro, Error, TEXT("KOKT format mismatch"));
        return false;
    }
    
    // Voice names 및 data 로딩 (기존 구현과 동일한 로직)
    TArray<FString> ValidVoiceNames;
    
    // Voice name table 읽기
    for (int32 i = 0; i < VoiceCount; ++i)
    {
        if (Offset + 4 > BinaryData.Num())
        {
            break;
        }
        
        int32 NameLength = static_cast<int32>(*reinterpret_cast<const uint32*>(DataPtr + Offset));
        Offset += 4;
        
        if (NameLength > 0 && NameLength <= 256 && Offset + NameLength <= BinaryData.Num())
        {
            TArray<char> TempBuffer;
            TempBuffer.SetNumZeroed(NameLength + 1);
            FMemory::Memcpy(TempBuffer.GetData(), DataPtr + Offset, NameLength);
            
            FString VoiceName = FString(UTF8_TO_TCHAR(TempBuffer.GetData()));
            VoiceName = TrimWhitespace(VoiceName);
            
            if (!VoiceName.IsEmpty())
            {
                ValidVoiceNames.Add(VoiceName);
                UE_LOG(LogKokoro, Log, TEXT("🎤 Voice %d: '%s'"), i, *VoiceName);
            }
        }
        
        Offset += NameLength;
    }
    
    // Voice data 로딩
    int32 VoiceDataSize = MaxPhonemeLength * StyleEmbeddingSize * sizeof(float);
    VoicesData.Empty();
    
    for (int32 i = 0; i < ValidVoiceNames.Num() && i < VoiceCount; ++i)
    {
        int32 DataOffset = Offset + (i * VoiceDataSize);
        if (DataOffset + VoiceDataSize <= BinaryData.Num())
        {
        TArray<float> VoiceEmbedding;
        VoiceEmbedding.SetNumUninitialized(MaxPhonemeLength * StyleEmbeddingSize);
        
            const float* FloatData = reinterpret_cast<const float*>(DataPtr + DataOffset);
        for (int32 j = 0; j < VoiceEmbedding.Num(); ++j)
        {
            VoiceEmbedding[j] = FloatData[j];
        }
        
            VoicesData.Add(ValidVoiceNames[i], VoiceEmbedding);
        }
    }
    
    UE_LOG(LogKokoro, Log, TEXT("✅ Successfully loaded %d voices from KOKT format"), ValidVoiceNames.Num());
    return true;
}


// UKokoro 구현 완료 - 모듈 정의는 KokoroTTSModule.cpp에서 관리됨 