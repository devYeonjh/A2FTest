using System;
using System.IO;
using UnrealBuildTool;

public class EspeakNG : ModuleRules
{
    public EspeakNG(ReadOnlyTargetRules Target) : base(Target)
    {
        Type = ModuleType.External;
        
        // Windows 플랫폼만 지원 (메모리 기반 플랫폼 제한)
        if (Target.Platform != UnrealTargetPlatform.Win64)
        {
            throw new BuildException("EspeakNG is only supported on Windows platform.");
        }
        
        // 플랫폼별 컴파일 정의
        PublicDefinitions.Add("WITH_ESPEAK_NG=1");
        
        // 헤더 경로 추가
        PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "Include"));
        
        // 윈도우 플랫폼별 라이브러리 경로
        string PlatformName = Target.Platform.ToString();
        string LibraryPath = Path.Combine(ModuleDirectory, "Lib", PlatformName);
        
        if (!Directory.Exists(LibraryPath))
        {
            throw new BuildException($"Library directory not found: {LibraryPath}");
        }
        
        // 정적 라이브러리 추가
        string StaticLibPath = Path.Combine(LibraryPath, "libespeak-ng.lib");
        if (File.Exists(StaticLibPath))
        {
            PublicAdditionalLibraries.Add(StaticLibPath);
        }
        else
        {
            throw new BuildException($"Required library file not found: {StaticLibPath}");
        }
        
        // 동적 라이브러리 런타임 의존성 추가 (개선된 방식)
        string DLLPath = Path.Combine(LibraryPath, "libespeak-ng.dll");
        if (File.Exists(DLLPath))
        {
            // 올바른 타겟 경로 사용 및 스테이징 타입 지정
            RuntimeDependencies.Add("$(TargetOutputDir)/libespeak-ng.dll", DLLPath, StagedFileType.NonUFS);
            
            // DLL 지연 로딩 설정 (성능 최적화)
            PublicDelayLoadDLLs.Add("libespeak-ng.dll");
        }
        else
        {
            throw new BuildException($"Required DLL file not found: {DLLPath}");
        }
        
        // EspeakNG 데이터 경로 처리 (개선된 방식)
        string DataPath = Path.Combine(ModuleDirectory, "Data");
        if (Directory.Exists(DataPath))
        {
            // 런타임 상대 경로 사용 (절대 경로 하드코딩 제거)
            PublicDefinitions.Add("ESPEAK_NG_DATA_PATH=\"espeak-ng-data\"");
            
            // 데이터 디렉토리를 UFS로 스테이징 (패키징 지원)
            RuntimeDependencies.Add("$(TargetOutputDir)/espeak-ng-data/...", Path.Combine(DataPath, "..."), StagedFileType.UFS);
            
            // 추가 데이터 경로 정의 (C++ 코드에서 사용)
            PublicDefinitions.Add("ESPEAK_NG_DATA_RELATIVE_PATH=\"../../../espeak-ng-data\"");
        }
        else
        {
            throw new BuildException($"EspeakNG data directory not found: {DataPath}");
        }
        
        // Windows 전용 최적화 설정
        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            // Windows 관련 정의
            PublicDefinitions.Add("PLATFORM_WINDOWS=1");
            PublicDefinitions.Add("ESPEAK_NG_WINDOWS=1");
            
            // 컴파일러 최적화
            bEnableExceptions = false; // EspeakNG는 예외를 사용하지 않음
            bUseRTTI = false;         // RTTI 비활성화로 성능 향상
            
            // 링크 최적화
            PublicDefinitions.Add("WIN32_LEAN_AND_MEAN=1");
        }
        
        // 로깅 및 디버깅 지원
        if (Target.bDebugBuildsActuallyUseDebugCRT)
        {
            PublicDefinitions.Add("ESPEAK_NG_DEBUG=1");
        }
        else
        {
            PublicDefinitions.Add("ESPEAK_NG_DEBUG=0");
        }
    }
} 