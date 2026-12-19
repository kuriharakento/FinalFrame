// 自作コントローラー用のサンプル（Arduino Nano Every + コネクタ付き拡張ボード）
//
// kPins に書いたピンの値を「ピン名:値」にして、カンマ区切りで 1 行ずつ、一定の周期で PC に送る。
//   例: "A5:512,A2:300\n"
// ゲーム側（KCE::SensorInput）は名前で読む。名前の一覧は application/input/SensorNames.h。
//
// - Analog : analogRead の値（0〜1023）を送る。A0〜A3, A6, A7 で使える
// - Digital: スイッチ用。内部プルアップを使い、押している（LOW）間 1、離している間 0 を送る
// - 形の違う行（デバッグ用の Serial.println("hello") など）はゲーム側で無視される
//
// 使うピンだけを kPins に並べる。全部並べると 1 行が長くなり、115200bps では送りきれなくなる。
// D0 / D1 も使える（Nano Every の USB シリアルは別の線なので、ぶつからない）。

enum class Mode
{
	Analog,
	Digital
};

struct Pin
{
	const char* name; // ゲーム側で読む名前（SensorNames.h と合わせる）
	int pin;
	Mode mode;
};

// ---- 使うピン。つないだセンサーに合わせて書き換える ----
const Pin kPins[] = {
	{ "A5", A5, Mode::Analog },  // メイン操作の感圧センサー（SensorName::kPrimary）。I2C のコネクタの SCL
	{ "A2", A2, Mode::Analog },  // サブ操作のセンサー（SensorName::kSecondary）
	// { "D2", 2, Mode::Digital },
	// { "D3", 3, Mode::Digital },
	// { "D4", 4, Mode::Digital },
	// { "D5", 5, Mode::Digital },
	// { "D6", 6, Mode::Digital },
	// { "D7", 7, Mode::Digital },
	// { "D0", 0, Mode::Digital },
	// { "D1", 1, Mode::Digital },
	// { "A1", A1, Mode::Analog },
	// { "A3", A3, Mode::Analog },
	// { "A6", A6, Mode::Analog },
	// { "A7", A7, Mode::Analog },
};
const int kPinCount = sizeof(kPins) / sizeof(kPins[0]);

// 送る周期（ミリ秒）。5 で 200 回/秒
const unsigned long kSendIntervalMs = 5;

unsigned long lastSendMs = 0;

void setup()
{
	// ゲーム側の Connect の通信速度と合わせる
	Serial.begin(115200);
	for (int i = 0; i < kPinCount; ++i)
	{
		if (kPins[i].mode == Mode::Digital)
		{
			pinMode(kPins[i].pin, INPUT_PULLUP);
		}
	}
}

void loop()
{
	const unsigned long now = millis();
	if (now - lastSendMs < kSendIntervalMs)
	{
		return;
	}
	lastSendMs = now;

	for (int i = 0; i < kPinCount; ++i)
	{
		if (i > 0)
		{
			Serial.print(',');
		}
		Serial.print(kPins[i].name);
		Serial.print(':');
		if (kPins[i].mode == Mode::Analog)
		{
			Serial.print(analogRead(kPins[i].pin));
		}
		else
		{
			Serial.print(digitalRead(kPins[i].pin) == LOW ? 1 : 0);
		}
	}
	Serial.print('\n');
}
