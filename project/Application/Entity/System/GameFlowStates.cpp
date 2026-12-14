#include "PCH.h"
#include "GameFlowStates.h"
#include "BoatDriverComponent.h"
#include "BoarderComponent.h"

#pragma region 準備
void GameFlowReadyState::Enter(GameFlowComponent& flow) {
	// カウントダウン中は操作できないようにしておく
	flow.GetBoat()->SetRunning(false);
	flow.GetBoarder()->SetSwingEnabled(false);
	flow.GetBoarder()->SetJumpEnabled(false);
}

void GameFlowReadyState::Update(GameFlowComponent& flow) {
	if(flow.GetPhaseTime() >= flow.GetCountdownTime()) {
		flow.ChangeState
	}
}
#pragma endregion

#pragma region プレイ中
void GameFlowPlayingState::Enter(GameFlowComponent& flow) {

}

void GameFlowPlayingState::Update(GameFlowComponent& flow) {

}
#pragma endregion

#pragma region 終了時
void GameFlowEndingState::Enter(GameFlowComponent& flow) {

}

void GameFlowEndingState::Update(GameFlowComponent& flow) {

}
#pragma endregion

#pragma region リザルト
void GameFlowResultState::Enter(GameFlowComponent& flow) {

}

void GameFlowResultState::Update(GameFlowComponent& flow) {

}
#pragma endregion