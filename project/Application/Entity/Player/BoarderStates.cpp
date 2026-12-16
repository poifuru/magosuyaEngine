#include "PCH.h"
#include "BoarderStates.h"

#pragma region 滑走中
void BoarderRidingState::Update(BoarderComponent& boarder, float dt) {
	// 水面に乗って、航跡を立てて、踏み切りの勢い（riseMemory）を覚える
	boarder.RideOnSurface(dt);

	// 押した瞬間（JoyCon は振り上げた瞬間）にジャンプ → 踏み切りは空中ステートの Enter でやる
	if (boarder.IsJumpTriggered()) {
		boarder.ChangeState(std::make_unique<BoarderAirborneState>());
	}
}
#pragma endregion

#pragma region 空中
void BoarderAirborneState::Enter(BoarderComponent& boarder) {
	// 跳ぶ高さを決めて打ち上げる（踏み切った瞬間に1回だけ）
	boarder.Takeoff();
}

void BoarderAirborneState::Update(BoarderComponent& boarder, float dt) {
	// 重力で落ちて、水面より下に来たら着水
	if (boarder.Fall(dt)) {
		boarder.ChangeState(std::make_unique<BoarderRidingState>());
	}
}

void BoarderAirborneState::Exit(BoarderComponent& boarder) {
	// 水しぶき・高さの記録（空中から出るときに1回だけ）
	boarder.Land();
}
#pragma endregion
