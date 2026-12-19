#include "input/SensorInput.h"
#include "base/Logger.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

// SensorInput.cpp が使う Logger の代わり。エンジン全体をリンクしないで済ませる。警告の回数も数える
namespace
{
int g_warningCount = 0;
}
namespace KCE::Logger
{
void Log(const std::string& message, LogLevel level)
{
	if (level == LogLevel::Warning)
	{
		++g_warningCount;
	}
	std::printf("[log] %s\n", message.c_str());
}
} // namespace KCE::Logger

using KCE::SensorInput;

int main()
{
	SensorInput* sensor = SensorInput::GetInstance();

	// 何も届いていなければ未接続で、全部 0。未接続のときは警告しない
	sensor->Update();
	assert(!sensor->IsConnected());
	assert(sensor->GetValue("A0") == 0.0f && !sensor->IsOn("D2"));
	assert(g_warningCount == 0);

	// 名前で読める
	sensor->InjectLine("A0:512,D2:1");
	sensor->Update();
	assert(sensor->IsConnected());
	assert(sensor->GetValue("A0") == 512.0f && sensor->GetValue("D2") == 1.0f);
	assert(sensor->IsOn("D2") && sensor->IsTriggered("D2") && !sensor->IsReleased("D2"));

	// 並びの順番が変わっても同じ名前で読める
	sensor->InjectLine("D2:1,A0:600");
	sensor->Update();
	assert(sensor->GetValue("A0") == 600.0f && sensor->GetPrevValue("A0") == 512.0f);
	assert(sensor->IsOn("D2") && !sensor->IsTriggered("D2"));

	// 届かないフレームは値を保持する
	sensor->Update();
	assert(sensor->GetValue("A0") == 600.0f);

	// 1 フレームに何行も届いたら、名前ごとに最新・最大・最小を持つ
	sensor->InjectLine("A0:100,D2:1");
	sensor->InjectLine("D2:1,A0:900");
	sensor->InjectLine("A0:300,D2:0");
	sensor->Update();
	assert(sensor->GetValue("A0") == 300.0f);
	assert(sensor->GetMax("A0") == 900.0f && sensor->GetMin("A0") == 100.0f);
	// 最後は 0 でも、フレーム中に 1 があったのでオンのまま
	assert(sensor->IsOn("D2"));

	// 次のフレームで離した扱い
	sensor->Update();
	assert(!sensor->IsOn("D2") && sensor->IsReleased("D2"));
	assert(sensor->GetMax("A0") == 300.0f && sensor->GetMin("A0") == 300.0f);

	// 一瞬だけの押下（同じフレーム内で 1 → 0）も取りこぼさない
	sensor->InjectLine("D2:1");
	sensor->InjectLine("D2:0");
	sensor->Update();
	assert(sensor->IsTriggered("D2"));
	sensor->Update();
	assert(sensor->IsReleased("D2"));

	// 意味の名前、小数・負の数・空白入り。大文字と小文字は区別する
	sensor->InjectLine(" SLAP : -1.5 , press_1:0.25 ");
	sensor->Update();
	assert(sensor->GetValue("SLAP") == -1.5f && sensor->GetValue("press_1") == 0.25f);
	assert(!sensor->Has("slap") && sensor->Has("SLAP"));

	// 最後の行に入っていない名前は届いていない扱い。警告は名前ごとに 1 回だけ
	const int warningsBefore = g_warningCount;
	assert(!sensor->Has("A0") && sensor->GetValue("A0") == 0.0f);
	sensor->GetValue("A0");
	sensor->IsOn("A0");
	assert(g_warningCount == warningsBefore + 1);

	// 形が崩れた行は丸ごと無視する（前の値のまま）
	sensor->InjectLine("hello");
	sensor->InjectLine("512,1");          // 名前のない古い形式
	sensor->InjectLine("A0:abc");
	sensor->InjectLine("A0:1,,D2:1");
	sensor->InjectLine("A0:1,");
	sensor->InjectLine(":5");
	sensor->InjectLine("A-0:5");
	sensor->InjectLine("ABCDEFGHIJKLMNOPQ:1"); // 名前が長すぎる
	sensor->InjectLine("");
	sensor->Update();
	assert(sensor->GetValue("SLAP") == -1.5f);

	// 同じ名前が 2 回あったら後のほう
	sensor->InjectLine("A0:1,A0:2");
	sensor->Update();
	assert(sensor->GetValue("A0") == 2.0f);

	// 上限を超えた名前は捨てる
	std::string many;
	for (int i = 0; i < 18; ++i)
	{
		many += (i ? "," : "") + std::string("C") + std::to_string(i) + ":" + std::to_string(i);
	}
	sensor->InjectLine(many);
	sensor->Update();
	assert(sensor->GetValue("C15") == 15.0f && !sensor->Has("C16"));

	// しばらく届かなければ未接続になり、全部 0
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	sensor->Update();
	assert(!sensor->IsConnected());
	assert(sensor->GetValue("C1") == 0.0f);

	// 存在しないポートでも落ちず、未接続のまま。切断で受信スレッドが止まる
	sensor->Connect("COM250");
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	sensor->Update();
	assert(!sensor->IsConnected());
	sensor->Disconnect();

	sensor->Finalize();
	std::printf("SensorInputTests: OK\n");
	return 0;
}
