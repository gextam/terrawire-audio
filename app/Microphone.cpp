#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <ks.h>
#include <ksmedia.h>
#include <propidl.h>
#include <wrl/client.h>

#include "Microphone.h"

#pragma comment (lib, "avrt.lib")
#pragma comment (lib, "ole32.lib")

using Microsoft::WRL::ComPtr;

static const PROPERTYKEY kFriendlyName { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };

static juce::String idOf (IMMDevice& device)
{
    juce::String id;
    LPWSTR text = nullptr;
    if (SUCCEEDED (device.GetId (&text))) id = text;
    CoTaskMemFree (text);
    return id;
}

std::vector<Microphone::Listed> Microphone::list()
{
    std::vector<Listed> found;
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDeviceCollection> active;
    UINT count = 0;
    if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS (&all)))
        || FAILED (all->EnumAudioEndpoints (eCapture, DEVICE_STATE_ACTIVE, &active)) || FAILED (active->GetCount (&count))) return found;

    ComPtr<IMMDevice> preferred;
    const auto first = SUCCEEDED (all->GetDefaultAudioEndpoint (eCapture, eConsole, &preferred)) ? idOf (*preferred.Get()) : juce::String();

    for (UINT k = 0; k < count; ++k)
    {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> properties;
        if (FAILED (active->Item (k, &device)) || FAILED (device->OpenPropertyStore (STGM_READ, &properties))) continue;

        PROPVARIANT name;
        PropVariantInit (&name);
        Listed l { "Microphone", idOf (*device.Get()) };
        if (SUCCEEDED (properties->GetValue (kFriendlyName, &name)) && name.vt == VT_LPWSTR) l.name = name.pwszVal;
        PropVariantClear (&name);
        found.insert (l.id == first ? found.begin() : found.end(), l);
    }
    return found;
}

//======================================================================================================================
Microphone::Microphone (const juce::String& deviceId, Client& c)
    : Thread ("Microphone"), id (deviceId), client (c),
      go (CreateEventW (nullptr, TRUE, FALSE, nullptr)), finish (CreateEventW (nullptr, TRUE, FALSE, nullptr))
{
    startThread (Priority::highest);
    opened.wait();
}

Microphone::~Microphone()
{
    SetEvent (finish);
    stopThread (-1);
    CloseHandle (go);
    CloseHandle (finish);
}

void Microphone::start()                                { SetEvent (go); }

juce::String Microphone::error() const
{
    switch ((HRESULT) failure)
    {
        case S_OK:                                      return {};
        case E_ACCESSDENIED:                            return "Mic blocked by Windows";
        case AUDCLNT_E_DEVICE_IN_USE:
        case AUDCLNT_E_EXCLUSIVE_MODE_ONLY:             return "Another app uses it";
        case AUDCLNT_E_SERVICE_NOT_RUNNING:             return "Windows audio is off";
        case AUDCLNT_E_DEVICE_INVALIDATED:
        case HRESULT_FROM_WIN32 (ERROR_NOT_FOUND):      return "The mic is unplugged";
        default:                                        return "The mic does not start";
    }
}

void Microphone::fail (long result)
{
    if (failure == 0) failure = result;
    lost = true;
}

void Microphone::run()
{
    const bool com = SUCCEEDED (CoInitializeEx (nullptr, COINIT_MULTITHREADED));
    capture();
    opened.signal();
    if (com) CoUninitialize();
}

/** Asks for the sound exactly as the device delivers it, or converted by Windows to 48 kHz stereo. */
static HRESULT openClient (IMMDevice& device, bool converted, ComPtr<IAudioClient>& client, int& channels, double& rate, bool& untouched)
{
    client.Reset();
    WAVEFORMATEX* native = nullptr;
    HRESULT r = device.Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**> (client.GetAddressOf()));

    // No noise suppression and the like by Windows, where the device can do without
    ComPtr<IAudioClient2> newer;
    AudioClientProperties wish {};
    wish.cbSize = sizeof (wish);
    wish.eCategory = AudioCategory_Other;
    wish.Options = AUDCLNT_STREAMOPTIONS_RAW;
    untouched = SUCCEEDED (r) && ! converted && SUCCEEDED (client.As (&newer)) && SUCCEEDED (newer->SetClientProperties (&wish));

    if (SUCCEEDED (r)) r = client->GetMixFormat (&native);
    if (FAILED (r)) return r;

    channels = converted ? 2 : (int) native->nChannels;
    rate = converted ? 48000.0 : (double) native->nSamplesPerSec;
    const DWORD places = ! converted && native->wFormatTag == WAVE_FORMAT_EXTENSIBLE ? reinterpret_cast<WAVEFORMATEXTENSIBLE*> (native)->dwChannelMask
                                                                                     : channels == 1 ? SPEAKER_FRONT_CENTER : SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    CoTaskMemFree (native);
    if (! converted && (rate < 44100.0 || channels < 1 || channels > 32)) return AUDCLNT_E_UNSUPPORTED_FORMAT;       // a Bluetooth headset, for one

    WAVEFORMATEXTENSIBLE f {};
    f.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    f.Format.nChannels = (WORD) channels;
    f.Format.nSamplesPerSec = (DWORD) rate;
    f.Format.wBitsPerSample = 32;
    f.Format.nBlockAlign = (WORD) (4 * channels);
    f.Format.nAvgBytesPerSec = f.Format.nSamplesPerSec * f.Format.nBlockAlign;
    f.Format.cbSize = sizeof (WAVEFORMATEXTENSIBLE) - sizeof (WAVEFORMATEX);
    f.Samples.wValidBitsPerSample = 32;
    f.dwChannelMask = places;
    f.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;

    constexpr REFERENCE_TIME halfSecond = 5000000;
    const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | (converted ? AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY : 0);
    return client->Initialize (AUDCLNT_SHAREMODE_SHARED, flags, halfSecond, 0, &f.Format, nullptr);
}

