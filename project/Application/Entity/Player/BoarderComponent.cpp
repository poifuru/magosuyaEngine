#include "PCH.h"
#include "BoarderComponent.h"
#include "BoarderStates.h"
#include "GameObject.h"
#include "BaseScene.h"
#include "Time.h"
#include "MathFunction.h"
#include "InputManager.h"
#include "RawInput.h"
#include "GamePad.h"
#include "WaterSurfaceComponent.h"
#include "BoatWakeComponent.h"
#include "LineRenderer.h"
#include "JoyConInputComponent.h"

// 最初は滑走中（Initialize より先に Update が呼ばれても state_ が空にならないように、ここで入れておく）
BoarderComponent::BoarderComponent() : state_(std::make_unique<BoarderRidingState>()) {}
BoarderComponent::~BoarderComponent() = default;

void BoarderComponent::Initialize() {
	if (isInitialized_) return;
	state_ = std::make_unique<BoarderRidingState>(); // 最初は滑走中（Enter でやることはないので直接入れる）
	nextState_.reset();
	angle_ = 0.0f;
	angleVel_ = 0.0f;
	hasPrevBoatPos_ = false;
	hasPrevXZ_ = false;
	isInitialized_ = true;
}

void BoarderComponent::Update() {
	if (!gameObject_) return;

	float dt = Time::GetDeltaTime();
	if (dt <= 0.0f) return;
	
	// JoyConInputComponentを取得する
	if (!joyCon_) { joyCon_ = gameObject_->GetComponent<JoyConInputComponent>(); }
	if (joyCon_)  { joyCon_->Evaluate(Time::GetUnscaledDeltaTime()); }

	// 船（BoatWakeComponent を持っているオブジェクト）を探す
	auto* wake = gameObject_->FindComponentInScene<BoatWakeComponent>();
	if (!wake || !wake->GetGameObject()) return;
	const auto& boatTransform = wake->GetGameObject()->GetTransform();

	UpdateBoat(dt, boatTransform.translate, boatTransform.rotate.y);
	UpdateRope(dt);
	UpdateBoard(dt);
}

void BoarderComponent::UpdateBoat(float dt, const Vector3& boatPos, float boatYaw) {
	// 進行方向は船の向き（yaw）から。BoatDriverComponent は yaw の方向にだけ進むので、移動方向と同じになる
	// （移動量から求めると、スタート地点に戻すなどのワープで逆向きになり、ロープが船の前に回り込んでしまう）
	boatDir_ = { std::sin(boatYaw), std::cos(boatYaw) };

	Vector2 move = { boatPos.x - prevBoatPos_.x, boatPos.z - prevBoatPos_.z };
	bool isTeleport = Math::Length(move) > kTeleportDistance;

	if (hasPrevBoatPos_ && !isTeleport) {
		boatVel_ = move / dt;
	}
	else {
		// 初回・ワープした直後は速度0にする（ワープの距離を速度にすると、水面の判定や波が暴れる）
		boatVel_ = { 0.0f, 0.0f };
		hasPrevXZ_ = false; // ボーダー自身の速度も、ワープで跳ねないようにリセット
	}

	boatXZ_ = { boatPos.x, boatPos.z };
	prevBoatPos_ = boatPos;
	hasPrevBoatPos_ = true;
}

