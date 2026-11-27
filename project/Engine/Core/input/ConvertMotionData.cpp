#include "PCH.h"
#include "ConvertMotionData.h"

void ConvertMotionData::Update(const Vector3& rawGyroData, const Vector3& rawAccelData, float dt) {
	gyro_ = rawGyroData - gyroBias_;

	// 一度目のデータ取得時(前フレームのデータがない場合)
	if(!hasSample_) {
		if (rawAccelData.x == 0 && rawAccelData.y == 0 && rawAccelData.z == 0) return;  // まだデータが来ていない
		filteredAccel_ = rawAccelData;
		hasSample_ = true;
	}
	else {
		float k = 1 - std::exp(-dt / tau_);
		filteredAccel_ += (rawAccelData - filteredAccel_) * k;
	}

	// 角度と傾きを出す
	const Vector3& a = filteredAccel_;
	float roll = std::atan2(-a.x, std::sqrt(a.y * a.y + a.z * a.z));
	float pitch = std::atan2(a.z, std::sqrt(a.x * a.x + a.y * a.y));

	// degに変換して代入
	rollDeg_ = roll * (180.0f / std::numbers::pi_v<float>);
	pitchDeg_ = pitch * (180.0f / std::numbers::pi_v<float>);
}

void ConvertMotionData::Reset() {
	gyro_ = { 0.0f, 0.0f, 0.0f };
	rollDeg_ = 0.0f;
	pitchDeg_ = 0.0f;
	hasSample_ = false;
}