#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Engine/Engine.h"
#include "KokoroTTS.h"
#include "KokoroStreamingManager.h"
#include "KokoroAudioPlayer.h"
#include "KokoroNNEInterface.h"

DEFINE_LOG_CATEGORY_STATIC(LogKokoroIntegrationTest, Log, All);

/**
 * Kokoro TTS 비동기 시스템 통합 테스트
 * UE5.5 Tasks System과 스트리밍 매니저 검증
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKokoroTTSIntegrationTest, "Kokoro.Integration.AsyncSystemTest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKokoroTTSIntegrationTest::RunTest(const FString& Parameters)
{
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("시작: Kokoro TTS 비동기 시스템 통합 테스트"));

	// 1. UKokoro 인스턴스 생성 테스트
	UKokoro* KokoroInstance = NewObject<UKokoro>();
	TestNotNull("UKokoro 인스턴스 생성", KokoroInstance);
	
	if (!KokoroInstance)
	{
		return false;
	}

	// 2. 초기화 전 상태 검증
	TestFalse("초기화 전 IsInitialized() false", KokoroInstance->IsInitialized());
	TestFalse("초기화 전 IsStreaming() false", KokoroInstance->IsStreaming());
	TestEqual("초기화 전 GetActiveStreamCount() == 0", KokoroInstance->GetActiveStreamCount(), 0);

	// 3. 음성 목록 검증 (초기화 전에는 빈 배열)
	TArray<FString> VoicesBeforeInit = KokoroInstance->GetVoices();
	TestEqual("초기화 전 음성 목록은 비어있음", VoicesBeforeInit.Num(), 0);

	// 4. 스트리밍 매니저 컴포넌트 테스트 (Mock)
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("스트리밍 매니저 Mock 테스트"));
	
	// StreamingManager는 KokoroTTS 초기화 시 생성되므로 직접 생성해서 테스트
	UKokoroStreamingManager* StreamingManager = NewObject<UKokoroStreamingManager>();
	TestNotNull("StreamingManager 생성", StreamingManager);
	
	if (StreamingManager)
	{
		TestFalse("StreamingManager 초기화 전 IsInitialized() false", StreamingManager->IsInitialized());
		TestEqual("StreamingManager 초기화 전 GetActiveSessionCount() == 0", StreamingManager->GetActiveSessionCount(), 0);
	}

	// 5. 오디오 플레이어 컴포넌트 테스트 (Mock)
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("오디오 플레이어 Mock 테스트"));
	
	UKokoroAudioPlayer* AudioPlayer = NewObject<UKokoroAudioPlayer>();
	TestNotNull("AudioPlayer 생성", AudioPlayer);
	
	if (AudioPlayer)
	{
		TestFalse("AudioPlayer 초기화 전 IsInitialized() false", AudioPlayer->IsInitialized());
		TestFalse("AudioPlayer 초기화 전 IsPlaying() false", AudioPlayer->IsPlaying());
		TestFalse("AudioPlayer 초기화 전 IsStreaming() false", AudioPlayer->IsStreaming());
		TestEqual("AudioPlayer 초기화 전 GetQueuedChunkCount() == 0", AudioPlayer->GetQueuedChunkCount(), 0);
	}

	// 6. NNE Interface 컴포넌트 테스트 (Mock)
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("NNE Interface Mock 테스트"));
	
	UKokoroNNEInterface* NNEInterface = NewObject<UKokoroNNEInterface>();
	TestNotNull("NNEInterface 생성", NNEInterface);
	
	if (NNEInterface)
	{
		TestFalse("NNEInterface 초기화 전 IsInitialized() false", NNEInterface->IsInitialized());
	}

	// 7. 스트리밍 설정 구조체 테스트
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("스트리밍 설정 구조체 테스트"));
	
	FKokoroStreamingConfig Config;
	TestTrue("기본 MaxConcurrentChunks > 0", Config.MaxConcurrentChunks > 0);
	TestTrue("기본 ChunkOverlapSamples >= 0", Config.ChunkOverlapSamples >= 0);
	TestTrue("기본 MinBufferSize > 0", Config.MinBufferSize > 0);
	TestTrue("기본 MaxBufferSize > MinBufferSize", Config.MaxBufferSize > Config.MinBufferSize);
	TestTrue("기본 BufferThresholdPercent 유효 범위", Config.BufferThresholdPercent > 0.0f && Config.BufferThresholdPercent < 1.0f);
	TestTrue("기본 MaxRetryAttempts > 0", Config.MaxRetryAttempts > 0);
	TestTrue("기본 ChunkTimeoutSeconds > 0", Config.ChunkTimeoutSeconds > 0.0f);

	// 8. 에러 처리 테스트
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("에러 처리 테스트"));
	
	// 초기화되지 않은 상태에서 Create 호출 시 에러 반환
	FKokoroAudioResult ErrorResult = KokoroInstance->Create(TEXT("Test"), TEXT("af_sarah"));
	TestFalse("초기화 전 Create() 실패", ErrorResult.bSuccess);
	TestTrue("초기화 전 Create() 에러 메시지 존재", !ErrorResult.ErrorMessage.IsEmpty());

	// 초기화되지 않은 상태에서 CreateStream 호출 (에러 로그만 출력)
	FGuid InvalidStreamId = KokoroInstance->CreateStream(TEXT("Test"), TEXT("af_sarah"));
	TestFalse("초기화 전 CreateStreamAdvanced() 무효한 GUID", InvalidStreamId.IsValid());

	// 9. 메모리 관리 테스트
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("메모리 관리 테스트"));
	
	// UKokoro가 컴포넌트들을 올바르게 생성/관리하는지 확인 (실제 초기화 없이)
	// 이는 가비지 컬렉션에 의해 자동으로 정리될 것
	
	// 10. 상수 값 검증
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("상수 값 검증"));
	
	TestEqual("MAX_PHONEME_LENGTH", KokoroConstants::MAX_PHONEME_LENGTH, 510);
	TestEqual("SAMPLE_RATE", KokoroConstants::SAMPLE_RATE, 24000);
	TestEqual("STYLE_EMBEDDING_SIZE", KokoroConstants::STYLE_EMBEDDING_SIZE, 256);

	// 11. 델리게이트 시스템 검증
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("델리게이트 시스템 검증"));
	
	bool bOnAudioChunkCalled = false;
	bool bOnStreamCompleteCalled = false;
	
	// 델리게이트 바인딩 테스트
	KokoroInstance->OnAudioChunk.AddLambda([&bOnAudioChunkCalled](const TArray<float>& AudioChunk)
	{
		bOnAudioChunkCalled = true;
	});
	
	KokoroInstance->OnStreamComplete.AddLambda([&bOnStreamCompleteCalled](bool bSuccess)
	{
		bOnStreamCompleteCalled = true;
	});
	
	// 수동으로 델리게이트 호출 테스트
	TArray<float> TestAudioChunk = {0.1f, 0.2f, 0.3f};
	KokoroInstance->OnAudioChunk.Broadcast(TestAudioChunk);
	KokoroInstance->OnStreamComplete.Broadcast(true);
	
	TestTrue("OnAudioChunk 델리게이트 호출됨", bOnAudioChunkCalled);
	TestTrue("OnStreamComplete 델리게이트 호출됨", bOnStreamCompleteCalled);

	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("✅ Kokoro TTS 비동기 시스템 통합 테스트 완료"));
	return true;
}

/**
 * Kokoro TTS 스트리밍 구성 테스트
 * 각 컴포넌트의 상호작용 검증
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKokoroTTSComponentIntegrationTest, "Kokoro.Integration.ComponentTest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKokoroTTSComponentIntegrationTest::RunTest(const FString& Parameters)
{
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("시작: Kokoro TTS 컴포넌트 통합 테스트"));

	// 1. 텍스트 청크 구조체 테스트
	FKokoroTextChunk TextChunk;
	TestEqual("기본 ChunkIndex", TextChunk.ChunkIndex, 0);
	TestEqual("기본 Priority", TextChunk.Priority, 0);
	TestEqual("기본 ProcessingState", TextChunk.ProcessingState, EChunkProcessingState::Queued);
	TestEqual("기본 RetryCount", TextChunk.RetryCount, 0);
	TestEqual("기본 SampleRate", TextChunk.SampleRate, 24000);

	// 2. 스트리밍 상태 열거형 테스트
	EKokoroStreamingState InitialState = EKokoroStreamingState::Idle;
	EKokoroStreamingState ProcessingState = EKokoroStreamingState::Processing;
	EKokoroStreamingState ErrorState = EKokoroStreamingState::Error;

	TestNotEqual("상태 열거형 구별", InitialState, ProcessingState);
	TestNotEqual("상태 열거형 구별", ProcessingState, ErrorState);

	// 3. 오디오 청크 구조체 테스트
	FKokoroAudioChunk AudioChunk;
	TestEqual("기본 SampleRate", AudioChunk.SampleRate, 24000);
	TestFalse("기본 bIsLastChunk", AudioChunk.bIsLastChunk);
	TestEqual("기본 AudioData 크기", AudioChunk.AudioData.Num(), 0);

	// 4. 스트리밍 세션 구조체 테스트
	FKokoroStreamingSession Session;
	TestTrue("세션 ID 유효성", Session.SessionId.IsValid());
	TestEqual("기본 상태", Session.State, EKokoroStreamingState::Idle);
	TestEqual("기본 TotalChunks", Session.TotalChunks, 0);
	TestEqual("기본 ProcessedChunks", Session.ProcessedChunks.load(), 0);
	TestEqual("기본 Speed", Session.Speed, 1.0f);
	TestFalse("기본 취소 플래그", Session.bCancellationRequested.load());

	// 5. 에러 타입 열거형 테스트
	TestNotEqual("에러 타입 구별", EKokoroError::None, EKokoroError::ModelLoadFailed);
	TestNotEqual("에러 타입 구별", EKokoroError::ModelLoadFailed, EKokoroError::InferenceFailed);

	// 6. 오디오 결과 구조체 테스트
	FKokoroAudioResult AudioResult;
	TestFalse("기본 bSuccess", AudioResult.bSuccess);
	TestEqual("기본 SampleRate", AudioResult.SampleRate, KokoroConstants::SAMPLE_RATE);
	TestEqual("기본 Error", AudioResult.Error, EKokoroError::None);
	TestEqual("기본 AudioSamples 크기", AudioResult.AudioSamples.Num(), 0);

	// 7. Kokoro 설정 구조체 테스트
	FKokoroConfig Config;
	TestNull("기본 ModelData", Config.ModelData);
	TestEqual("기본 VoicesPath", Config.VoicesPath, TEXT("Models/voices-v1.0.bin"));
	TestEqual("기본 SampleRate", Config.SampleRate, KokoroConstants::SAMPLE_RATE);
	TestTrue("기본 bUseEspeak", Config.bUseEspeak);

	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("✅ Kokoro TTS 컴포넌트 통합 테스트 완료"));
	return true;
}

/**
 * Kokoro TTS Tasks System 통합 테스트
 * UE5.5 Tasks System 사용 패턴 검증
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKokoroTTSTasksSystemTest, "Kokoro.Integration.TasksSystemTest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKokoroTTSTasksSystemTest::RunTest(const FString& Parameters)
{
	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("시작: Kokoro TTS Tasks System 통합 테스트"));

	// UE5.5 Tasks System 네임스페이스 사용 확인
	using namespace UE::Tasks;

	// 1. Task 생성 및 실행 테스트 (간단한 예제)
	bool bTaskExecuted = false;
	
	TTask<void> TestTask = Launch(UE_SOURCE_LOCATION, [&bTaskExecuted]()
	{
		// 간단한 작업 수행
		FPlatformProcess::Sleep(0.01f); // 10ms 대기
		bTaskExecuted = true;
	});

	// Task 완료 대기
	TestTask.Wait();
	TestTrue("Task 실행 완료", bTaskExecuted);

	// 2. Pipe 테스트 (순차 실행)
	FPipe TestPipe;
	int32 ExecutionOrder = 0;
	TArray<int32> ExecutionSequence;

	TTask<void> PipeTask1 = TestPipe.Launch(UE_SOURCE_LOCATION, [&ExecutionOrder, &ExecutionSequence]()
	{
		ExecutionSequence.Add(++ExecutionOrder);
	});

	TTask<void> PipeTask2 = TestPipe.Launch(UE_SOURCE_LOCATION, [&ExecutionOrder, &ExecutionSequence]()
	{
		ExecutionSequence.Add(++ExecutionOrder);
	});

	TTask<void> PipeTask3 = TestPipe.Launch(UE_SOURCE_LOCATION, [&ExecutionOrder, &ExecutionSequence]()
	{
		ExecutionSequence.Add(++ExecutionOrder);
	});

	// 모든 Pipe Task 완료 대기
	PipeTask3.Wait();

	TestEqual("Pipe 실행 순서 1", ExecutionSequence[0], 1);
	TestEqual("Pipe 실행 순서 2", ExecutionSequence[1], 2);
	TestEqual("Pipe 실행 순서 3", ExecutionSequence[2], 3);

	// 3. 병렬 실행 테스트
	std::atomic<int32> ParallelCounter{0};
	TArray<TTask<void>> ParallelTasks;

	for (int32 i = 0; i < 5; ++i)
	{
		TTask<void> ParallelTask = Launch(UE_SOURCE_LOCATION, [&ParallelCounter]()
		{
			FPlatformProcess::Sleep(0.01f);
			ParallelCounter.fetch_add(1);
		});
		ParallelTasks.Add(MoveTemp(ParallelTask));
	}

	// 모든 병렬 Task 완료 대기
	for (auto& Task : ParallelTasks)
	{
		Task.Wait();
	}

	TestEqual("병렬 실행 카운터", ParallelCounter.load(), 5);

	// 4. TaskEvent 테스트
	FTaskEvent TestEvent;
	bool bEventTriggered = false;

	TTask<void> EventWaiterTask = Launch(UE_SOURCE_LOCATION, [&TestEvent, &bEventTriggered]()
	{
		TestEvent.Wait();
		bEventTriggered = true;
	});

	// 잠시 대기 후 이벤트 트리거
	FPlatformProcess::Sleep(0.02f);
	TestEvent.Trigger();

	// Event를 기다리던 Task 완료 대기
	EventWaiterTask.Wait();
	TestTrue("TaskEvent 트리거됨", bEventTriggered);

	UE_LOG(LogKokoroIntegrationTest, Log, TEXT("✅ Kokoro TTS Tasks System 통합 테스트 완료"));
	return true;
}