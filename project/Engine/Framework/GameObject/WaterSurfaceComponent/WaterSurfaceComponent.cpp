#include "PCH.h"
#include "WaterSurfaceComponent.h"
#include "BaseScene.h"
#include "GameObject.h"
#include "GraphicsDevice.h"
#include "ComponentType.h"
#include "TextureManager.h"
#include "RenderCollector.h"
#include "CameraOrganizer.h"
#include <cmath>
#include <algorithm>
#include "ScopeTimer.h"

void WaterSurfaceComponent::Initialize() {
	if(isInitialized_) return;

	Component::Initialize();

	// 定数バッファの初期化
	if(auto* owner = GetGameObject()) {
		if(auto* ctx = owner->GetContext()) {
			auto* device = ctx->graphicsDevice->GetDevice();
			waterSurfaceBuffer_.Initialize(device);
		}
	}

	// メッシュ生成は次のUpdateで行う（直後にDeserializeでパラメータが変わることが多いため）
	isMeshDirty_ = true;

	// 波のパラメータ初期化
	// 波1: 大きくゆっくり進む波
	waves_[0].amplitude = 0.3f;
	waves_[0].frequency = 0.4f;
	waves_[0].steepness = 0.5f;
	waves_[0].direction = Vector2(1.0f, 1.0f);
	// 方向ベクトルの正規化
	{
		float len = std::sqrt(waves_[0].direction.x * waves_[0].direction.x + waves_[0].direction.y * waves_[0].direction.y);
		if(len > 0.001f) {
			waves_[0].direction.x /= len;
			waves_[0].direction.y /= len;
		}
	}
	// 波2: 細かくて少し速いクロスする波
	waves_[1].amplitude = 0.1f;
	waves_[1].frequency = 1.2f;
	waves_[1].steepness = 0.3f;
	waves_[1].direction = Vector2(-1.0f, 1.0f);
	{
		float len = std::sqrt(waves_[1].direction.x * waves_[1].direction.x + waves_[1].direction.y * waves_[1].direction.y);
		if(len > 0.001f) {
			waves_[1].direction.x /= len;
			waves_[1].direction.y /= len;
		}
	}
	// 残りの波は初期値0（フラット）にしておく
	for(int i = 2; i < kMaxBaseWaves; ++i) {
		waves_[i].amplitude = 0.0f;
		waves_[i].frequency = 1.0f;
		waves_[i].steepness = 0.0f;
		waves_[i].direction = Vector2(1.0f, 0.0f);
	}
}

void WaterSurfaceComponent::Update() {
	Component::Update();

	// パラメータが確定した後に一度だけメッシュを作る
	if(isMeshDirty_) {
		GenerateMesh();
		isMeshDirty_ = false;
	}

	// 水面メッシュをカメラについて行かせる
	if(followCamera_) {
		FollowCamera();
	}

	// 時間を進める
	time_ += Time::GetDeltaTime();

	// マテリアルデータを更新する
	if(material_) {
		material_->SetTime(time_);
		material_->SetRoughness(0.1f);
		material_->Update();
	}

	// 使う波の一覧（普段の波 + 荒れ用の波）を作り直す。CPU の SampleGerstnerHeight も同じ一覧を使う
	RebuildActiveWaves();

	// GPU送信用パラメータの構築
	WaterSurfaceForGPU params{};
	params.time = time_;
	params.numActiveWaves = activeCount_;
	for(int i = 0; i < kMaxWaves; ++i) {
		params.waves[i] = activeWaves_[i];
	}
	params.nearFadeDistance = nearFadeDistance_;
	params.farFadeDistance = farFadeDistance_;
	params.shadowStrength = shadowStrength_;
	params.shadowReflectionStrength = shadowReflectionStrength_;

	// シーン内のオブジェクトから BoatWakeComponent を探す
	auto* wakeComp = GetGameObject()->FindComponentInScene<BoatWakeComponent>();

	if(wakeComp) {
		params.rippleTextureIndex = wakeComp->GetRippleTextureIndex();	// CSから書き込んだテクスチャ
		params.waterMin = wakeComp->GetSimMin();
		params.waterSize = wakeComp->GetSimSize();
	}
	else {
		params.waterMin = GetWaterMin();
		params.waterSize = GetWaterSize();
	}

	// 定数バッファを更新
	waterSurfaceBuffer_.Update(params);
}

