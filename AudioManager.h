#pragma once

#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#include <atomic>
#include <mutex>

// 管理默认录音设备的 Core Audio 对象，避免每次触发静音都重新初始化 COM。
// 同时通过 IMMNotificationClient 跟踪默认录音设备的切换。
class AudioManager : public IMMNotificationClient
{
public:
    static AudioManager& Instance();

    bool Initialize();
    void Shutdown();

    bool SetMute(bool mute);
    bool GetMuted(bool& muted);
    bool GetPeak(float& peak);

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    // IMMNotificationClient
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR deviceId, DWORD newState) override;
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR deviceId) override;
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR deviceId) override;
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR defaultDeviceId) override;
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR deviceId, const PROPERTYKEY key) override;

private:
    AudioManager() = default;
    ~AudioManager() = default;

    bool EnsureCurrentLocked();
    bool RefreshLocked();
    void ReleaseDeviceLocked();

    std::mutex m_mutex;
    std::atomic<bool> m_refreshNeeded{ false };
    bool m_comInitialized = false;
    bool m_notificationRegistered = false;
    IMMDeviceEnumerator* m_enumerator = nullptr;
    IMMDevice* m_device = nullptr;
    IAudioEndpointVolume* m_volume = nullptr;
    IAudioMeterInformation* m_meter = nullptr;
};