void BoarderComponent::UpdateRope(float dt) {
	// 振り出し角に力をかける（水上でも慣性が効くので、直前の入力で向きを変えられない）
	float input = ReadSwingInput();
	bool inAir = (GetState() == State::Airborne);

	float accel = input * edgeAccel_ * (inAir ? airControl_ : 1.0f) // エッジで切る（空中はほぼ効かない）
		- angle_ * ropePull_                                          // ロープが真後ろへ引き戻す
		- angleVel_ * (inAir ? 0.0f : waterDrag_);                    // 水の抵抗（空中はなし）

	angleVel_ += accel * dt;
	angle_ += angleVel_ * dt;

	// 限界に当たったら、その方向の勢いは消す（ロープがピンと張る）
	if (angle_ > maxAngle_)  { angle_ = maxAngle_;  if (angleVel_ > 0.0f) angleVel_ = 0.0f; }
	if (angle_ < -maxAngle_) { angle_ = -maxAngle_; if (angleVel_ < 0.0f) angleVel_ = 0.0f; }

	// XZ平面での右方向（forward = (0,1) のとき right = (1,0)）
	Vector2 right = { boatDir_.y, -boatDir_.x };

	// 船尾（ロープの付け根）から後ろへ、振り出し角だけ横に振った位置
	Vector2 stern = boatXZ_ - boatDir_ * sternOffset_;
	Vector2 dir = (-boatDir_) * std::cos(angle_) + right * std::sin(angle_);
	Vector2 xz = stern + dir * ropeLength_;

	auto& t = gameObject_->GetTransform();
	t.translate.x = xz.x;
	t.translate.z = xz.y;

	// 水平速度（前フレームとの位置の差）
	if (hasPrevXZ_) {
		horizVel_ = (xz - prevXZ_) / dt;
	}
	prevXZ_ = xz;
	hasPrevXZ_ = true;

	// 体は船の進行方向を向く（トリック中の回転はあとで別に足す）
	if (!inAir) {
		t.rotate.y = std::atan2(boatDir_.x, boatDir_.y);
	}
}

void BoarderComponent::UpdateBoard(float dt) {
	auto& t = gameObject_->GetTransform();

	auto* water = gameObject_->FindComponentInScene<WaterSurfaceComponent>();
	wake_ = gameObject_->FindComponentInScene<BoatWakeComponent>();
	if (!water || !wake_) return;

	// 波紋は GPU から1フレーム遅れで届く
	auto& query = wake_->GetWaterQuery();
	query.SetQueryPoint(kQuerySlot, t.translate.x, t.translate.z);
	const auto& r = query.GetResult(kQuerySlot);

	// 水面の高さと傾き = Gerstner（CPU） + 波紋（GPU）
	float gdx = 0.0f, gdz = 0.0f;
	water->SampleGerstnerSlope(t.translate.x, t.translate.z, gdx, gdz);
	waterY_ = water->SampleGerstnerHeight(t.translate.x, t.translate.z) + r.height;
	surfaceGrad_ = { gdx + r.dhdx, gdz + r.dhdz };

	// 足元の水面が持ち上がる速さ
	// 航跡は船と一緒に動くので、船に対する相対速度で「どれだけ横切っているか」を見る
	Vector2 relVel = horizVel_ - boatVel_;
	surfaceRise_ = surfaceGrad_.x * relVel.x + surfaceGrad_.y * relVel.y;

	riseHistory_[historyIndex_] = surfaceRise_;
	historyIndex_ = (historyIndex_ + 1) % kHistorySize;

	// ジャンプの入力は、空中でも毎フレーム読む（wasJumpHeld_ を正しく更新し続けるため）
	// 無効中は押していないことにする
	// jumpReleased にも jumpEnabled_ を掛けるのは、押しっぱなしのまま無効になった瞬間に
	// 「前フレーム押してた・今フレーム離した」= リリース判定になってジャンプが出てしまうのを防ぐため
	bool jumpHeld    = jumpEnabled_ && IsJumpHeld();
	bool jumpPressed = jumpHeld && !wasJumpHeld_;
	wasJumpHeld_ = jumpHeld;

	bool swingJump = jumpEnabled_ && joyCon_ && joyCon_->IsJumpTriggered();  // JoyConを振り上げた瞬間
	jumpTriggered_ = jumpPressed || swingJump;

	// ここから先（滑走・踏み切り・落下・着水）は今のステートに任せる
	if (state_) { state_->Update(*this, dt); }

	// Update の中で ChangeState されていたら、ここで切り替える（同じフレームのうちに切り替わる）
	ApplyStateChange();
}

void BoarderComponent::ChangeState(std::unique_ptr<BoarderStates> next) {
	// すぐには切り替えない。予約だけしておく
	nextState_ = std::move(next);
}

void BoarderComponent::ApplyStateChange() {
	if (!nextState_) return;

	if (state_) { state_->Exit(*this); }
	state_ = std::move(nextState_);
	state_->Enter(*this);
}

