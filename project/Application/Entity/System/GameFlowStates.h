#pragma once
#include "GameFlowComponent.h"

// GameFlowの状態の基底クラス
class GameFlowStates {
public:
	// デストラクタ
	virtual ~GameFlowStates() = default;

	// その状態に入ったときに一回だけ呼ぶ
	virtual void Enter(GameFlowComponent& flow) {}

	// その状態中の更新処理
	virtual void Update(GameFlowComponent& flow) = 0;

	// その状態で無くなるときに一回だけ呼ぶ
	virtual void Exit(GameFlowComponent& flow) {}

	// HUDなどに状態を渡す用
	virtual GameFlowComponent::Phase GetPhase() const = 0;

	// ImGui表示用
	virtual const char* GetDisplayName() const = 0;
};

// カウントダウン中
class GameFlowReadyState : public GameFlowStates {
public:
	void Enter(GameFlowComponent& flow) override;

	void Update(GameFlowComponent& flow) override;

	GameFlowComponent::Phase GetPhase() const override { return GameFlowComponent::Phase::Ready; }

	const char* GetDisplayName() const override { return "準備"; }
};

// プレイ中
class GameFlowPlayingState : public GameFlowStates {
public:
	void Enter(GameFlowComponent& flow) override;

	void Update(GameFlowComponent& flow) override;

	GameFlowComponent::Phase GetPhase() const override { return GameFlowComponent::Phase::Playing; }

	const char* GetDisplayName() const override { return "プレイ中"; }
};

// ゴールしたとき
class GameFlowEndingState : public GameFlowStates {
public:
	void Enter(GameFlowComponent& flow) override;

	void Update(GameFlowComponent& flow) override;

	GameFlowComponent::Phase GetPhase() const override { return GameFlowComponent::Phase::Ending; }

	const char* GetDisplayName() const override { return "ゴール演出"; }

private:
	float landedTime_ = 0.0f; // 着水してからの時間[s]
};

// リザルト
class GameFlowResultState : public GameFlowStates {
public:
	void Enter(GameFlowComponent& flow) override;

	void Update(GameFlowComponent& flow) override;

	GameFlowComponent::Phase GetPhase() const override { return GameFlowComponent::Phase::Result; }

	const char* GetDisplayName() const override { return "リザルト"; }
};