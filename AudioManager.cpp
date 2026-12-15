#include "AudioManager.h"

AudioManager& AudioManager::Instance()
{
    static AudioManager instance;
    return instance;
}

bool AudioManager::EnsureCurrentLocked()
{
    if (m_refreshNeeded.exchange(false) || m_volume == nullptr)
    {
        RefreshLocked();
    }
    return m_volume != nullptr;
}

void AudioManager::ReleaseDeviceLocked()
{
    if (m_meter != nullptr)
    {
        m_meter->Release();
        m_meter = nullptr;
    }
    if (m_volume != nullptr)
    {
        m_volume->Release();
        m_volume = nullptr;
    }
    if (m_device != nullptr)
    {
        m_device->Release();
        m_device = nullptr;
    }
}

bool AudioManager::RefreshLocked()
{
    ReleaseDeviceLocked();
    m_refreshNeeded.store(false);

    if (m_enumerator == nullptr)
    {
        return false;
    }

    IMMDevice* device = nullptr;
    HRESULT hr = m_enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device);
    if (FAILED(hr))
    {
        return false;
    }

    IAudioEndpointVolume* volume = nullptr;
    hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(&volume));
    if (FAILED(hr))
    {
        device->Release();
        return false;
    }

    IAudioMeterInformation* meter = nullptr;
    if (FAILED(device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(&meter))))
    {
        meter = nullptr;
    }

    m_device = device;
    m_volume = volume;
    m_meter = meter;
    return true;
}

bool AudioManager::Initialize()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_comInitialized)
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (SUCCEEDED(hr))
        {
            m_comInitialized = true;
        }
        else if (hr != RPC_E_CHANGED_MODE)
        {
            return false;
        }
    }

    if (m_enumerator == nullptr)
    {
        const HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
            __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&m_enumerator));
        if (FAILED(hr))
        {
            return false;
        }
    }

    if (!m_notificationRegistered)
    {
        if (SUCCEEDED(m_enumerator->RegisterEndpointNotificationCallback(this)))
        {
            m_notificationRegistered = true;
        }
    }

    return EnsureCurrentLocked();
}

void AudioManager::Shutdown()
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_enumerator != nullptr && m_notificationRegistered)
    {
        m_enumerator->UnregisterEndpointNotificationCallback(this);
        m_notificationRegistered = false;
    }
    ReleaseDeviceLocked();

    if (m_enumerator != nullptr)
    {
        m_enumerator->Release();
        m_enumerator = nullptr;
    }
    if (m_comInitialized)
    {
        CoUninitialize();
        m_comInitialized = false;
    }
}

bool AudioManager::SetMute(bool mute)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!EnsureCurrentLocked())
    {
        return false;
    }

    HRESULT hr = m_volume->SetMute(mute ? TRUE : FALSE, nullptr);
    if (FAILED(hr))
    {
        // 默认设备可能已经变化，刷新一次后重试
        ReleaseDeviceLocked();
        if (!EnsureCurrentLocked())
        {
            return false;
        }
        hr = m_volume->SetMute(mute ? TRUE : FALSE, nullptr);
    }
    return SUCCEEDED(hr);
}

bool AudioManager::GetMuted(bool& muted)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!EnsureCurrentLocked())
    {
        return false;
    }

    BOOL value = FALSE;
    HRESULT hr = m_volume->GetMute(&value);
    if (FAILED(hr))
    {
        ReleaseDeviceLocked();
        if (!EnsureCurrentLocked())
        {
            return false;
        }
        hr = m_volume->GetMute(&value);
    }
    if (FAILED(hr))
    {
        return false;
    }

    muted = value != FALSE;
    return true;
}

bool AudioManager::GetPeak(float& peak)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!EnsureCurrentLocked() || m_meter == nullptr)
    {
        return false;
    }

    float value = 0.0f;
    HRESULT hr = m_meter->GetPeakValue(&value);
    if (FAILED(hr))
    {
        ReleaseDeviceLocked();
        if (!EnsureCurrentLocked() || m_meter == nullptr)
        {
            return false;
        }
        hr = m_meter->GetPeakValue(&value);
    }
    if (FAILED(hr))
    {
        return false;
    }

    peak = value;
    return true;
}

HRESULT STDMETHODCALLTYPE AudioManager::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == nullptr)
    {
        return E_POINTER;
    }
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IMMNotificationClient))
    {
        *ppv = static_cast<IMMNotificationClient*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE AudioManager::AddRef()
{
    return 1;
}

ULONG STDMETHODCALLTYPE AudioManager::Release()
{
    return 1;
}

HRESULT STDMETHODCALLTYPE AudioManager::OnDeviceStateChanged(LPCWSTR, DWORD)
{
    m_refreshNeeded.store(true);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE AudioManager::OnDeviceAdded(LPCWSTR)
{
    m_refreshNeeded.store(true);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE AudioManager::OnDeviceRemoved(LPCWSTR)
{
    m_refreshNeeded.store(true);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE AudioManager::OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR)
{
    if (flow == eCapture && role == eConsole)
    {
        m_refreshNeeded.store(true);
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE AudioManager::OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY)
{
    return S_OK;
}
