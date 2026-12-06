#pragma once
#include "RawInput.h"
#include "GamePad.h"
#include "SdlDevice.h"
#include "ConvertMotionData.h"

class InputManager {
public:
	// シングルトンインスタンスの取得
	static InputManager* GetInstance();

	void Initialize(HWND hwnd);

	void Update ();

	void Finalize();

	//preKeys更新用
	void EndFrame ();

	// padの入力をまとめる（XInputのパッドとJoy-Con(SDL)のどちらでも反応する）
	bool PushButton(Button b);
	bool TriggerButton(Button b);
	bool ReleaseButton(Button b);
	// 倒れている量が大きいほうのスティックを返す（-1〜1、上がプラス）
	Vector2 GetStick(LR dir);

	RawInput* GetRawInput () { return rawInput_.get (); }
	GamePad* GetGamePad () { return gamePad_.get (); }
	SdlDevice* GetSdlDevice() { return sdl_.get(); }
	ConvertMotionData* GetConvertMotionData() { return motion_.get(); }

private:
	InputManager() = default;
	~InputManager() = default;

	// コピー・移動禁止
	InputManager(const InputManager&) = delete;
	InputManager& operator=(const InputManager&) = delete;
	InputManager(InputManager&&) = delete;
	InputManager& operator=(InputManager&&) = delete;

private://メンバ変数
	std::unique_ptr<RawInput> rawInput_;
	std::unique_ptr<GamePad> gamePad_;
	std::unique_ptr<SdlDevice> sdl_;
	std::unique_ptr<ConvertMotionData> motion_;

	bool wasConnected_ = false;
};