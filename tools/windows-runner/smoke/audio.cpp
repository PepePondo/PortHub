// Exercise the SDK vtables and packed Win64 buffer layout across Box64.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xaudio2.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <math.h>

#define CHECK(test, code) do { if (!(test)) { OutputDebugStringA("smoke FAIL " #code); return code; } } while (0)
using CreateFn = HRESULT (WINAPI *)(IXAudio2 **, UINT32, XAUDIO2_PROCESSOR);

struct Stream final : IXAudio2VoiceCallback {
    IXAudio2SourceVoice *voice = nullptr;
    XAUDIO2_BUFFER second = {};
    volatile LONG starts = 0, ends = 0, streams = 0, errors = 0;

    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override { InterlockedIncrement(&streams); }
    void STDMETHODCALLTYPE OnBufferStart(void *) override { InterlockedIncrement(&starts); }
    void STDMETHODCALLTYPE OnBufferEnd(void *context) override {
        if (context == this && FAILED(voice->SubmitSourceBuffer(&second))) InterlockedIncrement(&errors);
        if (context != this && context != &second) InterlockedIncrement(&errors);
        InterlockedIncrement(&ends);
    }
    void STDMETHODCALLTYPE OnLoopEnd(void *) override {}
    void STDMETHODCALLTYPE OnVoiceError(void *, HRESULT) override { InterlockedIncrement(&errors); }
};

