#pragma once

class ConvertMotionData {
public:
	ConvertMotionData() = default;
	~ConvertMotionData() = default;

	// フィルターを掛けた値で更新する
	void Update(const Vector3& rawGyroData, const Vector3& rawAccelData, float dt);

	// コントローラーの接続が切れた時などに値をリセットする	
	void Reset();

	// アクセッサ
	const Vector3& GetGyro() const { return gyro_; }
	const Vector3& GetFilteredAccel() const { return filteredAccel_; }
	float GetRollDeg() const { return rollDeg_; }
	float GetPitchDeg() const { return pitchDeg_; }

private:
	Vector3 gyro_{};
	Vector3 filteredAccel_{};
	Vector3 gyroBias_{};          // 静止しているときのズレ
	float   tau_ = 0.1f;          // フィルタの時定数（秒）
	float   rollDeg_  = 0.0f;     // 左右の傾き（右がプラス）
	float   pitchDeg_ = 0.0f;     // 前後の傾き
	bool    hasSample_ = false;   // Reset直後の最初の1回目かどうか
};