void Microphone::capture()
{
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> stream;
    ComPtr<IAudioCaptureClient> sound;
    int channels = 0;
    bool converted = false;

    HRESULT r = CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS (&all));
    if (SUCCEEDED (r)) r = all->GetDevice (id.toWideCharPointer(), &device);
    if (FAILED (r)) return fail (r);

    r = openClient (*device.Get(), false, stream, channels, rate, untouched);
    if (FAILED (r) && r != E_ACCESSDENIED && r != AUDCLNT_E_DEVICE_IN_USE)
    {
        converted = true;
        r = openClient (*device.Get(), true, stream, channels, rate, untouched);
    }
    if (FAILED (r)) return fail (r);

    REFERENCE_TIME period = 100000;
    stream->GetDevicePeriod (&period, nullptr);
    block = juce::roundToInt (rate * (double) period * 1.0e-7);

    struct Event { HANDLE h = CreateEventW (nullptr, FALSE, FALSE, nullptr); ~Event() { CloseHandle (h); } } ready;
    if (SUCCEEDED (r = stream->SetEventHandle (ready.h))) r = stream->GetService (IID_PPV_ARGS (&sound));
    if (FAILED (r)) return fail (r);

    opened.signal();
    const HANDLE begin[] = { finish, go };
    if (WaitForMultipleObjects (2, begin, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) return;

    DWORD task = 0;
    const HANDLE urgent = AvSetMmThreadCharacteristicsW (L"Pro Audio", &task);
    std::vector<std::vector<float>> split ((size_t) channels, std::vector<float> (largestBlock));
    std::vector<const float*> pointers;
    for (auto& s : split) pointers.push_back (s.data());
    bool first = true;
    UINT64 expected = 0;                                // the number of the next sample, as the device counts them

    r = stream->Start();
    const HANDLE next[] = { finish, ready.h };
    while (SUCCEEDED (r) && WaitForMultipleObjects (2, next, FALSE, 500) != WAIT_OBJECT_0)
    {
        for (UINT32 waiting = 0; SUCCEEDED (r = sound->GetNextPacketSize (&waiting)) && waiting > 0;)
        {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            UINT64 position = 0;
            if (FAILED (r = sound->GetBuffer (&data, &frames, &flags, &position, nullptr))) break;

            if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) != 0 && ! first)
            {
                ++numGaps;
                for (auto& s : split) std::fill (s.begin(), s.end(), 0.0f);
                auto missing = ! converted && position > expected && position - expected <= (UINT64) rate ? (int) (position - expected) : 0;
                for (int n; missing > 0; missing -= n) client.microphoneHeard (pointers.data(), channels, n = juce::jmin (largestBlock, missing));
            }
            first = false;
            expected = position + frames;

            const auto* in = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 ? nullptr : reinterpret_cast<const float*> (data);
            for (UINT32 done = 0; done < frames;)
            {
                const int n = juce::jmin (largestBlock, (int) (frames - done));
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < n; ++i)
                        split[(size_t) c][(size_t) i] = in == nullptr ? 0.0f : in[(done + (UINT32) i) * (UINT32) channels + (UINT32) c];
                client.microphoneHeard (pointers.data(), channels, n);
                done += (UINT32) n;
            }
            if (FAILED (r = sound->ReleaseBuffer (frames))) break;
        }
    }

    stream->Stop();
    if (urgent != nullptr) AvRevertMmThreadCharacteristics (urgent);
    if (FAILED (r)) fail (r);
}
