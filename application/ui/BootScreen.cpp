#include "BootScreen.h"

#include <windows.h>
#include <cwchar>

namespace
{
// engine の WinApp が付けるウィンドウクラス名
constexpr const wchar_t* kWindowClass = L"CG2WindowClass";
// 色は通り抜けの絵と題名に合わせる
constexpr COLORREF kBack = RGB(10, 10, 30);
constexpr COLORREF kInk = RGB(232, 236, 255);
constexpr COLORREF kNoteInk = RGB(150, 172, 210);
// 文字の高さと余白は、画面の高さを割って決める
constexpr int kTitleDivisor = 9;
constexpr int kNoteDivisor = 40;
constexpr int kMarginDivisor = 17;

HHOOK hook = nullptr;

void DrawLine(HDC dc, const wchar_t* text, const wchar_t* face, int height, COLORREF color, RECT area, UINT format)
{
	HFONT font = CreateFontW(-height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
	const HGDIOBJ old = SelectObject(dc, font);
	SetTextColor(dc, color);
	DrawTextW(dc, text, -1, &area, format | DT_SINGLELINE);
	SelectObject(dc, old);
	DeleteObject(font);
}

void Paint(HWND window)
{
	RECT area{};
	GetClientRect(window, &area);
	const HDC dc = GetDC(window);
	const HBRUSH brush = CreateSolidBrush(kBack);
	FillRect(dc, &area, brush);
	DeleteObject(brush);
	SetBkMode(dc, TRANSPARENT);
	const int height = area.bottom - area.top;
	DrawLine(dc, L"電脳蝕界", L"Yu Mincho", height / kTitleDivisor, kInk, area, DT_CENTER | DT_VCENTER);
	InflateRect(&area, -height / kMarginDivisor, -height / kMarginDivisor);
	DrawLine(dc, L"読み込み中……", L"Yu Gothic UI", height / kNoteDivisor, kNoteInk, area, DT_RIGHT | DT_BOTTOM);
	ReleaseDC(window, dc);
}

LRESULT CALLBACK AfterMessage(int code, WPARAM wparam, LPARAM lparam)
{
	const CWPRETSTRUCT* message = reinterpret_cast<const CWPRETSTRUCT*>(lparam);
	if (code == HC_ACTION && (message->message == WM_CREATE || message->message == WM_SIZE || message->message == WM_ACTIVATE))
	{
		wchar_t name[32]{};
		GetClassNameW(message->hwnd, name, static_cast<int>(_countof(name)));
		if (std::wcscmp(name, kWindowClass) == 0)
		{
			if (message->message == WM_CREATE)
			{
				// 出る瞬間から暗くする。ブラシはウィンドウクラスが終了まで持つので消さない
				SetClassLongPtrW(message->hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(CreateSolidBrush(kBack)));
			}
			else if (IsWindowVisible(message->hwnd))
			{
				Paint(message->hwnd);
			}
		}
	}
	return CallNextHookEx(nullptr, code, wparam, lparam);
}
}

namespace BootScreen
{
void Begin()
{
	hook = SetWindowsHookExW(WH_CALLWNDPROCRET, AfterMessage, nullptr, GetCurrentThreadId());
}

void End()
{
	if (hook)
	{
		UnhookWindowsHookEx(hook);
		hook = nullptr;
	}
}
}
