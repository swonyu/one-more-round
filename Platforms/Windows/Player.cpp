#include "Window.h"
#include "Journal.h"
#include "Audio.h"
#include "Renderer.h"
#include <chrono>
#include <cwchar>

namespace roundpc {
namespace {
using Clock = std::chrono::steady_clock;

void pauseForInterruption(Game& game) {
    if (!isAction(game.page) && game.page != Page::Walkout && game.page != Page::Break) return;
    Controls pause;
    pause.pad = game.padMode;
    pause.playStation = game.playStation;
    pause.pressed = PauseGame;
    game.advance(Game::step,pause);
}

int play() {
    Game game;
    Press canvas;
    loadStory(game,canvas);
    Journal saves(Journal::location());
    saves.load(game);

    Controller controller;
    Window window(game,&controller);
    window.syncDisplay();
    auto renderer = std::make_unique<Renderer>(window.handle());
    Audio sound;
    ShowWindow(window.handle(),SW_SHOW);
    UpdateWindow(window.handle());

    auto last = Clock::now();
    for (;;) {
        MSG message{};
        while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            if (message.message == WM_QUIT) window.closing = true;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (window.closing || game.leave) {
            controller.silence();
            sound.pause(true);
            saves.flush(game,true);
            if (game.saveFailed && (game.careerDirty || game.configDirty) && window.handle()) {
                int answer = MessageBoxW(window.handle(),
                    L"Your latest changes could not be saved. Quit without saving them?",
                    L"One More Round",MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
                if (answer != IDYES) {
                    game.leave = window.closing = false;
                    last = Clock::now();
                    continue;
                }
            }
            return 0;
        }

        window.pauseIfNeeded();
        int width = 0, height = 0;
        if (window.suspended() || !window.dimensions(width,height)) {
            controller.silence();
            sound.pause(true);
            saves.flush(game);
            MsgWaitForMultipleObjectsEx(0,nullptr,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            last = Clock::now();
            continue;
        }
        sound.pause(false);
        auto now = Clock::now();
        double elapsed = std::clamp(std::chrono::duration<double>(now-last).count(),0.,.12);
        last = now;
        bool hadController = controller.connected() && game.padMode;
        const auto* pad = controller.poll();
        if (hadController && !pad) {
            pauseForInterruption(game);
            game.padMode = false;
            window.input.clear();
        }

        canvas.viewport(width,height);
        auto controls = window.input.sample(game.page,canvas,float(elapsed),pad,controller.playStation());
        game.advance(elapsed,controls);
        controller.feedback(game);
        window.syncDisplay();
        if (window.suspended() || !window.dimensions(width,height)) {
            controller.silence();
            continue;
        }
        game.drawScene(float(width)/height);
        sound.update(game,float(elapsed));
        game.cues.clear();
        saves.flush(game);
        canvas.frame(game,width,height);
        renderer->draw(game,canvas,width,height);
        auto result = renderer->present();
        if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
            controller.silence();
            sound.pause(true);
            pauseForInterruption(game);
            renderer.reset();
            renderer = std::make_unique<Renderer>(window.handle());
            last = Clock::now();
        } else if (result == DXGI_STATUS_OCCLUDED) {
            // A covered window should not advance a timed lesson or keep drawing at full speed.
            pauseForInterruption(game);
            controller.silence();
            sound.pause(true);
            MsgWaitForMultipleObjectsEx(0,nullptr,150,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            last = Clock::now();
        } else {
            check(result,"Presenting the game frame");
        }
    }
}
} // namespace
} // namespace roundpc

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int) {
    const bool inputOnly = arguments && std::wcscmp(arguments,L"-check-input") == 0;
    const bool test = inputOnly || (arguments && std::wcscmp(arguments,L"-check") == 0);
    int result = 1;
    HRESULT started = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    try {
        roundpc::check(started,"Starting the Windows player");
        result = test ? roundpc::diagnostics(inputOnly) : roundpc::play();
    } catch (const std::exception& error) {
        if (test) std::fprintf(stderr,"Check failed. %s\n",error.what());
        else MessageBoxA(nullptr,error.what(),"One More Round",MB_OK | MB_ICONERROR);
    }
    if (SUCCEEDED(started)) CoUninitialize();
    return result;
}