void WaterSurfaceComponent::ImGui() {
#ifdef USEIMGUI
	Component::ImGui();

	// マテリアルの編集
	if(material_ && ImGui::CollapsingHeader("マテリアル設定", ImGuiTreeNodeFlags_DefaultOpen)) {
		auto matData = material_->GetMaterialData();
		auto uvTrans = material_->GetUvTransform();
		// ベースカラー
		if(ImGui::ColorEdit4("水の色", &matData.color.x)) {
			material_->SetColor(matData.color);
		}
		// Roughness（ツルツル具合）
		if(ImGui::SliderFloat("粗さ", &matData.roughness, 0.0f, 1.0f)) {
			material_->SetRoughness(matData.roughness);
		}
		// Metallic（金属感/反射強度）
		if(ImGui::SliderFloat("金属っぽさ", &matData.metallic, 0.0f, 1.0f)) {
			material_->SetMetallic(matData.metallic);
		}
		// UV タイリング（テクスチャの繰り返し数）
		if(ImGui::DragFloat3("UV の拡大率", &uvTrans.scale.x, 0.01f)) {
			material_->SetUvScale(uvTrans.scale);
		}
		if(ImGui::DragFloat3("UV のずらし", &uvTrans.translate.x, 0.01f)) {
			material_->SetUvTranslate(uvTrans.translate);
		}
	}
	ImGui::Separator();

	// テクスチャパスの表示と変更
	char texBuf[256];
	strcpy_s(texBuf, texPath_.c_str());
	if(ImGui::InputText("テクスチャのパス", texBuf, sizeof(texBuf), ImGuiInputTextFlags_EnterReturnsTrue)) {
		SetTexture(texBuf);
	}
	ImGui::Spacing();

	ImGui::Separator();
	ImGui::Text("メッシュ情報");

	// メッシュの情報を編集
	ImGui::DragFloat("幅", &width_, 1.0f, 0.0f, 1000.0f);
	if(ImGui::IsItemDeactivatedAfterEdit()) GenerateMesh();
	ImGui::DragFloat("奥行き", &depth_, 1.0f, 0.0f, 1000.0f);
	if(ImGui::IsItemDeactivatedAfterEdit()) GenerateMesh();
	ImGui::DragInt("分割数 X", &subdivisionX_, 1, 1, 1000);
	if(ImGui::IsItemDeactivatedAfterEdit()) GenerateMesh();
	ImGui::DragInt("分割数 Z", &subdivisionZ_, 1, 1, 1000);
	if(ImGui::IsItemDeactivatedAfterEdit()) GenerateMesh();
	ImGui::Checkbox("カメラについていく", &followCamera_);

	ImGui::Separator();
	ImGui::Text("Gerstner 波");
	// 有効にする波の数（荒れ用の波は別枠なので、ここには含めない）
	ImGui::SliderInt("使う波の数", &numActiveWaves_, 1, kMaxBaseWaves);
	// 各波のパラメータを編集
	for(int i = 0; i < numActiveWaves_; ++i) {
		ImGui::PushID(i); // IDの衝突を防ぐため、波のインデックスをPush

		char label[64];
		sprintf_s(label, "波 %d", i + 1);
		if(ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat("振幅 (A)", &waves_[i].amplitude, 0.01f, 0.0f, 5.0f);
			ImGui::DragFloat("周波数 (w)", &waves_[i].frequency, 0.01f, 0.0f, 5.0f);
			ImGui::DragFloat("とがり具合 (Q)", &waves_[i].steepness, 0.01f, 0.0f, 1.0f);

			if(ImGui::DragFloat2("向き (D)", &waves_[i].direction.x, 0.01f, -1.0f, 1.0f)) {
				// 方向ベクトルを変更したら必ず正規化する
				float len = std::sqrt(waves_[i].direction.x * waves_[i].direction.x + waves_[i].direction.y * waves_[i].direction.y);
				if(len > 0.001f) {
					waves_[i].direction.x /= len;
					waves_[i].direction.y /= len;
				}
			}
		}

		ImGui::PopID();
	}

	ImGui::Separator();
	ImGui::Text("荒れ用の波（うねり）");
	ImGui::TextDisabled("RoughSeaComponent が強さを 0〜1 で変える。向きはそのときの船の向き");
	ImGui::SliderFloat("強さ（確認用）", &stormWeight_, 0.0f, 1.0f);
	for(int s = 0; s < kStormWaves; ++s) {
		ImGui::PushID(100 + s);
		char label[64];
		sprintf_s(label, "うねり %d", s + 1);
		if(ImGui::CollapsingHeader(label)) {
			auto& w = stormWaves_[s];
			ImGui::DragFloat("振幅 (A)", &w.amplitude, 0.01f, 0.0f, 5.0f, "%.2f m");
			ImGui::DragFloat("周波数 (k)", &w.frequency, 0.001f, 0.005f, 2.0f, "%.3f");
			ImGui::DragFloat("とがり具合 (Q)", &w.steepness, 0.01f, 0.0f, 1.0f);
			float deg = w.angle * 57.2958f;
			if(ImGui::DragFloat("向きのずれ", &deg, 0.5f, -90.0f, 90.0f, "%.1f 度")) {
				w.angle = deg / 57.2958f;
			}
			float k = (std::max)(w.frequency, 0.001f);
			ImGui::Text("波長 %.1f m  進む速さ %.1f m/s", 6.2831853f / k, std::sqrt(9.8f / k));
		}
		ImGui::PopID();
	}

	ImGui::Separator();
	ImGui::Text("水の透明度のフェード");
	ImGui::DragFloat("フェードの近い距離", &nearFadeDistance_, 1.0f, 0.0f, 1000.0f);
	ImGui::DragFloat("フェードの遠い距離", &farFadeDistance_, 1.0f, 0.0f, 1000.0f);

	ImGui::Separator();
	ImGui::Text("水面に落ちる影");
	ImGui::SliderFloat("影の濃さ (水の色)", &shadowStrength_, 0.0f, 1.0f);
	ImGui::SliderFloat("影の濃さ (空の反射)", &shadowReflectionStrength_, 0.0f, 1.0f);
#endif
}

