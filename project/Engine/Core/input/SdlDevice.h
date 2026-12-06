#pragma once
#include "GamePad.h" // LR を使うため

class SdlDevice {
public:
	SdlDevice();

	~SdlDevice() = default;

	void Update();

	void Finalize();

	bool IsConnected() const { return device_ != nullptr; }
	const Vector3& GetGyro()  const { return gyro_; }   // rad/s
	const Vector3& GetAccel() const { return accel_; }  // m/s^2

	// ボタン（範囲外の値（INVALIDなど）が来たら false）
	bool Push(SDL_GamepadButton b)    const { return IsValid(b) && cur_[b]; }
	bool Trigger(SDL_GamepadButton b) const { return IsValid(b) && cur_[b] && !pre_[b]; }
	bool Release(SDL_GamepadButton b) const { return IsValid(b) && !cur_[b] && pre_[b]; }

	// スティック（-1〜1、XInputに合わせて上がプラス）
	Vector2 GetStick(LR dir) const;

private:
	void Open(SDL_JoystickID id);

	void Close();

	static bool IsValid(SDL_GamepadButton b) {
		return b > SDL_GAMEPAD_BUTTON_INVALID && b < SDL_GAMEPAD_BUTTON_COUNT;
	}

private:
	// デバイス本体
	SDL_Gamepad* device_ = nullptr;

	//　ジョイコンのID
	SDL_JoystickID id_ = 0;

	// ジャイロ
	Vector3 gyro_{};

	// 加速度
	Vector3 accel_{};

	// ボタン用の変数
	bool cur_[SDL_GAMEPAD_BUTTON_COUNT]{};
	bool pre_[SDL_GAMEPAD_BUTTON_COUNT]{};

	// スティックのデッドゾーン（XInputの 7849/32767 と同じくらい）
	float stickDeadZone_ = 0.24f;
};