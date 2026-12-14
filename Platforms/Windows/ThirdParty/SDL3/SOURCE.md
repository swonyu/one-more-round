# SDL 3.4.22

The game uses SDL's gamepad interface for DualSense input and adaptive trigger feedback. The x64 runtime and zlib license here are unmodified files from the [official Windows x64 archive](https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22-win32-x64.zip).

The archive SHA256 is 274a51d063f1e66dc4a529af80e52e5f9de382be3f045b84f0560d76b277f417. It matches the [published release metadata](https://api.github.com/repos/libsdl-org/SDL/releases/tags/release-3.4.22). The Windows build verifies the two extracted file hashes before staging.

The implementation uses [SDL_SendGamepadEffect](https://wiki.libsdl.org/SDL3/SDL_SendGamepadEffect) and follows the DualSense effect layout from [SDL's controller example](https://github.com/libsdl-org/SDL/blob/release-3.4.22/test/testcontroller.c). The [SDL HIDAPI driver](https://github.com/libsdl-org/SDL/blob/release-3.4.22/src/joystick/hidapi/SDL_hidapi_ps5.c) handles USB and Bluetooth transport. The project uses [automatic enhanced reports](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_ENHANCED_REPORTS) on Bluetooth.