void WaterSurfaceComponent::RebuildActiveWaves() {
	// VS と同じく Q = とがり / (k·A·本数) で計算するので、荒れ用の 2 本を足すと
	// 普段の波の Q まで小さくなって形が変わる。とがりに「本数の比」を掛けて打ち消しておく
	int base = std::clamp(numActiveWaves_, 1, kMaxBaseWaves);
	int total = base + kStormWaves;
	float fix = static_cast<float>(total) / static_cast<float>(base);

	for(int i = 0; i < kMaxWaves; ++i) {
		activeWaves_[i] = {};
		activeWaves_[i].frequency = 1.0f;
		activeWaves_[i].direction = Vector2(1.0f, 0.0f);
	}

	// 普段の波
	for(int i = 0; i < base; ++i) {
		activeWaves_[i] = waves_[i];
		activeWaves_[i].steepness *= fix;
	}

	// 荒れ用の波：振幅ととがりの両方に強さを掛ける（強さ 0 で完全に平ら・横ずれもなし）
	float weight = std::clamp(stormWeight_, 0.0f, 1.0f);
	for(int s = 0; s < kStormWaves; ++s) {
		const auto& src = stormWaves_[s];
		auto& dst = activeWaves_[base + s];
		dst.amplitude = src.amplitude * weight;
		dst.frequency = (std::max)(src.frequency, 0.001f);
		dst.steepness = src.steepness * weight * fix;
		float c = std::cos(src.angle), sn = std::sin(src.angle);
		dst.direction = Vector2(stormDir_.x * c - stormDir_.y * sn, stormDir_.x * sn + stormDir_.y * c);
	}

	// 本数は荒れていないときも変えない（本数が変わると、同じ式の分母が変わって他の波の形が一瞬で変わる）
	activeCount_ = total;
}

void WaterSurfaceComponent::SetStormWeight(float weight) {
	stormWeight_ = std::clamp(weight, 0.0f, 1.0f);
	RebuildActiveWaves(); // 同じフレームの CPU のサンプルにもすぐ反映する
}

bool WaterSurfaceComponent::SetStormDirection(const Vector2& dir) {
	if(stormWeight_ > 1e-4f) return false; // 波が立っている間に向きを変えると瞬間移動する
	float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
	if(len < 1e-4f) return false;
	stormDir_ = Vector2(dir.x / len, dir.y / len);
	RebuildActiveWaves();
	return true;
}

