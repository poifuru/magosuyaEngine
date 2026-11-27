#pragma once

class SdlDevice {
public:
	SdlDevice();

	~SdlDevice() = default;

	void Update();

	void Finalize();

	bool IsConnected() const { return device_ != nullptr; }
	const Vector3& GetGyro()  const { return gyro_; }   // rad/s
	const Vector3& GetAccel() const { return accel_; }  // m/s^2

private:
	void Open(SDL_JoystickID id);

	void Close();

private:
	// デバイス本体
	SDL_Gamepad* device_ = nullptr;

	//　ジョイコンのID
	SDL_JoystickID id_ = 0;

	// ジャイロ
	Vector3 gyro_{};

	// 加速度
	Vector3 accel_{};
};