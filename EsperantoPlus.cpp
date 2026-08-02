#include <windows.h>
#include <string>
#include <map>
#include <vector>
#include <algorithm>
#include <iostream>

using namespace std;

bool g_replacementEnabled = true;

// 替换规则表
std::map<std::wstring, std::wstring> g_mapping = {
    {L"ch",   L"\x0109"},
    {L"j",   L"\x011d"},
    {L"hh", L"\x0125"},
    {L"rr",  L"\x0135"},
    {L"sh",  L"\x015d"},
    {L"w",  L"\x016d"},
    {L"y",  L"j"},
    
    {L"Ch",   L"\x0108"},
	{L"J",   L"\x011c"},
	{L"Hh", L"\x0124"},
	{L"Rr",  L"\x0134"},
	{L"Sh",  L"\x015c"},
	{L"W",  L"\x016c"},
    {L"Y",  L"J"},
    
    {L"CH",   L"\x0108"},
	{L"HH", L"\x0124"},
	{L"RR",  L"\x0134"},
	{L"SH",  L"\x015c"},
    
};

HHOOK g_hHook = nullptr;
std::wstring g_buffer;

// 发送退格键
void SendBackspaces(int count) {
    if (count <= 0) return;
    INPUT ip = {0};
    ip.type = INPUT_KEYBOARD;
    ip.ki.wVk = VK_BACK;
    for (int i = 0; i < count; ++i) {
    	Sleep(10);
        SendInput(1, &ip, sizeof(INPUT));
        ip.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &ip, sizeof(INPUT));
        ip.ki.dwFlags = 0;
    }
}

// 发送单个 Unicode 字符
void SendUnicodeChar(wchar_t ch) {
    INPUT ip = {0};
    ip.type = INPUT_KEYBOARD;
    ip.ki.wVk = 0;
    ip.ki.wScan = ch;
    ip.ki.dwFlags = KEYEVENTF_UNICODE;
    SendInput(1, &ip, sizeof(INPUT));
    ip.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    SendInput(1, &ip, sizeof(INPUT));
}

// 发送 Unicode 字符串
void SendUnicodeString(const std::wstring& str) {
    for (wchar_t ch : str) {
    	Sleep(10);
        SendUnicodeChar(ch);
    }
}

wchar_t GetCharFromKey(KBDLLHOOKSTRUCT* pKbd) {
    // 1. 获取基本字符（不考虑 Shift，取小写或符号的未按Shift状态）
    UINT scanCode = MapVirtualKeyW(pKbd->vkCode, MAPVK_VK_TO_VSC);
    wchar_t baseChar = (wchar_t)MapVirtualKeyW(pKbd->vkCode, MAPVK_VK_TO_CHAR);
    
    // 对字母键（A-Z）手动处理大小写
    if (pKbd->vkCode >= 'A' && pKbd->vkCode <= 'Z') {
        // 检测 Shift 是否按下（包括物理 Shift 和 CapsLock）
        bool shiftPressed = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        bool capsLockOn = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
        
        // 异或规则：Shift XOR CapsLock 决定大写
        bool upper = shiftPressed ^ capsLockOn;
        
        wchar_t letter = L'a' + (pKbd->vkCode - 'A');
        return upper ? towupper(letter) : letter;
    }
    
    // 非字母键：直接使用 MapVirtualKey 结果，但需要考虑 Shift 对符号的影响
    // MapVirtualKey 在无 Shift 时返回符号的低位，有 Shift 时需要额外处理
    // 简便做法：使用 ToUnicode（它对符号也正确，但需要提供正确的键盘状态）
    BYTE keyboardState[256];
    GetKeyboardState(keyboardState);
    wchar_t wc[2] = {0};
    int ret = ToUnicode(pKbd->vkCode, scanCode, keyboardState, wc, 2, 0);
    if (ret == 1) return wc[0];
    if (ret == 2) return wc[0];  // 代理对简化
    
    // 保底：返回 baseChar
    return baseChar;
}

// 键盘钩子回调
LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
        KBDLLHOOKSTRUCT* p = (KBDLLHOOKSTRUCT*)lParam;
        
        // 检测 ESC 键：切换替换功能的启用状态
        if (p->vkCode == VK_ESCAPE) {
            g_replacementEnabled = !g_replacementEnabled;   // 翻转状态
            cout<<"替换规则已";
            if(g_replacementEnabled){
            	MessageBeep(MB_OK);
				cout<<"启用";
			}else{
				MessageBeep(0x10);
				cout<<"禁用";
			}
			cout<<endl;
            
            
            // 拦截 ESC 键，不让它传递给前台窗口
            return 1;
        }
        
        // 如果替换功能被禁用，则直接放行所有按键
        if (!g_replacementEnabled) {
            return CallNextHookEx(g_hHook, nCode, wParam, lParam);
        }
        
        wchar_t ch = GetCharFromKey(p);
        if (ch != 0 && (ch >= 32 || ch == L'\t' || ch == L'\r')) {
            g_buffer.push_back(ch);
            
            bool matchedPrefix = false;
            std::wstring matchedKey;
            for (const auto& pair : g_mapping) {
                const std::wstring& key = pair.first;
                if (key.size() >= g_buffer.size() && key.compare(0, g_buffer.size(), g_buffer) == 0) {
                    matchedPrefix = true;
                    if (key.size() == g_buffer.size()) {
                        matchedKey = key;
                    }
                }
            }
            
            // 在 LowLevelKeyboardProc 中，完全匹配后的处理
			if (!matchedKey.empty()) {
			    int visibleChars = (int)matchedKey.size() - 1;   // 已显示的字符数
			    if (visibleChars > 0) {
			        SendBackspaces(visibleChars);
			    }
			    SendUnicodeString(g_mapping[matchedKey]);
			    g_buffer.clear();
			    return 1;   // 拦截当前按键
			}
            
            if (!matchedPrefix) {
                g_buffer.clear();
            }
        } else {
            g_buffer.clear();
        }
    }
    return CallNextHookEx(g_hHook, nCode, wParam, lParam);
}

// 入口函数
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // 使用宽字符版本的 SetWindowsHookExW
    g_hHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, hInstance, 0);
    if (!g_hHook) {
        MessageBoxW(nullptr, L"无法安装键盘钩子！程序启动失败！", L"错误", MB_ICONERROR);
        return 1;
    }
    
    cout<<"程序已启动，替换规则已生效。"<<endl;
    
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    
    UnhookWindowsHookEx(g_hHook);
    return 0;
}