float WaterSurfaceComponent::GetStormWaveNumber(int index) const {
	if(index < 0 || index >= kStormWaves) return 0.0f;
	return (std::max)(stormWaves_[index].frequency, 0.001f);
}

float WaterSurfaceComponent::SampleGerstnerHeight(float x, float z) const {
	auto evaluate = [&](float bx, float bz, float& offX, float& offZ) {
		offX = offZ = 0.0f;
		float y = 0.0f;
		int count = (std::min)(activeCount_, kMaxWaves);
		for(int i = 0; i < count; ++i) {
			const auto& w = activeWaves_[i];
			float A = w.amplitude;
			float k = w.frequency;
			float len = std::sqrt(w.direction.x * w.direction.x + w.direction.y * w.direction.y);
			float Dx = w.direction.x / len, Dz = w.direction.y / len;
			float omega = std::sqrt(9.8f * k);
			float Q = w.steepness / (k * A * count + 1e-4f);
			float theta = k * (Dx * bx + Dz * bz) - omega * time_ + i * 2.4f; // VS と同じ位相ずらし
			float s = std::sin(theta), c = std::cos(theta);
			offX += Q * A * Dx * c;
			offZ += Q * A * Dz * c;
			y += A * s;
		}
		return y;
		};

	// 横ずれを2回の反復で打ち消して、元の点を探す
	float bx = x, bz = z, offX, offZ;
	for(int iter = 0; iter < 2; ++iter) {
		evaluate(bx, bz, offX, offZ);
		bx = x - offX;
		bz = z - offZ;
	}
	float y = evaluate(bx, bz, offX, offZ);

	// 水面オブジェクト自体の高さを足す（VS は World 行列でワールドに出しているため）
	return y + GetGameObject()->GetTransform().translate.y;
}

void WaterSurfaceComponent::SampleGerstnerSlope(float x, float z, float& dhdx, float& dhdz) const {
	const float e = 0.1f; // 10cm
	dhdx = (SampleGerstnerHeight(x + e, z) - SampleGerstnerHeight(x - e, z)) / (2.0f * e);
	dhdz = (SampleGerstnerHeight(x, z + e) - SampleGerstnerHeight(x, z - e)) / (2.0f * e);
}

void WaterSurfaceComponent::Serialize(json& j) const {
	Component::Serialize(j);
	j["type"] = "WaterSurfaceComponent";
	j["numActiveWaves"] = numActiveWaves_;

	j["TexturePath"] = texPath_;

	j["Width"] = width_;
	j["Depth"] = depth_;
	j["SubdivisionX"] = subdivisionX_;
	j["SubdivisionZ"] = subdivisionZ_;
	j["followCamera"] = followCamera_;

	json wavesJ = json::array();
	for(int i = 0; i < kMaxWaves; ++i) {
		json w;
		w["amplitude"] = waves_[i].amplitude;
		w["frequency"] = waves_[i].frequency;
		w["steepness"] = waves_[i].steepness;
		w["direction"] = { waves_[i].direction.x, waves_[i].direction.y };
		wavesJ.push_back(w);
	}
	j["waves"] = wavesJ;

	json stormJ = json::array();
	for(int s = 0; s < kStormWaves; ++s) {
		json w;
		w["amplitude"] = stormWaves_[s].amplitude;
		w["frequency"] = stormWaves_[s].frequency;
		w["steepness"] = stormWaves_[s].steepness;
		w["angle"] = stormWaves_[s].angle;
		stormJ.push_back(w);
	}
	j["stormWaves"] = stormJ;

	j["nearFadeDistance"] = nearFadeDistance_;
	j["farFadeDistance"] = farFadeDistance_;
	j["shadowStrength"] = shadowStrength_;
	j["shadowReflectionStrength"] = shadowReflectionStrength_;
}