extern "C" int check_audio()
{
    HMODULE redist = LoadLibraryW(L"C:\\Game\\Engine\\Binaries\\xaudio2_9redist.dll");
    CHECK(redist && redist == LoadLibraryA("XAudio2_9Redist.dll"), 180);
    auto ordinal = GetProcAddress(redist, MAKEINTRESOURCEA(1));
    CHECK(ordinal && ordinal == GetProcAddress(redist, "XAudio2Create"), 181);
    CHECK(!GetProcAddress(redist, MAKEINTRESOURCEA(2)) &&
          !GetProcAddress(LoadLibraryA("dxgi.dll"), MAKEINTRESOURCEA(1)), 182);
    auto create = reinterpret_cast<CreateFn>(reinterpret_cast<void *>(ordinal));
    IXAudio2 *engine = nullptr;
    CHECK(FAILED(create(&engine, 0x100, 1)) && !engine, 183);
    CHECK(create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR) == S_OK && engine, 184);
    CHECK(engine->AddRef() == 2 && engine->Release() == 1, 185);
    // Unreal mutes itself unless the foreground window belongs to its own process.
    HMODULE user = LoadLibraryA("user32.dll");
    auto front = reinterpret_cast<HWND (WINAPI *)()>(reinterpret_cast<void *>(GetProcAddress(user, "GetForegroundWindow")));
    auto window_owner = reinterpret_cast<DWORD (WINAPI *)(HWND, DWORD *)>(
        reinterpret_cast<void *>(GetProcAddress(user, "GetWindowThreadProcessId")));
    DWORD process = 0;
    CHECK(front && window_owner && window_owner(front(), &process) && process == GetCurrentProcessId(), 230);
    CHECK(!window_owner(nullptr, &process) && GetLastError() == ERROR_INVALID_WINDOW_HANDLE, 231);
    IMMDeviceEnumerator *devices = nullptr;
    CHECK(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                     IID_PPV_ARGS(&devices))), 202);
    IMMDeviceCollection *list = nullptr;
    UINT count = 0;
    CHECK(SUCCEEDED(devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &list)) &&
          SUCCEEDED(list->GetCount(&count)) && count == 0, 203);
    list->Release();
    CHECK(SUCCEEDED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &list)) &&
          SUCCEEDED(list->GetCount(&count)) && count == 1, 204);
    IMMDevice *endpoint = nullptr, *again = nullptr;
    LPWSTR id = nullptr;
    CHECK(FAILED(list->Item(1, &endpoint)) && !endpoint && SUCCEEDED(list->Item(0, &endpoint)), 205);
    CHECK(SUCCEEDED(endpoint->GetId(&id)) && SUCCEEDED(devices->GetDevice(id, &again)) && again == endpoint, 206);
    IPropertyStore *props = nullptr;
    CHECK(SUCCEEDED(endpoint->OpenPropertyStore(STGM_READ, &props)), 207);
    PROPVARIANT value = {};
    CHECK(SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &value)) &&
          value.vt == VT_LPWSTR && *value.pwszVal, 208);
    PropVariantClear(&value);
    CHECK(SUCCEEDED(props->GetValue(PKEY_AudioEngine_DeviceFormat, &value)) &&
          value.vt == VT_BLOB && value.blob.cbSize == sizeof(WAVEFORMATEXTENSIBLE) &&
          reinterpret_cast<WAVEFORMATEX *>(value.blob.pBlobData)->nChannels == 2, 209);
    PropVariantClear(&value);
    props->Release();
    again->Release();
    endpoint->Release();
    list->Release();
    devices->Release();
    float (*volatile exponential)(float) = expf;
    CHECK(exponential(0.0f) == 1.0f, 210);
    OutputDebugStringA("smoke audio endpoint OK");
    IXAudio2MasteringVoice *master = nullptr;
    CHECK(engine->CreateMasteringVoice(&master, 2, 48000, 0, id) == S_OK && master, 186);
    CoTaskMemFree(id);
    DWORD mask = 0;
    XAUDIO2_VOICE_DETAILS details = {};
    master->GetVoiceDetails(&details);
    CHECK(master->GetChannelMask(&mask) == S_OK && mask == 3 &&
          details.InputChannels == 2 && details.InputSampleRate == 48000, 187);
    engine->StopEngine();
    Stream cb;
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, 24000, 48000, 2, 16, 0};
    CHECK(engine->CreateSourceVoice(&cb.voice, &format, 0, 2, &cb) == S_OK, 188);
    float volume = 0;
    CHECK(cb.voice->SetVolume(0.25f) == S_OK, 189);
    cb.voice->GetVolume(&volume);
    CHECK(volume == 0.25f, 190);
    static short samples[480];
    for (int i = 0; i < 480; ++i) samples[i] = (short)(((i % 48) - 24) * 32);
    XAUDIO2_BUFFER first = {};
    first.AudioBytes = sizeof samples;
    first.pAudioData = reinterpret_cast<const BYTE *>(samples);
    first.pContext = &cb;
    first.PlayBegin = 481;
    CHECK(FAILED(cb.voice->SubmitSourceBuffer(&first)), 191);
    first.PlayBegin = 0;
    cb.second = first;
    cb.second.Flags = XAUDIO2_END_OF_STREAM;
    cb.second.pContext = &cb.second;
    CHECK(cb.voice->SubmitSourceBuffer(&first) == S_OK && cb.voice->Start() == S_OK, 192);
    XAUDIO2_VOICE_STATE state = {};
    cb.voice->GetState(&state);
    CHECK(state.BuffersQueued == 1 && !cb.starts && !cb.ends, 193);
    CHECK(engine->StartEngine() == S_OK, 194);
    for (int i = 0; i < 500 && !cb.streams; ++i) Sleep(10);
    cb.voice->GetState(&state);
    CHECK(!state.BuffersQueued && cb.starts == 2 && cb.ends == 2 && cb.streams == 1 && !cb.errors, 195);
    CHECK(cb.voice->Stop() == S_OK && cb.voice->SubmitSourceBuffer(&cb.second) == S_OK &&
          cb.voice->FlushSourceBuffers() == S_OK, 196);
    for (int i = 0; i < 500 && cb.ends != 3; ++i) Sleep(10);
    CHECK(cb.ends == 3 && cb.starts == 2 && cb.streams == 1 && !cb.errors, 197);
    cb.voice->DestroyVoice();

    WAVEFORMATEX stereo = {WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 384000, 8, 32, 0};
    IXAudio2SourceVoice *music = nullptr;
    CHECK(engine->CreateSourceVoice(&music, &stereo) == S_OK, 198);
    static float silent[960];
    XAUDIO2_BUFFER block = {};
    block.AudioBytes = sizeof silent;
    block.pAudioData = reinterpret_cast<const BYTE *>(silent);
    CHECK(music->SubmitSourceBuffer(&block) == S_OK && music->Start() == S_OK, 199);
    for (int i = 0; i < 500; ++i) {
        music->GetState(&state);
        if (!state.BuffersQueued) break;
        Sleep(10);
    }
    CHECK(state.SamplesPlayed == 480 && !state.BuffersQueued, 200);
    music->DestroyVoice();
    master->DestroyVoice();
    CHECK(!engine->Release(), 201);
    OutputDebugStringA("smoke XAudio2 OK");
    return 0;
}
