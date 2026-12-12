#pragma once

// Only track the three modifiers. Any other key cancels the gesture.
struct OverviewChord {
    unsigned held{};
    bool armed{}, cancelled{};
    bool Update(DWORD key, bool pressed) {
        unsigned bit{};
        switch (key) {
        case VK_LWIN: bit=1; break;
        case VK_RWIN: bit=2; break;
        case VK_LCONTROL: case VK_CONTROL: bit=4; break;
        case VK_RCONTROL: bit=8; break;
        case VK_LSHIFT: case VK_SHIFT: bit=16; break;
        case VK_RSHIFT: bit=32; break;
        default:
            if (held && pressed) cancelled=true;
            return false;
        }
        if (pressed) {
            held |= bit;
            if ((held&3) && (held&12) && (held&48)) armed=true;
        } else {
            held &= ~bit;
            if (!held) {
                const bool fire=armed && !cancelled;
                armed=cancelled=false;
                return fire;
            }
        }
        return false;
    }
};

inline HWND chordTarget{};
inline constexpr UINT chordMessage = WM_APP + 7;
inline LRESULT CALLBACK OverviewKeyboard(int code, WPARAM message, LPARAM data) {
    static OverviewChord chord;
    if (code==HC_ACTION) {
        const auto& event=*reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
        if (!(event.flags & LLKHF_INJECTED)) {
            if (chord.Update(event.vkCode, message==WM_KEYDOWN || message==WM_SYSKEYDOWN) &&
                !(GetAsyncKeyState(VK_MENU)&0x8000))
                PostMessageW(chordTarget,chordMessage,0,0);
        }
    }
    return CallNextHookEx(nullptr,code,message,data);
}
