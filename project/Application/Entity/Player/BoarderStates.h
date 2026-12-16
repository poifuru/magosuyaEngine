#pragma once
#include "BoarderComponent.h"

// ===== ボーダーの状態の基底クラス =====
// GameFlowStates と同じ形：Enter（入ったとき1回）/ Update（毎フレーム）/ Exit（出るとき1回）
// ・ステートは「いつ・どの順で何をするか」だけを決める
// ・計算（水面に乗る、踏み切り、落下、着水）とデータは BoarderComponent（Context）が持つ
//   → 振り出し角や riseMemory などは状態をまたいで使うので、ステートに分けると逆に読みにくくなるため
class BoarderStates {
public:
	virtual ~BoarderStates() = default;

	virtual void Enter(BoarderComponent& /*boarder*/) {}
	virtual void Update(BoarderComponent& boarder, float dt) = 0;
	virtual void Exit(BoarderComponent& /*boarder*/) {}

	// 外（GameFlow・HUD など）には今まで通り enum で答える
	virtual BoarderComponent::State GetState() const = 0;
	// ImGui 表示用
	virtual const char* GetDisplayName() const = 0;
};

// 水面を滑っている
class BoarderRidingState : public BoarderStates {
public:
	void Update(BoarderComponent& boarder, float dt) override;
	BoarderComponent::State GetState() const override { return BoarderComponent::State::Riding; }
	const char* GetDisplayName() const override { return "滑走中"; }
};

// 空中
class BoarderAirborneState : public BoarderStates {
public:
	void Enter(BoarderComponent& boarder) override; // 踏み切り
	void Update(BoarderComponent& boarder, float dt) override;
	void Exit(BoarderComponent& boarder) override;  // 着水
	BoarderComponent::State GetState() const override { return BoarderComponent::State::Airborne; }
	const char* GetDisplayName() const override { return "空中"; }
};