BoarderComponent::State BoarderComponent::GetState() const {
	if (!state_) return State::Riding; // Initialize の前
	return state_->GetState();
}

void BoarderComponent::RideOnSurface(float dt) {
	auto& t = gameObject_->GetTransform();
	t.translate.y = waterY_;

	// 滑っている間：ボードが水を押しのけて、細い航跡を立てる
	if (rideWaveStrength_ > 0.0f || rideFoam_ > 0.0f) {
		WaveSource src{};
		src.position = { t.translate.x, t.translate.z };
		src.velocity = horizVel_;
		src.radius = rideWaveRadius_;
		src.strength = rideWaveStrength_;
		src.foam = rideFoam_;
		wake_->AddWaveSource(src);
	}

	// 直近の最大値を覚えておく（ボタンが少し遅れても許す）
	// 山を越えて下りに入ったら（足元の水面が下がっている）、勢いを早く失う
	// → 斜面の途中は「早すぎ」、山のてっぺんが「ちょうど」、下りに入ってからは「遅すぎ」
	float decay = (surfaceRise_ < 0.0f) ? descendDecay_ : riseMemoryDecay_;
	riseMemory_ = std::clamp((std::max)(surfaceRise_, riseMemory_ - decay * dt), 0.0f, maxRiseMemory_);
}

void BoarderComponent::Takeoff() {
	auto& t = gameObject_->GetTransform();
	const Vector2& grad = surfaceGrad_;

	// 高さを先に決めて、その高さに届く初速 √(2gH) で打ち上げる
	// 踏み切った位置の山の高さも足す（山で離すほど高い）
	float crest = waterY_ - restWaterY_;
	float rawHeight = 0.0f;
	float height = CalcJumpHeight(riseMemory_, crest, &rawHeight);
	vy_ = std::sqrt(2.0f * gravity_ * height);
	lastTakeoffRise_ = riseMemory_;
	lastTakeoffCrest_ = crest;

	// 斜面の上り方向（∇h の向き）へ押し出す = ジャンプ台に投げ出されて波を越えていく
	// （法線 n = (-∂h/∂x, 1, -∂h/∂z) の横成分は「来た側」を向くので、そのまま使うと押し戻されてしまう）
	// 横の位置はロープの振り子が決めているので、横に押し出す速さは振り出し角の角速度に変える
	// 山のてっぺんは傾き ≒ 0 なのでほぼ真上、斜面の途中で離すと横に流れる
	// 高さは上の vy_ で決めたまま。高さのルールと向きのルールを分けておく
	Vector2 kickXZ = { grad.x * vy_ * slopeKick_, grad.y * vy_ * slopeKick_ };
	Vector2 right = { boatDir_.y, -boatDir_.x };
	Vector2 ropeTangent = boatDir_ * std::sin(angle_) + right * std::cos(angle_); // 振り出し角が増える向き
	float kick = kickXZ.x * ropeTangent.x + kickXZ.y * ropeTangent.y;
	if (ropeLength_ > 0.001f) {
		angleVel_ += kick / ropeLength_;
	}

	// デバッグ表示用
	lastTakeoffPos_ = { t.translate.x, waterY_, t.translate.z };
	lastTakeoffNormal_ = Math::Normalize(Vector3{ -grad.x, 1.0f, -grad.y });

	// 調整用に記録（着水したら actualHeight を入れる）
	jumpLog_[jumpLogCount_ % kJumpLogSize] = { riseMemory_, crest, kick, rawHeight, height, -1.0f };
	jumpLogCount_++;

	takeoffWaterY_ = waterY_;
	currentJumpHeight_ = 0.0f;
}

bool BoarderComponent::Fall(float dt) {
	auto& t = gameObject_->GetTransform();
	vy_ -= gravity_ * dt;
	t.translate.y += vy_ * dt;
	currentJumpHeight_ = (std::max)(currentJumpHeight_, t.translate.y - takeoffWaterY_);

	// 落ちてきて水面より下に来たら着水
	return (t.translate.y <= waterY_ && vy_ < 0.0f);
}

