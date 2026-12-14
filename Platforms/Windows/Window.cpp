#include "Window.h"
#include <windowsx.h>

namespace roundpc {
namespace {
constexpr wchar_t windowClass[] = L"OneMoreRound.Tideway.Native";
constexpr DWORD captioned = WS_OVERLAPPEDWINDOW;
constexpr DWORD borderless = WS_POPUP;
constexpr wchar_t title[] = L"One More Round";

MONITORINFO monitor(HWND window) {
    MONITORINFO info{};
    info.cbSize = sizeof info;
    HMONITOR target = window ? MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST)
                             : MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);
    if (!GetMonitorInfoW(target,&info)) {
        info.rcMonitor = {0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        info.rcWork = info.rcMonitor;
    }
    return info;
}

RECT fitWindow() {
    RECT area = monitor(nullptr).rcWork;
    int w = area.right-area.left, h = area.bottom-area.top;
    float scale = std::min({w*.90f/1920,h*.86f/1080,1.45f});
    RECT r{0,0,int(1920*scale),int(1080*scale)};
    AdjustWindowRectExForDpi(&r,captioned,FALSE,0,GetDpiForSystem());
    int width = r.right-r.left, height = r.bottom-r.top;
    int x = area.left+(w-width)/2, y = area.top+(h-height)/2;
    return {x,y,x+width,y+height};
}
} // namespace

Window::Window(Game& model, Controller* controls) : game(model), controller(controls) {
    HINSTANCE module = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.hInstance = module;
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = windowClass;
    wc.hIcon = LoadIconW(module,MAKEINTRESOURCEW(ROUND_ICON));
    wc.hIconSm = static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(ROUND_ICON),
                                                IMAGE_ICON,16,16,LR_SHARED));
    wc.hCursor = LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    if (!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Windows could not register the game window.");
    RECT r = fitWindow();
    HWND window = CreateWindowExW(0,windowClass,title,captioned,r.left,r.top,
                                   r.right-r.left,r.bottom-r.top,nullptr,nullptr,module,this);
    if (!window) throw std::runtime_error("Windows could not create the game window.");
    native = window;
    placement.length = sizeof placement;
}
Window::~Window() {
    if (native) DestroyWindow(native);
}

void Window::toggle() {
    game.prefs.fullscreen = !game.prefs.fullscreen;
    game.configDirty = true;
    ++game.saveVersion;
}

void Window::syncDisplay() {
    bool requested = game.prefs.fullscreen != 0;
    if (requested == fullscreen) return;
    fullscreen = requested;
    LONG_PTR style = GetWindowLongPtrW(native,GWL_STYLE);
    if (fullscreen) {
        GetWindowPlacement(native,&placement);
        GetWindowRect(native,&formerBounds);
        RECT area = monitor(native).rcMonitor;
        SetWindowLongPtrW(native,GWL_STYLE,(style & ~(captioned | WS_MAXIMIZE)) | borderless);
        SetWindowPos(native,HWND_TOP,area.left,area.top,area.right-area.left,area.bottom-area.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    } else {
        SetWindowLongPtrW(native,GWL_STYLE,(style & ~borderless) | captioned);
        if (!IsWindowVisible(native)) {
            // SetWindowPlacement can implicitly show a newly created window.
            SetWindowPos(native,nullptr,formerBounds.left,formerBounds.top,
                         formerBounds.right-formerBounds.left,formerBounds.bottom-formerBounds.top,
                         SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_HIDEWINDOW);
        } else {
            if (placement.showCmd == SW_HIDE) placement.showCmd = SW_SHOWNORMAL;
            SetWindowPlacement(native,&placement);
            SetWindowPos(native,nullptr,0,0,0,0,SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                                                SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
        }
    }
}

bool Window::dimensions(int& width, int& height) const {
    RECT r{};
    if (!GetClientRect(native,&r)) return false;
    width = r.right;
    height = r.bottom;
    return width > 0 && height > 0;
}

void Window::focusLost() {
    if (controller) controller->silence();
    if (GetCapture() == native) ReleaseCapture();
    input.clear();
    pauseOnReturn = isAction(game.page) || game.page == Page::Walkout || game.page == Page::Break;
}
void Window::pauseIfNeeded() {
    if (!pauseOnReturn) return;
    pauseOnReturn = false;
    game.pending = 0;
    game.pendingLook = 0;
    Controls pause;
    pause.pressed = PauseGame;
    pause.pad = game.padMode;
    pause.playStation = game.playStation;
    game.advance(Game::step,pause);
}

LRESULT CALLBACK Window::procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
    auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(handle,GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        window = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        window->native = handle;
        SetWindowLongPtrW(handle,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(window));
    }
    if (!window) return DefWindowProcW(handle,message,wp,lp);
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(handle,GWLP_USERDATA,0);
        window->native = nullptr;
        return DefWindowProcW(handle,message,wp,lp);
    }
    return window->dispatch(message,wp,lp);
}

