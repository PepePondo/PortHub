from pathlib import Path
import hashlib
import re

# SDL 2.32.10, commit 5d249570393f7a37e037abf22cd6012a4cc56a71.
# Normalize line endings before checking a Windows checkout.
FILES = {'SDL.java': '4a5172717ed6613439e241341324554a4af399f54188ded7567584bc0e30d9cb',
 'SDLActivity.java': '12224e9eb8e659dde6831ab260fb3eeefed74fca72baeef1182402d74cb37fd5',
 'SDLAudioManager.java': '27db11b8436dc4b8393241120ce9107b081203a27fa39c36efd42a4a7ec9af9d',
 'SDLControllerManager.java': '5f86e8a667797fb365a1bb5ac19f7c4fd5057b46277d7b6cfd545c6c6be11248',
 'SDLSurface.java': '5b46e26e8ba888110f8908ef0def60c412ba6e8351c5d322f9b9406644cdb161'}

def prepare(sdl, destination):
    package = Path('org/libsdl/app')
    src = Path(sdl) / 'android-project/app/src/main/java' / package
    out = Path(destination) / package
    out.mkdir(parents=True, exist_ok=True)
    for name, sha in FILES.items():
        text = (src / name).read_text(encoding='utf-8')
        if hashlib.sha256(text.encode()).hexdigest() != sha:
            raise ValueError('Unexpected SDL source. Review changes to ' + name)
        if name == 'SDLActivity.java':
            # Use Android input events instead of claiming USB devices or connecting to BLE.
            text = re.sub(r'        if \(mHIDDeviceManager != null\) \{\n.*?\n        \}\n', '', text, flags=re.S)
            text = ''.join(line for line in text.splitlines(True) if 'mHIDDeviceManager' not in line)
            # GameActivity handles Back, including gestures.
            start = text.index('    @Override\n    public void onBackPressed()')
            text = text[:start] + text[text.index('    // Called by JNI from SDL.', start):]
        if name == 'SDLAudioManager.java':
            # SDL returns null for an unsupported audio device. Only output is used.
            start = text.index('        if (isCapture) {\n            if (mAudioRecord == null)')
            end = text.index('        } else {\n            if (mAudioTrack == null)', start)
            text = text[:start] + '        if (isCapture) {\n            return null;\n' + text[end:]
        if name in ('SDLActivity.java','SDLAudioManager.java'):
            text = '// Altered for PortHub. See tools/porthub/sdl_java.py.\n' + text
        (out / name).write_text(text, encoding='utf-8', newline='\n')