void BoarderComponent::Land() {
	auto& t = gameObject_->GetTransform();

	// 着水：落ちる速さに比例して水面を押し込む（1フレームだけ）→ 円い波紋が広がる
	lastLandingDepth_ = (std::min)(-vy_ * landingDepthScale_, maxLandingDepth_);
	WaveSource splash{};
	splash.position = { t.translate.x, t.translate.z };
	splash.velocity = horizVel_;
	splash.radius = landingRadius_;
	splash.strength = 0.0f; // 動きの波は滑っている方で入れるので、ここは押し込みだけ
	splash.impulse = -lastLandingDepth_;
	splash.foam = landingFoam_;
	wake_->AddWaveSource(splash);

	t.translate.y = waterY_;
	riseMemory_ = 0.0f;
	lastJumpHeight_ = currentJumpHeight_;
	bestJumpHeight_ = (std::max)(bestJumpHeight_, lastJumpHeight_);
	if (jumpLogCount_ > 0) {
		jumpLog_[(jumpLogCount_ - 1) % kJumpLogSize].actualHeight = currentJumpHeight_;
	}
}

float BoarderComponent::CalcJumpHeight(float rise, float crest, float* rawHeight) const {
	// そのままの高さ：今までと同じ初速 = rise × launchScale + baseJump から、届く高さ v² / 2g
	float v = rise * launchScale_ + baseJump_;
	float raw = (gravity_ > 0.0f) ? v * v / (2.0f * gravity_) : 0.0f;
	// 山の高さのごほうび（位置エネルギーの考え方）。谷で離してもマイナスにはしない
	// ソフトな上限より前に足すので、山のごほうびも maxJumpHeight_ を超えない
	raw += crestScale_ * (std::max)(crest, 0.0f);
	if (rawHeight) { *rawHeight = raw; }

	// ひざ（knee）までは、そのままの高さ
	float knee = (std::min)(softKneeHeight_, maxJumpHeight_);
	if (raw <= knee) return raw;

	// 超えた分は tanh で maxJumpHeight_ に近づける（傾きは knee の所で 1 なので、なめらかにつながる）
	float range = maxJumpHeight_ - knee;
	if (range <= 0.001f) return knee;
	return knee + range * std::tanh((raw - knee) / range);
}

void BoarderComponent::DrawDebug() {
#ifdef USEIMGUI
	if (!gameObject_ || jumpLogCount_ == 0) return;
	auto* line = LineRenderer::GetInstance();
	const Vector4 kNormalColor = { 0.3f, 1.0f, 0.4f, 1.0f }; // 踏み切った位置の水面の法線

	// 直前の踏み切り：位置の円と、水面の法線（長さ 3m）
	// 法線が傾いているほど斜面で離している（山のてっぺんならほぼ真上）
	const Vector3& p = lastTakeoffPos_;
	line->DrawCircleXZ(p, 1.0f, kNormalColor, 16, false);
	line->DrawArrow(p, { p.x + lastTakeoffNormal_.x * 3.0f, p.y + lastTakeoffNormal_.y * 3.0f, p.z + lastTakeoffNormal_.z * 3.0f }, kNormalColor, 0.25f, false);
#endif
}

float BoarderComponent::ReadSwingInput() const {
	if (!swingEnabled_) return 0.0f;

	InputManager* input = InputManager::GetInstance();
	float x = 0.0f;

	if (input->GetRawInput()->Push('A')) { x -= 1.0f; }
	if (input->GetRawInput()->Push('D')) { x += 1.0f; }

	if (input->GetGamePad()->IsConnection()) {
		Vector2 stick = input->GetGamePad()->GetStick(useRightStick_ ? LR::Right : LR::Left);
		if (stick.x != 0.0f) { x = stick.x; }
	}

	if(joyCon_ && joyCon_->IsActive()) {
		x += joyCon_->GetSteer();
	}
	
	return std::clamp(x, -1.0f, 1.0f);
}

bool BoarderComponent::IsJumpHeld() const {
	InputManager* input = InputManager::GetInstance();
	if (input->GetRawInput()->Push(VK_SPACE)) { return true; }
	if (input->GetGamePad()->IsConnection() && input->GetGamePad()->PushButton(Button::A)) { return true; }
	return false;
}

