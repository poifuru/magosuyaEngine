#include "PCH.h"
#include "JoyConInputComponent.h"
#include "InputManager.h"

void JoyConInputComponent::Evaluate(float dt) {
	jumpTriggered_ = false;                         // 毎フレーム最初に下ろす

	if (!IsActive()) {                              // 使えないときは入力なし
		steer_ = 0.0f;
		wasAbove_ = false;
		return;
	}

	const ConvertMotionData* motion = InputManager::GetInstance()->GetConvertMotionData();
	rollDeg_ = motion->GetRollDeg();
	const float gx = motion->GetGyro().x;

	// 履歴（ImGuiのグラフ用）
	gyroHistory_[historyIndex_] = gx;
	historyIndex_ = (historyIndex_ + 1) % kHistorySize;

	// 振り上げ判定：しきい値を下から上に超えた瞬間だけ
	const bool above = gx > swingThreshold_;
	if (above && !wasAbove_ && cooldown_ <= 0.0f) {
		jumpTriggered_ = true;
		cooldown_ = cooldownSec_;
	}
	wasAbove_ = above;

	// 傾き：振った直後(freezeSec_ の間)は前の値のまま
	const bool frozen = cooldown_ > (cooldownSec_ - freezeSec_);
	if (!frozen) {
		const float mag = std::abs(rollDeg_);
		float s = 0.0f;
		if (mag > deadZoneDeg_ && maxDeg_ > deadZoneDeg_) {
			s = std::clamp((mag - deadZoneDeg_) / (maxDeg_ - deadZoneDeg_), 0.0f, 1.0f);
			s = std::copysign(s, rollDeg_);       // 符号だけrollからもらう
		}
		steer_ = s;
	}

	// クールダウンを進める（0より下に行きすぎないように）
	cooldown_ = std::max(cooldown_ - dt, 0.0f);
}

void JoyConInputComponent::ImGui() {
#ifdef USEIMGUI
	ImGui::Text("--- Joy-Con入力 ---");
	ImGui::Checkbox("有効", &enabled_);
	ImGui::Text("接続: %s", InputManager::GetInstance()->GetSdlDevice()->IsConnected() ? "あり" : "なし");

	if (ImGui::CollapsingHeader("状態", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Text("傾き %.1f°", rollDeg_);
		// steer(-1〜1) を 0〜1 に直してバーで表示。真ん中(0.5)が直進
		ImGui::ProgressBar((steer_ + 1.0f) * 0.5f, ImVec2(-1, 0), std::format("左右 {:.2f}", steer_).c_str());
		ImGui::Text("クールダウン %.2f 秒", cooldown_);
		ImGui::PlotLines("振り上げの速さ (rad/s)", gyroHistory_, kHistorySize, historyIndex_,
						 nullptr, -15.0f, 15.0f, ImVec2(0, 80));
		ImGui::Text("しきい値 %.1f を超えるとジャンプ", swingThreshold_);
	}

	if(ImGui::CollapsingHeader("調整", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::DragFloat("デッドゾーン (度)", &deadZoneDeg_, 0.1f, 0.0f, 20.0f);
		ImGui::DragFloat("最大まで傾ける角度 (度)", &maxDeg_, 0.1f, 5.0f, 60.0f);
		ImGui::DragFloat("振り上げのしきい値 (rad/s)", &swingThreshold_, 0.05f, 1.0f, 15.0f);
		ImGui::DragFloat("連続ジャンプ防止 (秒)", &cooldownSec_, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("振った後の傾き固定 (秒)", &freezeSec_, 0.01f, 0.0f, 1.0f);
	}
#endif
}

void JoyConInputComponent::Serialize(json& j) const {
	j["type"] = GetName();

	j["enabled"] = enabled_;
	j["deadZoneDeg"] = deadZoneDeg_;
	j["maxDeg"] = maxDeg_;
	j["swingThreshold"] = swingThreshold_;
	j["cooldownSec"] = cooldownSec_;
	j["freezeSec"] = freezeSec_;
}

void JoyConInputComponent::Deserialize(const json& j) {
	if(j.contains("enabled")) enabled_ = j["enabled"];
	if(j.contains("deadZoneDeg")) deadZoneDeg_ = j["deadZoneDeg"];
	if(j.contains("maxDeg")) maxDeg_ = j["maxDeg"];
	if(j.contains("swingThreshold")) swingThreshold_ = j["swingThreshold"];
	if(j.contains("cooldownSec")) cooldownSec_ = j["cooldownSec"];
	if(j.contains("freezeSec")) freezeSec_ = j["freezeSec"];
}

bool JoyConInputComponent::IsActive() const {
	return enabled_ && InputManager::GetInstance()->GetSdlDevice()->IsConnected();
}