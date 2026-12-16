#pragma once
#include "Component.h"
#include "BoarderComponent.h"
#include <nlohmann/json.hpp>
#include <vector>
#include <algorithm>
#include <memory>

using json = nlohmann::json;

class BoatDriverComponent;
class GameFlowStates; // 前方宣言（中身は GameFlowStates.h。お互いを include し合わないように）

// インゲームの進行を管理する（表示はしない。HUD は Getter を読む）
// Ready（カウントダウン）→ Playing → Ending（GOAL!/FINISH! を見せる）→ Result（リトライ / ステージ選択）
// ・船が Goal のウェイポイントに着いたらゴール（ジャンプは何回でもできる。途中で終わることはない）
class GameFlowComponent : public Component {
public:
	enum class Phase { Ready, Playing, Ending, Result };
	enum class EndReason { None, Goal };

	// unique_ptr<GameFlowStates> を持つので、中身（GameFlowStates.h）が見える .cpp で定義する
	GameFlowComponent();
	~GameFlowComponent() override;

	void Update() override;
	void ImGui() override;

	void Serialize(json& j) const override;
	void Deserialize(const json& j) override;

	const char* GetName() const override { return "GameFlowComponent"; }

	// ===== HUD 用 =====
	Phase GetPhase() const; // 今のステートに聞く
	EndReason GetEndReason() const { return endReason_; }
	float GetPhaseTime() const { return phaseTime_; } // 今の Phase に入ってからの時間[s]
	float GetCountdownTime() const { return countdownTime_; }
	int GetJumpsUsed() const { return jumpsUsed_; } // このプレイで跳んだ回数（踏み切りで数える）
	const std::vector<float>& GetJumpHeights() const { return jumpHeights_; } // 着水したジャンプの高さ[m]
	float GetBestHeight() const;      // このプレイでの最高[m]
	float GetAverageHeight() const;   // このプレイでの平均[m]（着水したジャンプの平均。跳んでいなければ 0）
	bool IsNewRecord() const { return isNewRecord_; } // このプレイで自己ベストを更新したか

	// ===== ステート（GameFlowStates）から使う =====
	BoatDriverComponent* GetBoat() { return boat_; }
	BoarderComponent* GetBoarder() { return boarder_; }
	float GetEndingTime() const { return endingTime_; }
	float GetResultInputDelay() const { return resultInputDelay_; }
	void SetEndReason(EndReason reason) { endReason_ = reason; }

	// 次の状態を予約する（実際に切り替わるのは Update の最後。実行中のステートを delete しないため）
	void ChangeState(std::unique_ptr<GameFlowStates> next);

private:
	bool FindReferences();      // 船とボーダーを探す（見つかるまで毎フレーム試す）
	void StartRace();           // 最初のフレームで1回だけ：船を止めて、操作を止める
	void TrackJumps();          // 踏み切り・着水を数える（どの Phase でも呼ぶ）
	void ApplyStateChange();    // 予約されていた次の状態に切り替える（Exit → 入れ替え → Enter）

private:
	// ===== 調整パラメータ（シリアライズ対象） =====
	float countdownTime_ = 3.0f;    // 3,2,1 の長さ[s]
	float endingTime_ = 2.0f;       // GOAL!/FINISH! を見せる時間[s]（着水してから数える）
	float resultInputDelay_ = 0.5f; // リザルトが出てから入力を受け付けるまで[s]（連打で即リトライしないように）

	// ===== 実行時の状態 =====
	std::unique_ptr<GameFlowStates> state_;     // 今の状態
	std::unique_ptr<GameFlowStates> nextState_; // 次の状態（予約）
	EndReason endReason_ = EndReason::None;
	float phaseTime_ = 0.0f;
	bool isStarted_ = false;

	int jumpsUsed_ = 0;
	std::vector<float> jumpHeights_;
	float prevBest_ = 0.0f;     // スタート時点のこのステージの自己ベスト
	std::string recordKey_;     // 自己ベストを記録するキー（今のシーンjsonのパス）
	bool isNewRecord_ = false;
	BoarderComponent::State prevBoarderState_ = BoarderComponent::State::Riding;

	BoarderComponent* boarder_ = nullptr;
	BoatDriverComponent* boat_ = nullptr;
};
