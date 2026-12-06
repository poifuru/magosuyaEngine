#include "PCH.h"
#include "SdlDevice.h"

SdlDevice::SdlDevice() {
	// SDLを入れられているかの確認
	if (!SDL_Init(SDL_INIT_GAMEPAD)) {
		Logger::GetInstance()->Log(SDL_GetError());
	} else {
		Logger::GetInstance()->Log("SDLの初期化完了\n");
	}
}

void SdlDevice::Update() {
	// SDL_Eventに1フレーム内の出来事をため込んでる
	SDL_Event e;

	// Event(&e)から取り出した出来事1件をPollEventに送って処理させる
	// PollEventの中でジョイコンからデータを呼んでセンサーの値を最新にする処理が走っているので
	// イベントを処理しない時も毎フレーム呼ばないといけない
	while (SDL_PollEvent(&e)) {
		// device_の中身がない且つコントローラーの接続があった場合にそのIDをOpenに教える
		if (e.type == SDL_EVENT_GAMEPAD_ADDED && !device_) Open(e.gdevice.which);

		// 開いてるIDのコントローラーの時にそれを閉じる
		if (e.type == SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which == id_) Close();
	}

	// ボタンの状態更新
	std::copy(std::begin(cur_), std::end(cur_), std::begin(pre_));   // 前フレームの状態として保存
	for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
		cur_[i] = device_ && SDL_GetGamepadButton(device_, static_cast<SDL_GamepadButton>(i));
	}

	// device_が接続されているときの更新処理
	if (device_) {
		float v[3];
		// センサーからジャイロの数値を取得
		if (SDL_GetGamepadSensorData(device_, SDL_SENSOR_GYRO,  v, 3)) gyro_  = {v[0], v[1], v[2]};

		// センサーから加速度の数値を取得
		if (SDL_GetGamepadSensorData(device_, SDL_SENSOR_ACCEL, v, 3)) accel_ = {v[0], v[1], v[2]};
	}
}

void SdlDevice::Finalize() {
	Close();
	SDL_Quit();
}

void SdlDevice::Open(SDL_JoystickID id) {
	// Eventから取り出したIDのコントローラーを実際に接続する
	SDL_Gamepad* gp = SDL_OpenGamepad(id);

	// 接続失敗していないかのチェック
	// 接続までに電池が切れたり、Steamとかの別アプリが接続しちゃってると失敗する
	if (!gp) {
		Logger::GetInstance()->Log(std::string("[SDL] Open失敗: ") + SDL_GetError() + "\n");
		return;
	}

	// 成功したらメンバに保存
	device_ = gp;
	id_     = id;

	// コントローラーの名前と種類をログに出す
	const char* name = SDL_GetGamepadName(gp);
	const char* type = SDL_GetGamepadStringForType(SDL_GetGamepadType(gp));
	Logger::GetInstance()->Log(std::format("[SDL] 接続: {} / type={} / id={}\n",
										   name ? name : "(不明)", type ? type : "(不明)", id));

	// センサーは標準ではオフ。コントローラーがセンサーを持っているか確認してからオンにする
	for (SDL_SensorType s : { SDL_SENSOR_GYRO, SDL_SENSOR_ACCEL }) {
		if (SDL_GamepadHasSensor(gp, s)) {
			SDL_SetGamepadSensorEnabled(gp, s, true);
		} else {
			Logger::GetInstance()->Log("[SDL] センサーがない\n");
		}
	}
}

Vector2 SdlDevice::GetStick(LR dir) const {
	if (!device_) return {};
	const SDL_GamepadAxis ax = (dir == LR::Left) ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_RIGHTX;
	const SDL_GamepadAxis ay = (dir == LR::Left) ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_RIGHTY;

	Vector2 v = {
		 SDL_GetGamepadAxis(device_, ax) / 32767.0f,
		-SDL_GetGamepadAxis(device_, ay) / 32767.0f,   // SDLは下がプラスなので、XInputに合わせて反転
	};
	v.x = std::clamp(v.x, -1.0f, 1.0f);   // -32768 のとき -1 を少し超えるので
	v.y = std::clamp(v.y, -1.0f, 1.0f);

	if (std::abs(v.x) < stickDeadZone_) v.x = 0.0f;
	if (std::abs(v.y) < stickDeadZone_) v.y = 0.0f;
	return v;
}

void SdlDevice::Close() {
	if (!device_) return;           // 二重に閉じるのを防ぐ
	SDL_CloseGamepad(device_);
	device_ = nullptr;
	id_     = 0;                    // SDLのIDは1から始まるので、0を「なし」として使える
	gyro_   = {};
	accel_  = {};                   // 抜けたあとに古い値が残らないように
	for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
		cur_[i] = false;
		pre_[i] = false;
	}
	Logger::GetInstance()->Log("[SDL] 切断\n");
}