void WaterSurfaceComponent::Deserialize(const json& j) {
	Component::Deserialize(j);

	if(j.contains("TexturePath")) texPath_ = j["TexturePath"];

	if(j.contains("Width")) width_ = j["Width"];
	if(j.contains("Depth")) depth_ = j["Depth"];
	if(j.contains("SubdivisionX")) subdivisionX_ = j["SubdivisionX"];
	if(j.contains("SubdivisionZ")) subdivisionZ_ = j["SubdivisionZ"];
	if(j.contains("followCamera")) followCamera_ = j["followCamera"];

	// 定数バッファを確実に初期化する 
	auto* device = GetGameObject()->GetContext()->graphicsDevice->GetDevice();
	waterSurfaceBuffer_.Initialize(device);

	if(j.contains("numActiveWaves")) {
		numActiveWaves_ = j["numActiveWaves"];
	}
	if(j.contains("waves") && j["waves"].is_array()) {
		const auto& wavesJ = j["waves"];
		int count = std::min(kMaxBaseWaves, (int)wavesJ.size());
		for(int i = 0; i < count; ++i) {
			const auto& wJ = wavesJ[i];
			if(wJ.contains("amplitude")) waves_[i].amplitude = wJ["amplitude"];
			if(wJ.contains("frequency")) waves_[i].frequency = wJ["frequency"];
			if(wJ.contains("steepness")) waves_[i].steepness = wJ["steepness"];
			if(wJ.contains("direction")) {
				waves_[i].direction.x = wJ["direction"][0];
				waves_[i].direction.y = wJ["direction"][1];
			}
		}
	}
	if(j.contains("stormWaves") && j["stormWaves"].is_array()) {
		const auto& stormJ = j["stormWaves"];
		int count = std::min(kStormWaves, (int)stormJ.size());
		for(int s = 0; s < count; ++s) {
			const auto& wJ = stormJ[s];
			if(wJ.contains("amplitude")) stormWaves_[s].amplitude = wJ["amplitude"];
			if(wJ.contains("frequency")) stormWaves_[s].frequency = wJ["frequency"];
			if(wJ.contains("steepness")) stormWaves_[s].steepness = wJ["steepness"];
			if(wJ.contains("angle")) stormWaves_[s].angle = wJ["angle"];
		}
	}
	RebuildActiveWaves();

	if(j.contains("nearFadeDistance")) {
		nearFadeDistance_ = j["nearFadeDistance"];
	}
	if(j.contains("farFadeDistance")) {
		farFadeDistance_ = j["farFadeDistance"];
	}
	if(j.contains("shadowStrength")) {
		shadowStrength_ = j["shadowStrength"];
	}
	if(j.contains("shadowReflectionStrength")) {
		shadowReflectionStrength_ = j["shadowReflectionStrength"];
	}

	// メッシュ生成は次のUpdateで行う（1000x1000分割だと1回で数百msかかるため、二重生成を避ける）
	isMeshDirty_ = true;

	isInitialized_ = true;
}

void WaterSurfaceComponent::SetTexture(const std::string& textureName) {
	GameObject* owner = GetGameObject();

	if(!owner) return;

	SceneContext* context = owner->GetContext();

	if(!context || !context->textureManager) return;

	texPath_ = textureName;
	// TextureManager からテクスチャをロードしてインデックスを取得
	texIndex_ = context->textureManager->LoadTexture(texPath_, false);
	// マテリアルにテクスチャインデックスをセット
	if(material_) {
		material_->SetTextureIndex(texIndex_);
	}
}

Vector2 WaterSurfaceComponent::GetWaterMin() const {
	if(!gameObject_) return Vector2(0.0f, 0.0f);	// フォールバック

	Vector3 pos = gameObject_->GetTransform().translate;
	Vector3 scale = gameObject_->GetTransform().scale;

	return Vector2(pos.x - (width_ * 0.5f) * scale.x, pos.z - (depth_ * 0.5f) * scale.z);
}

Vector2 WaterSurfaceComponent::GetWaterSize() const {
	if(!gameObject_) return Vector2(1.0f, 1.0f);

	Vector3 scale = gameObject_->GetTransform().scale;

	return Vector2(width_ * scale.x, depth_ * scale.z);
}

void WaterSurfaceComponent::FollowCamera() {
	auto& transform = GetGameObject()->GetTransform();

	// 頂点の間隔（ワールド）
	float stepX = width_ / static_cast<float>(subdivisionX_) * transform.scale.x;
	float stepZ = depth_ / static_cast<float>(subdivisionZ_) * transform.scale.z;
	if(stepX <= 0.0f || stepZ <= 0.0f) return;

	// カメラの位置（ワールド行列の4行目）
	const Matrix4x4& camWorld = CameraOrganizer::GetInstance()->GetCameraData().world;
	float camX = camWorld.m[3][0];
	float camZ = camWorld.m[3][2];

	// 頂点の間隔の倍数に丸めて移動する
	// 少しずつ動かすと、頂点が波を拾う位置が毎フレームずれて波がちらつく（スイミング）
	// 格子にそろえておけば、頂点はいつも同じワールドの点に乗るので見た目は変わらない
	transform.translate.x = std::floor(camX / stepX) * stepX;
	transform.translate.z = std::floor(camZ / stepZ) * stepZ;
}