LRESULT Window::dispatch(UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
        case WM_ENDSESSION: if (!wp) return 0; [[fallthrough]];
        case WM_CLOSE: case WM_DESTROY:
            if (controller) controller->silence();
            closing = true;
            return 0;
        case WM_ACTIVATEAPP:
            active = wp != 0;
            if (!active) focusLost();
            return 0;
        case WM_SETFOCUS: active = true; return 0;
        case WM_KILLFOCUS: active = false; focusLost(); return 0;
        case WM_ENTERSIZEMOVE: case WM_ENTERMENULOOP:
            resizing = true;
            focusLost();
            return 0;
        case WM_EXITSIZEMOVE: case WM_EXITMENULOOP:
            resizing = false;
            return 0;
        case WM_SIZE:
            minimized = wp == SIZE_MINIMIZED;
            if (minimized) focusLost();
            return 0;
        case WM_GETMINMAXINFO: {
            if (fullscreen) return 0;
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            UINT dpi = GetDpiForWindow(native);
            RECT area = monitor(native).rcWork;
            RECT small{0,0,704,396};
            AdjustWindowRectExForDpi(&small,captioned,FALSE,0,dpi);
            info->ptMinTrackSize.x = std::min(area.right-area.left,small.right-small.left);
            info->ptMinTrackSize.y = std::min(area.bottom-area.top,small.bottom-small.top);
            return 0;
        }
        case WM_DPICHANGED: {
            RECT rect = fullscreen ? monitor(native).rcMonitor : *reinterpret_cast<RECT*>(lp);
            SetWindowPos(native,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_DISPLAYCHANGE:
            if (fullscreen) {
                RECT rect = monitor(native).rcMonitor;
                SetWindowPos(native,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN && (lp & (1u<<29))) {
                if (!(lp & (1u<<30))) toggle();
                return 0;
            }
            break; // Preserve Alt+F4 and system navigation.
        case WM_KEYUP:
        case WM_KEYDOWN: {
            bool down = message == WM_KEYDOWN;
            UINT code = UINT(wp);
            if (code == VK_F11) {
                if (down && !(lp & (1u<<30))) toggle();
                return 0;
            }
            if (code == VK_SHIFT)
                code = MapVirtualKeyW(UINT((lp>>16)&0xff),MAPVK_VSC_TO_VK_EX);
            input.key(code,down);
            return 0;
        }
        case WM_MOUSEMOVE:
            input.pointer(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP:
            input.pointer(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            if (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP)
                input.click(message == WM_LBUTTONDOWN);
            else input.secondary(game.page,message == WM_RBUTTONDOWN);
            if (input.captured()) SetCapture(native);
            else if (GetCapture() == native) ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            input.secondary(game.page,false);
            input.click(false);
            return 0;
        case WM_MOUSEWHEEL:
            if (!isAction(game.page)) input.wheel(GET_WHEEL_DELTA_WPARAM(wp));
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(input.looking() ? nullptr : LoadCursorW(nullptr,IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(native,&ps);
            EndPaint(native,&ps);
            return 0;
        }
    }
    return DefWindowProcW(native,message,wp,lp);
}

} // namespace roundpc
