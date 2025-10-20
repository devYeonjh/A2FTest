#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "EspeakNGWrapper.h"

DEFINE_LOG_CATEGORY(LogKokoroTTS);

class FKokoroTTSModule : public IModuleInterface
{
public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;
    
    // 핫 리로드 지원
    virtual bool SupportsDynamicReloading() override
    {
        return true;
    }
    
    // 게임 모듈 식별
    virtual bool IsGameModule() const override
    {
        return true;
    }

private:
    void InitializeEspeakNG();
    void ShutdownEspeakNG();
};

void FKokoroTTSModule::StartupModule()
{
    UE_LOG(LogKokoroTTS, Log, TEXT("KokoroTTS 모듈 시작"));
    
    InitializeEspeakNG();
}

void FKokoroTTSModule::ShutdownModule()
{
    UE_LOG(LogKokoroTTS, Log, TEXT("KokoroTTS 모듈 종료"));
    
    ShutdownEspeakNG();
}

void FKokoroTTSModule::InitializeEspeakNG()
{
#if WITH_ESPEAK_NG
    // 싱글톤을 즉시 생성하지 않고, 실제 사용 시점으로 연기
    // 이렇게 하면 UObject 시스템이 완전히 초기화된 후에 생성됨
    UE_LOG(LogKokoroTTS, Log, TEXT("EspeakNG 초기화 준비 완료 (Lazy Initialization)"));
#else
    UE_LOG(LogKokoroTTS, Warning, TEXT("EspeakNG가 이 빌드에서 사용할 수 없습니다"));
#endif
}

void FKokoroTTSModule::ShutdownEspeakNG()
{
#if WITH_ESPEAK_NG
    // 싱글톤이 생성되어 있는 경우에만 정리
    UEspeakNGWrapper* EspeakWrapper = UEspeakNGWrapper::GetInstance();
    if (IsValid(EspeakWrapper))
    {
        EspeakWrapper->Shutdown();
    }
    
    UEspeakNGWrapper::DestroySingleton();
    FEspeakNGManager::ShutdownLibrary();
    
    UE_LOG(LogKokoroTTS, Log, TEXT("EspeakNG 래퍼 정리 완료"));
#endif
}

IMPLEMENT_MODULE(FKokoroTTSModule, KokoroTTS) 