void WaterSurfaceComponent::GenerateMesh() {
	// 頂点とインデックスのコンテナを用意
	std::vector<VertexData> vertices;
	std::vector<uint32_t> indices;

	int verCountX = subdivisionX_ + 1;
	int verCountZ = subdivisionZ_ + 1;

	float dx = width_ / static_cast<float>(subdivisionX_);
	float dz = depth_ / static_cast<float>(subdivisionZ_);
	float halfW = width_ * 0.5f;
	float halfD = depth_ * 0.5f;

	// 最終的な要素数は分割数から決まるので、先にまとめてメモリを確保しておく
	// （1000x1000分割だと頂点約100万・インデックス約600万）
	// さらに、push_backではなくポインタで直接書き込む
	// （Debugビルドではpush_backや[]のたびにSTLのチェックが走って遅いため）
	vertices.resize(static_cast<size_t>(verCountX) * verCountZ);
	indices.resize(static_cast<size_t>(subdivisionX_) * subdivisionZ_ * 6);

	// 頂点データの生成
	{
		SCOPE_TIMER("水面 頂点生成");
		VertexData* dstVertex = vertices.data();
		for(int z = 0; z < verCountZ; ++z) {
			float posZ = -halfD + z * dz;
			float v = static_cast<float>(z) / static_cast<float>(subdivisionZ_);

			for(int x = 0; x < verCountX; ++x) {
				float posX = -halfW + x * dx;
				float u = static_cast<float>(x) / static_cast<float>(subdivisionX_);

				VertexData vert{};
				vert.position = Vector4(posX, 0.0f, posZ, 1.0f);
				vert.texcoord = Vector2(u, v);
				vert.normal = Vector3(0.0f, 1.0f, 0.0f); // 上向き初期値
				*dstVertex++ = vert;
			}
		}
	}

	// インデックスの生成
	{
		SCOPE_TIMER("水面 インデックス生成");
		uint32_t* dstIndex = indices.data();
		for(int z = 0; z < subdivisionZ_; ++z) {
			for(int x = 0; x < subdivisionX_; ++x) {
				uint32_t i0 = z * verCountX + x;             // 左下
				uint32_t i1 = z * verCountX + (x + 1);       // 右下
				uint32_t i2 = (z + 1) * verCountX + x;       // 左上
				uint32_t i3 = (z + 1) * verCountX + (x + 1); // 右上

				// 三角形1 (左下 -> 左上 -> 右下)
				*dstIndex++ = i0;
				*dstIndex++ = i2;
				*dstIndex++ = i1;

				// 三角形2 (右下 -> 左上 -> 右上)
				*dstIndex++ = i1;
				*dstIndex++ = i2;
				*dstIndex++ = i3;
			}
		}
	}

	// 機能の取得
	auto* device = GetGameObject()->GetContext()->graphicsDevice;
	auto* heapManager = GetGameObject()->GetContext()->heapManager;

	// Meshの初期化
	{
		SCOPE_TIMER("水面 Mesh初期化(バッファ生成・転送)");
		mesh_ = std::make_unique<MyEngine::Rendering::StaticMesh>();
		mesh_->Initialize(device->GetDevice(), vertices, indices);
	}

	// Materialの初期化
	material_ = std::make_unique<MyEngine::Rendering::Material>();
	material_->Initialize(device, heapManager);
	material_->SetShadingModel(MyEngine::Rendering::ShadingModel::WaterSurface);
	material_->SetBlendMode(MyEngine::Rendering::BlendModeType::Alpha);
	SetTexture(texPath_);
}

void WaterSurfaceComponent::CollectRenderData(MyEngine::Rendering::RenderCollector* collector) const {
	if(!collector || !isVisible_) return;

	if(mesh_ && material_) {
		collector->Submit(*mesh_, material_.get(), GetTransformAddress(), "WaterSurface", GetCustomBufferAddress());
	}
}