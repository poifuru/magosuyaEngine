#pragma once
#include "Component.h"

class JoyConInputComponent : public Component {
public:
	// ConvertMotionDataの値を評価する
	void Evaluate(float dt);               // ボーダーが毎フレーム1回だけ呼ぶ

	void ImGui() override;

	void Serialize(json& j) const override;

	void Deserialize(const json& j) override;

	// アクセッサ
	const char* GetName() const override { return "JoyConInputComponent"; }
	float GetSteer() const { return steer_; }         // -1〜1（右がプラス）
	bool  IsJumpTriggered() const { return jumpTriggered_; }
	bool  IsActive() const;                // 有効 かつ Joy-Conがつながっている

private:
	// 調整値（シーンに保存する）
	bool  enabled_        = true;
	float deadZoneDeg_    = 5.0f;
	float maxDeg_         = 30.0f;
	float swingThreshold_ = 5.0f;   // rad/s
	float cooldownSec_    = 0.4f;
	float freezeSec_      = 0.2f;   // 振ったあと、傾きを固定しておく時間
	float rollDeg_ = 0.0f;                 // 表示用：最後に読んだ傾き
	static constexpr int kHistorySize = 120;
	float gyroHistory_[kHistorySize]{};    // gyro.x の履歴（約2秒分）
	int   historyIndex_ = 0;

	// 状態（保存しない）
	float steer_ = 0.0f;
	bool  jumpTriggered_ = false;
	bool  wasAbove_ = false;
	float cooldown_ = 0.0f;
};