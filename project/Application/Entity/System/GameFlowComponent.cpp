#include "PCH.h"
#include "GameFlowComponent.h"
#include "GameFlowStates.h"
#include "BoatDriverComponent.h"
#include "GameObject.h"
#include "StageSelection.h"
#include "StartupSceneSettings.h"
#include "Time.h"

GameFlowComponent::GameFlowComponent() = default;
GameFlowComponent::~GameFlowComponent() = default;

void GameFlowComponent::Update() {
	if (!gameObject_) return;
	if (!FindReferences()) return;

	// Initialize の時点ではほかのオブジェクトが読み込み途中のことがあるので、最初の Update で準備する
	if (!isStarted_) { StartRace(); }

	phaseTime_ += Time::GetDeltaTime();

	// ジャンプ中にゴールしても高さを記録できるように、Phase に関係なく毎フレーム数える
	TrackJumps();

	if (state_) { state_->Update(*this); }

	// Update の中で ChangeState されていたら、ここで切り替える
	ApplyStateChange();
}

bool GameFlowComponent::FindReferences() {
	if (!boarder_) { boarder_ = gameObject_->FindComponentInScene<BoarderComponent>(); }
	if (!boat_) { boat_ = gameObject_->FindComponentInScene<BoatDriverComponent>(); }
	return boarder_ && boat_;
}

void GameFlowComponent::StartRace() {
	isStarted_ = true;

	// 同じフレームで船の Update が先に走って少し動いているかもしれないので、スタート地点に戻す
	boat_->ResetToStart();
	// 船を止める・操作を止める、は GameFlowReadyState::Enter でやる

	jumpsUsed_ = 0;
	jumpHeights_.clear();
	endReason_ = EndReason::None;
	// 自己ベストはステージ（シーンjson）ごとに StageRecords が覚えている
	recordKey_ = StartupSceneSettings::GetCurrentScenePath();
	prevBest_ = StageRecords::GetBestHeight(recordKey_);
	isNewRecord_ = false;
	prevBoarderState_ = boarder_->GetState();

	// 最初の状態はすぐに入る（このフレームから GetPhase が Ready を返すように）
	ChangeState(std::make_unique<GameFlowReadyState>());
	ApplyStateChange();
}

void GameFlowComponent::TrackJumps() {
	BoarderComponent::State state = boarder_->GetState();

	// 踏み切り：跳んだ回数を数える（回数制限はない）
	if (prevBoarderState_ == BoarderComponent::State::Riding && state == BoarderComponent::State::Airborne) {
		jumpsUsed_++;
	}
	// 着水：高さを記録
	if (prevBoarderState_ == BoarderComponent::State::Airborne && state == BoarderComponent::State::Riding) {
		float height = boarder_->GetLastJumpHeight();
		jumpHeights_.push_back(height);
		if (height > prevBest_) { isNewRecord_ = true; }
		StageRecords::SubmitHeight(recordKey_, height);
	}
	prevBoarderState_ = state;
}

void GameFlowComponent::ChangeState(std::unique_ptr<GameFlowStates> next) {
	// すぐには切り替えない。予約だけしておく
	nextState_ = std::move(next);
}

void GameFlowComponent::ApplyStateChange() {
	if (!nextState_) return;

	if (state_) { state_->Exit(*this); }
	state_ = std::move(nextState_);
	phaseTime_ = 0.0f;
	state_->Enter(*this);
}

GameFlowComponent::Phase GameFlowComponent::GetPhase() const {
	if (!state_) return Phase::Ready; // 最初の Update の前
	return state_->GetPhase();
}

float GameFlowComponent::GetBestHeight() const {
	float best = 0.0f;
	for (float h : jumpHeights_) { best = (std::max)(best, h); }
	return best;
}

float GameFlowComponent::GetAverageHeight() const {
	if (jumpHeights_.empty()) return 0.0f;
	float sum = 0.0f;
	for (float h : jumpHeights_) { sum += h; }
	return sum / static_cast<float>(jumpHeights_.size());
}

void GameFlowComponent::ImGui() {
#ifdef USEIMGUI
	ImGui::Text("--- ゲーム進行 ---");
	ImGui::DragFloat("カウントダウンの時間", &countdownTime_, 0.1f, 0.0f, 10.0f);
	ImGui::DragFloat("終わりの演出の時間", &endingTime_, 0.1f, 0.0f, 10.0f);
	ImGui::DragFloat("リザルトで入力を受け付けるまで", &resultInputDelay_, 0.05f, 0.0f, 3.0f);

	ImGui::Text("段階: %s（%.2f 秒）", state_ ? state_->GetDisplayName() : "未開始", phaseTime_);
	ImGui::Text("ジャンプ: %d 回  最高 %.1f m  ステージ最高 %.1f m", jumpsUsed_, GetBestHeight(), StageRecords::GetBestHeight(recordKey_));
	ImGui::Text("船: %s  プレイヤー: %s", boat_ ? "あり" : "なし", boarder_ ? "あり" : "なし");
	ImGui::Text("記録のキー: %s", recordKey_.c_str());
	if (ImGui::Button("ステージ最高記録をリセット")) { StageRecords::Reset(recordKey_); }
#endif
}

void GameFlowComponent::Serialize(json& j) const {
	j["type"] = GetName();
	j["countdownTime"] = countdownTime_;
	j["endingTime"] = endingTime_;
	j["resultInputDelay"] = resultInputDelay_;
}

void GameFlowComponent::Deserialize(const json& j) {
	if (j.contains("countdownTime")) countdownTime_ = j["countdownTime"];
	if (j.contains("endingTime")) endingTime_ = j["endingTime"];
	if (j.contains("resultInputDelay")) resultInputDelay_ = j["resultInputDelay"];
}