void BoarderComponent::ImGui() {
#ifdef USEIMGUI
	ImGui::Text("--- プレイヤー ---");

	// 状態の確認
	if (ImGui::CollapsingHeader("状態", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::Text("状態: %s", state_ ? state_->GetDisplayName() : "未初期化");
		ImGui::Text("振り出し角 %.2f rad（角速度 %.2f）  速さ %.2f m/s", angle_, angleVel_, Math::Length(horizVel_));
		ImGui::Text("水面の高さ %.3f  水面の上がる速さ %.2f m/s  猶予 %.2f", waterY_, surfaceRise_, riseMemory_);
		ImGui::PlotLines("水面の上がる速さ", riseHistory_, kHistorySize, historyIndex_, nullptr, -5.0f, 5.0f, ImVec2(0, 60));
		ImGui::Text("ジャンプ: 直前 %.2f m  最高 %.2f m", lastJumpHeight_, bestJumpHeight_);
		float nowCrest = waterY_ - restWaterY_;
		float nowRaw = 0.0f;
		float nowHeight = CalcJumpHeight(riseMemory_, nowCrest, &nowRaw);
		ImGui::Text("今押すと -> %.1f m（上限前 %.1f m、山の高さ %.2f m）", nowHeight, nowRaw, nowCrest);
		if (ImGui::Button("最高記録をリセット")) { bestJumpHeight_ = 0.0f; }
	}

	// 調整用の記録：普通の航跡とイルカの波で何回か跳んで、rise の差を見る
	if (ImGui::CollapsingHeader("ジャンプの記録", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::BeginTable("JumpLogTable", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
			ImGui::TableSetupColumn("#");
			ImGui::TableSetupColumn("勢い m/s");
			ImGui::TableSetupColumn("山の高さ m");
			ImGui::TableSetupColumn("横押し m/s");
			ImGui::TableSetupColumn("上限前 m");
			ImGui::TableSetupColumn("目標 m");
			ImGui::TableSetupColumn("実際 m");
			ImGui::TableHeadersRow();
			int count = (std::min)(jumpLogCount_, kJumpLogSize);
			for (int n = 0; n < count; ++n) {
				int index = jumpLogCount_ - 1 - n; // 新しい順
				const JumpLog& log = jumpLog_[index % kJumpLogSize];
				ImGui::TableNextRow();
				ImGui::TableNextColumn(); ImGui::Text("%d", index + 1);
				ImGui::TableNextColumn(); ImGui::Text("%.2f", log.rise);
				ImGui::TableNextColumn(); ImGui::Text("%.2f", log.crest);
				ImGui::TableNextColumn(); ImGui::Text("%.2f", log.kick);
				ImGui::TableNextColumn(); ImGui::Text("%.1f", log.rawHeight);
				ImGui::TableNextColumn(); ImGui::Text("%.1f", log.targetHeight);
				ImGui::TableNextColumn();
				if (log.actualHeight >= 0.0f) { ImGui::Text("%.1f", log.actualHeight); }
				else { ImGui::TextDisabled("空中"); }
			}
			ImGui::EndTable();
		}
		if (ImGui::Button("記録を消す")) { jumpLogCount_ = 0; }
	}

	// ロープと横移動
	if (ImGui::CollapsingHeader("ロープ・横移動")) {
		ImGui::DragFloat("ロープの長さ", &ropeLength_, 0.1f, 3.0f, 40.0f);
		ImGui::DragFloat("船の中心から船尾まで", &sternOffset_, 0.1f, 0.0f, 10.0f);
		ImGui::DragFloat("振り出し角の限界", &maxAngle_, 0.01f, 0.1f, 1.5f);
		ImGui::DragFloat("エッジで切る力", &edgeAccel_, 0.05f, 0.0f, 20.0f);
		ImGui::DragFloat("ロープの引き戻す力", &ropePull_, 0.05f, 0.0f, 20.0f);
		ImGui::DragFloat("水の抵抗", &waterDrag_, 0.05f, 0.0f, 10.0f);
		ImGui::DragFloat("空中での操作の効き", &airControl_, 0.01f, 0.0f, 1.0f);
		ImGui::Text("倒しっぱなしの角度 = %.2f rad", ropePull_ > 0.0f ? edgeAccel_ / ropePull_ : 0.0f);
	}

	// ジャンプ
	if (ImGui::CollapsingHeader("ジャンプ")) {
		ImGui::DragFloat("打ち上げの誇張倍率", &launchScale_, 0.1f, 0.0f, 10.0f);
		ImGui::DragFloat("ボタンだけの小ジャンプ", &baseJump_, 0.1f, 0.0f, 10.0f);
		ImGui::DragFloat("伸びにくくなり始める高さ", &softKneeHeight_, 0.1f, 0.5f, 300.0f, "%.1f m");
		ImGui::DragFloat("最高到達点", &maxJumpHeight_, 0.1f, 0.5f, 300.0f, "%.1f m");
		ImGui::DragFloat("重力", &gravity_, 0.1f, 1.0f, 50.0f);
		ImGui::DragFloat("猶予の減る速さ", &riseMemoryDecay_, 0.1f, 0.0f, 50.0f);
		ImGui::DragFloat("猶予の上限", &maxRiseMemory_, 0.1f, 0.0f, 100.0f);
		ImGui::DragFloat("下りでの猶予の減る速さ", &descendDecay_, 0.5f, 0.0f, 200.0f);
		ImGui::DragFloat("山の高さの倍率", &crestScale_, 0.1f, 0.0f, 30.0f);
		ImGui::DragFloat("波がないときの水面の高さ", &restWaterY_, 0.01f, -10.0f, 10.0f, "%.2f m");
		ImGui::DragFloat("斜面の向きへの押し出し", &slopeKick_, 0.01f, 0.0f, 2.0f);
		ImGui::Text("最高点での滞空時間 = %.2f 秒", gravity_ > 0.0f ? 2.0f * std::sqrt(2.0f * maxJumpHeight_ / gravity_) : 0.0f);

		// rise → 高さ の曲線（横：0 〜 Max Rise Memory、縦：0 〜 Max Jump Height）
		constexpr int kCurveSamples = 64;
		float curve[kCurveSamples];
		for (int i = 0; i < kCurveSamples; ++i) {
			curve[i] = CalcJumpHeight(maxRiseMemory_ * static_cast<float>(i) / (kCurveSamples - 1), 0.0f); // 山の高さ 0 のとき
		}
		ImGui::PlotLines("勢いと高さ", curve, kCurveSamples, 0, nullptr, 0.0f, maxJumpHeight_, ImVec2(0, 80));
		ImGui::Text("横: 勢い 0 - %.0f m/s   縦: 0 - %.0f m", maxRiseMemory_, maxJumpHeight_);

		// ひざの高さになる rise（ここより大きい波は伸びにくくなる）
		if (launchScale_ > 0.0f) {
			float kneeV = std::sqrt(2.0f * gravity_ * (std::min)(softKneeHeight_, maxJumpHeight_));
			ImGui::Text("伸びにくくなり始める勢い %.2f m/s", (std::max)((kneeV - baseJump_) / launchScale_, 0.0f));
		}
	}

	// 入力
	if (ImGui::CollapsingHeader("波を立てる")) {
		ImGui::DragFloat("滑走中の波の強さ", &rideWaveStrength_, 0.01f, 0.0f, 3.0f);
		ImGui::DragFloat("滑走中の波の半径", &rideWaveRadius_, 0.05f, 0.3f, 10.0f, "%.2f m");
		ImGui::DragFloat("滑走中の泡", &rideFoam_, 0.001f, 0.0f, 0.5f, "%.3f");
		ImGui::DragFloat("着水の押し込みの倍率", &landingDepthScale_, 0.005f, 0.0f, 1.0f, "%.3f");
		ImGui::DragFloat("着水の押し込みの上限", &maxLandingDepth_, 0.05f, 0.0f, 5.0f, "%.2f m");
		ImGui::DragFloat("着水の波の半径", &landingRadius_, 0.05f, 0.3f, 15.0f, "%.2f m");
		ImGui::DragFloat("着水の泡", &landingFoam_, 0.01f, 0.0f, 1.0f);
		ImGui::Text("直前の着水の押し込み: %.2f m", lastLandingDepth_);
	}

	if (ImGui::CollapsingHeader("入力")) {
		ImGui::Checkbox("右スティックを使う（テスト用）", &useRightStick_);
	}
#endif
}

void BoarderComponent::Serialize(json& j) const {
	j["type"] = GetName();

	// ロープ・横移動
	j["ropeLength"] = ropeLength_;
	j["sternOffset"] = sternOffset_;
	j["maxAngle"] = maxAngle_;
	j["edgeAccel"] = edgeAccel_;
	j["ropePull"] = ropePull_;
	j["waterDrag"] = waterDrag_;
	j["airControl"] = airControl_;

	// ジャンプ
	j["launchScale"] = launchScale_;
	j["baseJump"] = baseJump_;
	j["maxJumpHeight"] = maxJumpHeight_;
	j["softKneeHeight"] = softKneeHeight_;
	j["gravity"] = gravity_;
	j["riseMemoryDecay"] = riseMemoryDecay_;
	j["maxRiseMemory"] = maxRiseMemory_;
	j["descendDecay"] = descendDecay_;
	j["crestScale"] = crestScale_;
	j["restWaterY"] = restWaterY_;
	j["slopeKick"] = slopeKick_;

	j["rideWaveStrength"] = rideWaveStrength_;
	j["rideWaveRadius"] = rideWaveRadius_;
	j["rideFoam"] = rideFoam_;
	j["landingDepthScale"] = landingDepthScale_;
	j["maxLandingDepth"] = maxLandingDepth_;
	j["landingRadius"] = landingRadius_;
	j["landingFoam"] = landingFoam_;

	// 入力
	j["useRightStick"] = useRightStick_;
}

void BoarderComponent::Deserialize(const json& j) {
	// ロープ・横移動
	if (j.contains("ropeLength")) ropeLength_ = j["ropeLength"];
	if (j.contains("sternOffset")) sternOffset_ = j["sternOffset"];
	if (j.contains("maxAngle")) maxAngle_ = j["maxAngle"];
	if (j.contains("edgeAccel")) edgeAccel_ = j["edgeAccel"];
	if (j.contains("ropePull")) ropePull_ = j["ropePull"];
	if (j.contains("waterDrag")) waterDrag_ = j["waterDrag"];
	if (j.contains("airControl")) airControl_ = j["airControl"];

	// ジャンプ
	if (j.contains("launchScale")) launchScale_ = j["launchScale"];
	if (j.contains("baseJump")) baseJump_ = j["baseJump"];
	if (j.contains("maxJumpHeight")) maxJumpHeight_ = j["maxJumpHeight"];
	if (j.contains("softKneeHeight")) softKneeHeight_ = j["softKneeHeight"];
	if (j.contains("gravity")) gravity_ = j["gravity"];
	if (j.contains("riseMemoryDecay")) riseMemoryDecay_ = j["riseMemoryDecay"];
	if (j.contains("maxRiseMemory")) maxRiseMemory_ = j["maxRiseMemory"];
	if (j.contains("descendDecay")) descendDecay_ = j["descendDecay"];
	if (j.contains("crestScale")) crestScale_ = j["crestScale"];
	if (j.contains("restWaterY")) restWaterY_ = j["restWaterY"];
	if (j.contains("slopeKick")) slopeKick_ = j["slopeKick"];

	if (j.contains("rideWaveStrength")) rideWaveStrength_ = j["rideWaveStrength"];
	if (j.contains("rideWaveRadius")) rideWaveRadius_ = j["rideWaveRadius"];
	if (j.contains("rideFoam")) rideFoam_ = j["rideFoam"];
	if (j.contains("landingDepthScale")) landingDepthScale_ = j["landingDepthScale"];
	if (j.contains("maxLandingDepth")) maxLandingDepth_ = j["maxLandingDepth"];
	if (j.contains("landingRadius")) landingRadius_ = j["landingRadius"];
	if (j.contains("landingFoam")) landingFoam_ = j["landingFoam"];

	// 入力
	if (j.contains("useRightStick")) useRightStick_ = j["useRightStick"];
}
