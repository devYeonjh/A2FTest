using UnrealBuildTool;

public class KokoroTTS : ModuleRules
{
	public KokoroTTS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // Unity Build 비활성화로 링크 오류 해결

		// 핵심 의존성 (Public Dependencies)
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"NNE"  // Neural Network Engine for ONNX support (가이드라인 준수: 오직 NNE 모듈만)
			}
		);

		// 구현 전용 의존성 (Private Dependencies)
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Projects",
				"Json",                      // Required for JSON data parsing in voice data loading
				"JsonUtilities",             // For JSON object converter
				"AudioMixer",                // For audio output and mixing
				"AudioMixerCore",            // For core audio mixing functionality
				"AudioPlatformConfiguration", // For platform-specific audio settings
				"SignalProcessing",          // For audio processing and DSP
				"TargetPlatform",            // For platform-specific settings
				"Slate",                     // For UI components (if needed)
				"SlateCore"                  // For UI core functionality
			}
		);

		// Windows 플랫폼 전용 설정 (메모리 기반 플랫폼 제한)
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			// EspeakNG 서드파티 모듈 의존성 추가
			PrivateDependencyModuleNames.Add("EspeakNG");
			
			// NNE Runtime은 플러그인이므로 모듈 의존성에 추가하지 않음 (NNE 가이드라인 준수)
			// Runtime은 코드에서 동적으로 획득: UE::NNE::GetRuntime<>()
			
			// Windows DLL 지연 로딩 설정 (서드파티 통합 가이드라인 준수)
			PublicDelayLoadDLLs.Add("libespeak-ng.dll");
			
			// DLL Runtime Dependencies 설정 (가이드라인 필수 사항)
			string EspeakDllPath = System.IO.Path.Combine(
				ModuleDirectory, "..", "ThirdParty", "EspeakNG", "Lib", "Win64", "libespeak-ng.dll");
			
			RuntimeDependencies.Add("$(TargetOutputDir)/libespeak-ng.dll", EspeakDllPath);
			
			// 기본 컴파일 정의
			PublicDefinitions.Add("WITH_ESPEAK_NG=1");
			PublicDefinitions.Add("WITH_NNE=1");
			PublicDefinitions.Add("KOKOROTTS_WINDOWS_ONLY=1");
		}
		else
		{
			// 다른 플랫폼에서는 기능 비활성화
			PublicDefinitions.Add("WITH_ESPEAK_NG=0");
			PublicDefinitions.Add("WITH_NNE=0");
		}
	}
} 