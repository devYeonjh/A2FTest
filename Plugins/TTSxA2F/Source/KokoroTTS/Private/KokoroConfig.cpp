#include "KokoroConfig.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "HAL/PlatformFilemanager.h"
#include "Misc/Paths.h"
#include "NNEModelData.h"

DEFINE_LOG_CATEGORY(LogKokoroConfig);

// 스마트 포인터를 사용한 vocab 캐시
static TSharedPtr<TMap<FString, int32>> CachedVocab;
static TWeakPtr<TMap<FString, int32>> WeakVocabCache;

// === 기존 Python 스타일 검증 (하위 호환성) ===
bool FKokoroConfig::Validate(FString& OutErrorMessage) const
{
    // Python과 동일한 순서로 검증: voices_path 먼저, 그다음 model_path

    // 음성 파일 검증 (Python 원본과 동일한 에러 메시지)
    if (!FPaths::FileExists(VoicesPath))
    {
        OutErrorMessage = FString::Printf(TEXT("Voices file not found at %s"), *VoicesPath);
        OutErrorMessage += TEXT("\nYou can download the voices file using the following command:");
        OutErrorMessage += TEXT("\nwget https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0/voices-v1.0.bin");
        return false;
    }

    // 모델 파일 검증 (NNE 모드가 아닌 경우에만)
    if (!IsNNEMode() && !FPaths::FileExists(ModelPath))
    {
        OutErrorMessage = FString::Printf(TEXT("Model file not found at %s"), *ModelPath);
        OutErrorMessage += TEXT("\nYou can download the model file from https://github.com/thewh1teagle/kokoro-onnx/releases");
        return false;
    }

    return true;
}

// === 새로운 UE5 스타일 검증 ===
bool FKokoroConfig::Validate() const
{
    // NNE 모드: ModelData 검증
    if (IsNNEMode())
    {
        if (!ModelData || !IsValid(ModelData.Get()))
        {
            return false;
        }
    }
    // 레거시 모드: ModelPath 검증
    else
    {
        if (!FPaths::FileExists(ModelPath))
        {
            return false;
        }
    }
    
    // VoicesPath 검증 (공통)
    FString ResolvedVoicesPath = ResolveFilePath(VoicesPath);
    return !ResolvedVoicesPath.IsEmpty();
}

// === 파일 경로 해결 (통합 구현) ===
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
    return FString();
}

// === 기존 Vocab 함수들 유지 ===
TSharedPtr<TMap<FString, int32>> GetVocab()
{
    // 캐시된 vocab이 있는지 확인
    if (TSharedPtr<TMap<FString, int32>> PinnedVocab = WeakVocabCache.Pin())
    {
        return PinnedVocab;
    }

    // config.json 파일 경로 찾기 (플러그인 Resources 폴더)
    TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TTSxA2F"));
    if (!Plugin.IsValid())
    {
        UE_LOG(LogKokoroConfig, Error, TEXT("TTSxA2F plugin not found"));
        return nullptr;
    }

    FString ConfigPath = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Resources"), TEXT("config.json"));
    
    // 파일 읽기
    FString JsonString;
    if (!FFileHelper::LoadFileToString(JsonString, *ConfigPath))
    {
        UE_LOG(LogKokoroConfig, Error, TEXT("Failed to load config.json from: %s"), *ConfigPath);
        return nullptr;
    }

    // JSON 파싱
    TSharedPtr<FJsonObject> JsonObject;
    TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
    if (!FJsonSerializer::Deserialize(Reader, JsonObject))
    {
        UE_LOG(LogKokoroConfig, Error, TEXT("Failed to parse config.json"));
        return nullptr;
    }

    // vocab 객체 추출
    const TSharedPtr<FJsonObject>* VocabObject;
    if (!JsonObject->TryGetObjectField(TEXT("vocab"), VocabObject))
    {
        UE_LOG(LogKokoroConfig, Error, TEXT("'vocab' field not found in config.json"));
        return nullptr;
    }

    // MakeShared로 vocab 딕셔너리 생성
    CachedVocab = MakeShared<TMap<FString, int32>>();
    
    for (const auto& Pair : (*VocabObject)->Values)
    {
        int32 Value;
        if (Pair.Value->TryGetNumber(Value))
        {
            CachedVocab->Add(Pair.Key, Value);
        }
        else
        {
            UE_LOG(LogKokoroConfig, Warning, TEXT("Invalid vocab value for key: %s"), *Pair.Key);
        }
    }

    // 약한 참조로 캐시 저장
    WeakVocabCache = CachedVocab;
    
    UE_LOG(LogKokoroConfig, Log, TEXT("Loaded vocab with %d entries"), CachedVocab->Num());
    
    return CachedVocab;
}

TSharedPtr<const TMap<FString, int32>> GetDefaultVocab()
{
    // 캐시된 vocab 확인
    if (TSharedPtr<TMap<FString, int32>> PinnedVocab = WeakVocabCache.Pin())
    {
        return PinnedVocab;
    }
    
    // 캐시가 없으면 새로 로드
    return GetVocab();
}