#include "PCH.h"
#include "InputManager.h"
#include "GameTime.h"

// XInput用のButtonを、SDLのボタンに変換する
static SDL_GamepadButton ToSdl(Button b) {
	switch (b) {
	case Button::A:            return SDL_GAMEPAD_BUTTON_EAST;
	case Button::B:            return SDL_GAMEPAD_BUTTON_SOUTH;
	case Button::X:            return SDL_GAMEPAD_BUTTON_NORTH;
	case Button::Y:            return SDL_GAMEPAD_BUTTON_WEST;
	case Button::L:            return SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
	case Button::R:            return SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
	case Button::CROSS_UP:     return SDL_GAMEPAD_BUTTON_DPAD_UP;
	case Button::CROSS_DOWN:   return SDL_GAMEPAD_BUTTON_DPAD_DOWN;
	case Button::CROSS_LEFT:   return SDL_GAMEPAD_BUTTON_DPAD_LEFT;
	case Button::CROSS_RIGHT:  return SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
	case Button::START:        return SDL_GAMEPAD_BUTTON_START;   // ＋ボタン
	case Button::BACK:         return SDL_GAMEPAD_BUTTON_BACK;    // －ボタン
	case Button::PUSHIN_LEFT:  return SDL_GAMEPAD_BUTTON_LEFT_STICK;
	case Button::PUSHIN_RIGHT: return SDL_GAMEPAD_BUTTON_RIGHT_STICK;
	}
	return SDL_GAMEPAD_BUTTON_INVALID;
}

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

bool InputManager::PushButton(Button b) {
	return gamePad_->PushButton(b) || sdl_->Push(ToSdl(b));
}

bool InputManager::TriggerButton(Button b) {
	return gamePad_->TriggerButton(b) || sdl_->Trigger(ToSdl(b));
}

bool InputManager::ReleaseButton(Button b) {
	return gamePad_->ReleaseButton(b) || sdl_->Release(ToSdl(b));
}

Vector2 InputManager::GetStick(LR dir) {
	// 足し算にすると2台同時に倒したとき1を超えるので、倒れている量が大きいほうを使う
	Vector2 x = gamePad_->IsConnection() ? gamePad_->GetStick(dir) : Vector2{};
	Vector2 s = sdl_->GetStick(dir);
	return (s.x * s.x + s.y * s.y > x.x * x.x + x.y * x.y) ? s : x;
}

void InputManager::Finalize() {
	sdl_->Finalize();
}

void InputManager::EndFrame() {
	rawInput_->EndFrame();
}