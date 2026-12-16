#include "PCH.h"
#include "GameFlowStates.h"
#include "BoatDriverComponent.h"
#include "BoarderComponent.h"
#include "GameObject.h"
#include "BaseScene.h"
#include "SceneManager.h"
#include "PlayScene.h"
#include "StageSelectScene.h"
#include "Time.h"
#include "InputManager.h"
#include "RawInput.h"
#include "GamePad.h"

#pragma region 準備
void GameFlowReadyState::Enter(GameFlowComponent& flow) {
	// カウントダウン中は操作できないようにしておく
	flow.GetBoat()->SetRunning(false);
	flow.GetBoarder()->SetSwingEnabled(false);
	flow.GetBoarder()->SetJumpEnabled(false);
}

void GameFlowReadyState::Update(GameFlowComponent& flow) {
	if(flow.GetPhaseTime() >= flow.GetCountdownTime()) {
		flow.ChangeState(std::make_unique<GameFlowPlayingState>());
	}
}
#pragma endregion

#pragma region プレイ中
void GameFlowPlayingState::Enter(GameFlowComponent& flow) {
	// GO! で船を走らせて、操作を受け付ける
	flow.GetBoat()->SetRunning(true);
	flow.GetBoarder()->SetSwingEnabled(true);
	flow.GetBoarder()->SetJumpEnabled(true);
}

void GameFlowPlayingState::Update(GameFlowComponent& flow) {
	// 終わるのはゴールしたときだけ（ジャンプ中にゴールしても OK。高さは着水時に記録される）
	if (flow.GetBoat()->IsFinished()) {
		flow.SetEndReason(GameFlowComponent::EndReason::Goal);
		flow.ChangeState(std::make_unique<GameFlowEndingState>());
	}
}
#pragma endregion

#pragma region 終了時
void GameFlowEndingState::Enter(GameFlowComponent& flow) {
	flow.GetBoarder()->SetJumpEnabled(false);
	flow.GetBoat()->SetRunning(false); // 船を減速させて「終わった感」を出す
	landedTime_ = 0.0f;
}

void GameFlowEndingState::Update(GameFlowComponent& flow) {
	// 空中ならまだ数えない（着水して高さが確定してから endingTime 秒）
	if (flow.GetBoarder()->GetState() == BoarderComponent::State::Airborne) {
		landedTime_ = 0.0f;
		return;
	}
	landedTime_ += Time::GetDeltaTime();
	if (landedTime_ >= flow.GetEndingTime()) {
		flow.ChangeState(std::make_unique<GameFlowResultState>());
	}
}
#pragma endregion

#pragma region リザルト
void GameFlowResultState::Enter(GameFlowComponent& flow) {
	flow.GetBoarder()->SetSwingEnabled(false);
}

void GameFlowResultState::Update(GameFlowComponent& flow) {
	if (flow.GetPhaseTime() < flow.GetResultInputDelay()) return;

	InputManager* input = InputManager::GetInstance();
	GamePad* pad = input->GetGamePad();
	bool padOk = pad->IsConnection();

	// ESC はポーズに使っているので、ステージ選択へは BackSpace / B
	bool retry = input->GetRawInput()->Trigger(VK_SPACE) || (padOk && pad->TriggerButton(Button::A));
	bool back = input->GetRawInput()->Trigger(VK_BACK) || (padOk && pad->TriggerButton(Button::B));

	SceneContext* context = flow.GetGameObject()->GetContext();
	SceneManager* sceneManager = context ? context->sceneManager : nullptr;
	if (!sceneManager || sceneManager->isTransitioning()) return;

	if (retry) {
		sceneManager->ChangeSceneWithDissolve<PlayScene>(0.5f, 0.5f);
	}
	else if (back) {
		sceneManager->ChangeSceneWithDissolve<StageSelectScene>(0.8f, 0.8f);
	}
}
#pragma endregion
