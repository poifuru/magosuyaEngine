#include "PCH.h"
#include "InputManager.h"
#include "GameTime.h"

InputManager* InputManager::GetInstance() {
	static InputManager instance;
	return &instance;
}

void InputManager::Initialize(HWND hwnd) {
	rawInput_ = std::make_unique<RawInput>(hwnd);

	gamePad_ = std::make_unique<GamePad>();

	sdl_ = std::make_unique<SdlDevice>();

	motion_ = std::make_unique<ConvertMotionData>();
}

void InputManager::Update() {
	gamePad_->Update();

	sdl_->Update();

	const bool connected = sdl_->IsConnected();
	if(connected && !wasConnected_) {
		motion_->Reset();
	}
	wasConnected_ = connected;

	if (connected) {                      // つながっているときだけ更新する
		motion_->Update(sdl_->GetGyro(), sdl_->GetAccel(), Time::GetUnscaledDeltaTime());
	}
}

void InputManager::Finalize() {
	sdl_->Finalize();
}

void InputManager::EndFrame() {
	rawInput_->EndFrame();
}